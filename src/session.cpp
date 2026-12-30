#include "session.hpp"
#include "engineering.hpp"
#include <QtEndian>
namespace {
constexpr int protocol = 2, maxState = 20 * 1024 * 1024, maxCommand = 48 * 1024;
bool validRate(int rate) {
    return rate == 0 || rate == 1 || rate == 3 || rate == 8;
}
bool coordinates(const QJsonArray &pair) {
    if (pair.size() != 2)
        return false;
    return pair[0].isDouble() && pair[1].isDouble() && geo::within(P(pair[0].toDouble(), pair[1].toDouble()));
}
QByteArray frame(const QJsonObject &data) {
    auto bytes = QJsonDocument(data).toJson(QJsonDocument::Compact);
    QByteArray result(4, 0);
    qToBigEndian<quint32>(bytes.size(), result.data());
    result.append(bytes);
    return result;
}
QJsonObject identity(const Session::Player &p) {
    return {{"name", p.name}, {"area", p.code}, {"town", p.town}};
}
QString cleanName(QString name) {
    name = name.simplified();
    if (name.size() > 26)
        return {};
    for (auto c : name)
        if (!c.isPrint() || c == '<' || c == '>')
            return {};
    return name;
}
} // namespace
Session::Session(World &world) : w(world) {
    clock.start();
    flush.setSingleShot(true);
    connect(&flush, &QTimer::timeout, this, [this] {
        if (host())
            broadcast();
    });
    listener.setMaxPendingConnections(maxPlayers);
    connect(&listener, &QTcpServer::newConnection, this, [this] {
        while (auto *socket = listener.nextPendingConnection()) {
            if (peers.size() >= maxPlayers + 3) {
                socket->abort();
                socket->deleteLater();
                continue;
            }
            watch(socket);
        }
    });
    connect(&heartbeat, &QTimer::timeout, this, [this] {
        const auto now = clock.elapsed();
        for (auto *s : peers.keys()) {
            if (!peers.contains(s))
                continue;
            auto &peer = peers[s];
            if (now - peer.seen > (peer.player.code.isEmpty() && mode != Guest ? 15000 : 45000)) {
                if (s == upstream)
                    lastError = "Connection timed out";
                s->abort();
                continue;
            }
            if (host() && !peer.player.code.isEmpty())
                send(s, {{"type", "ping"}});
        }
    });
}
Session::~Session() {
    stop();
}
void Session::report(QString s) {
    lastError = s;
    if (message)
        message(s);
}
bool Session::claim(Player &player, QString name, QString code) {
    name = cleanName(name);
    if (name.isEmpty() || code.isEmpty() || code.size() > 32 || players.contains(code) ||
        players.size() >= maxPlayers)
        return false;
    for (const auto &other : players)
        if (other.name.compare(name, Qt::CaseInsensitive) == 0)
            return false;
    const int id = w.budgetIndex.value(code, -1);
    if (id < 0 || w.budgets[id].tier != Local)
        return false;
    const int town = w.districtFor(id);
    if (town < 0)
        return false;
    player = {name, code, town};
    players.insert(code, player);
    return true;
}
bool Session::open(QString name, QString code, quint16 port, bool populated, bool resume,
                   QHostAddress address) {
    if (mode != Offline)
        return false;
    lastError.clear();
    if (!listener.listen(address, port)) {
        report(listener.errorString());
        return false;
    }
    w.reset(populated, true, false, w.continental);
    if (resume) {
        QJsonObject state;
        try {
            state = readJson(saveFile).object();
        } catch (...) {
        }
        if (!w.restore(state)) {
            listener.close();
            w.reset(populated, false, false, w.continental);
            report("No compatible multiplayer save");
            return false;
        }
        auto records = state["citySimulations"].toObject();
        for (auto it = records.begin(); it != records.end(); ++it) {
            CitySimulation saved;
            if (saved.restore(it.value().toObject()) && saved.area == it.key() && saved.month <= w.month)
                checkpoints.insert(saved.area, saved);
        }
    }
    if (!claim(me, name, code)) {
        listener.close();
        checkpoints.clear();
        w.reset(populated, false, false, w.continental);
        report("Choose a municipality and a player name");
        return false;
    }
    mode = Hosting;
    w.home = me.town;
    invite = QString::number(QRandomGenerator::system()->generate64(), 16).rightJustified(16, '0');
    city = checkpoints.value(code);
    checkpoint();
    applyCityResults();
    w.assess();
    heartbeat.start(5000);
    if (joined)
        joined();
    return true;
}
void Session::join(QString address, quint16 port, QString key, QString name, QString code) {
    if (mode != Offline)
        return;
    mode = Joining;
    lastError.clear();
    me = {cleanName(name), code, -1};
    auto *s = new QTcpSocket(this);
    upstream = s;
    watch(s);
    heartbeat.start(5000);
    connect(s, &QTcpSocket::connected, this, [this, s, key] {
        send(s,
             {{"type", "hello"}, {"protocol", protocol}, {"key", key}, {"name", me.name}, {"area", me.code}});
    });
    connect(s, &QTcpSocket::errorOccurred, this, [this, s](QAbstractSocket::SocketError e) {
        if (s != upstream)
            return;
        if (e != QAbstractSocket::RemoteHostClosedError)
            lastError = s->errorString();
        if (s->state() == QAbstractSocket::UnconnectedState)
            disconnected(s);
    });
    s->connectToHost(address.trimmed(), port);
}
void Session::stop() {
    stopping = true;
    listener.close();
    flush.stop();
    heartbeat.stop();
    for (auto *s : peers.keys()) {
        s->disconnect(this);
        s->abort();
        s->deleteLater();
    }
    peers.clear();
    players.clear();
    checkpoints.clear();
    upstream = nullptr;
    mode = Offline;
    speed = 0;
    invite.clear();
    me = {};
    city.reset();
    revision = 0;
    stopping = false;
}
bool Session::save() const {
    if (!host() || !QDir().mkpath(QFileInfo(saveFile).path()))
        return false;
    QJsonObject records;
    for (auto it = checkpoints.cbegin(); it != checkpoints.cend(); ++it)
        records[it.key()] = it->state();
    auto data = w.state();
    data["citySimulations"] = records;
    QSaveFile f(saveFile);
    auto bytes = QJsonDocument(data).toJson(QJsonDocument::Compact);
    return f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size() && f.commit();
}
void Session::watch(QTcpSocket *s) {
    auto &p = peers[s];
    p.seen = p.window = clock.elapsed();
    s->setReadBufferSize(host() ? maxCommand * 2 : maxState + 4);
    connect(s, &QTcpSocket::readyRead, this, [this, s] { read(s); });
    connect(s, &QTcpSocket::disconnected, this, [this, s] { disconnected(s); });
}
void Session::disconnected(QTcpSocket *s) {
    if (stopping || !peers.contains(s))
        return;
    auto player = peers.take(s).player;
    s->disconnect(this);
    s->deleteLater();
    if (s == upstream) {
        auto why = lastError.isEmpty() ? QString("Disconnected from host") : lastError;
        stop();
        if (ended)
            ended();
        report(why);
    } else if (!player.code.isEmpty()) {
        players.remove(player.code);
        if (message)
            message(player.name + " left " + w.towns[player.town].name);
        changed();
    }
}
void Session::read(QTcpSocket *s) {
    if (!peers.contains(s))
        return;
    peers[s].input += s->readAll();
    while (peers.contains(s)) {
        auto &p = peers[s];
        if (p.input.size() < 4)
            return;
        auto n = qFromBigEndian<quint32>(p.input.constData());
        if (n == 0 || n > quint32(host() ? maxCommand : maxState)) {
            s->abort();
            return;
        }
        if (p.input.size() < qsizetype(n) + 4)
            return;
        auto now = clock.elapsed();
        if (now - p.window >= 1000) {
            p.frames = 0;
            p.window = now;
        }
        if (++p.frames > 40) {
            s->abort();
            return;
        }
        auto doc = QJsonDocument::fromJson(p.input.mid(4, n));
        p.input.remove(0, 4 + n);
        p.seen = now;
        if (!doc.isObject()) {
            s->abort();
            return;
        }
        received(s, doc.object());
        if (s->state() != QAbstractSocket::ConnectedState)
            return;
    }
}
void Session::send(QTcpSocket *s, const QJsonObject &data) {
    if (!s || s->state() != QAbstractSocket::ConnectedState)
        return;
    auto bytes = frame(data);
    if (s->bytesToWrite() > maxState || (!host() && bytes.size() > maxCommand + 4)) {
        s->abort();
        return;
    }
    s->write(bytes);
}
void Session::reject(QTcpSocket *s, QString reason) {
    send(s, {{"type", "reject"}, {"message", reason}});
    s->disconnectFromHost();
}
void Session::received(QTcpSocket *s, const QJsonObject &obj) {
    auto type = obj["type"].toString();
    if (s == upstream) {
        if (type == "reject") {
            lastError = obj["message"].toString().left(160);
            s->disconnectFromHost();
            return;
        }
        if (type == "notice") {
            if (message)
                message(obj["message"].toString().left(160));
            return;
        }
        if (type == "ping") {
            send(s, {{"type", "pong"}});
            return;
        }
        if (type != "frame" || !acceptSnapshot(obj)) {
            lastError = "Incompatible host snapshot";
            s->abort();
        }
        return;
    }
    auto &player = peers[s].player;
    if (player.code.isEmpty()) {
        if (type != "hello" || obj["protocol"] != protocol || obj["key"].toString() != invite) {
            reject(s, "Check your room code and game version");
            return;
        }
        if (!claim(player, obj["name"].toString(), obj["area"].toString())) {
            reject(s, "Area or player name unavailable, or room full");
            return;
        }
        if (message)
            message(player.name + " joined " + w.towns[player.town].name);
        changed();
        return;
    }
    if (type == "pong")
        return;
    if (type == "city") {
        CitySimulation local;
        if (!local.restore(obj["state"].toObject()) || local.area != player.code || local.month != w.month)
            return;
        const auto it = checkpoints.constFind(local.area);
        if (it == checkpoints.cend() || it->month < local.month)
            checkpoints[local.area] = local;
        return;
    }
    if (type != "action") {
        reject(s, "Unsupported request");
        return;
    }
    auto error = apply(obj, player, false);
    send(s, {{"type", "notice"}, {"message", error.isEmpty() ? "Project or policy confirmed" : error}});
}
void Session::changed() {
    if (host() && !flush.isActive())
        flush.start(40);
    if (refresh)
        refresh();
}
void Session::setSpeed(int rate) {
    if (!host() || !validRate(rate))
        return;
    speed = rate;
    changed();
}
void Session::checkpoint() {
    auto id = w.budgetIndex.value(me.code, -1);
    if (!city.advance(w, id))
        return;
    if (host())
        checkpoints[me.code] = city;
    if (guest())
        send(upstream, {{"type", "city"}, {"state", city.state()}});
}
void Session::applyCityResults() {
    for (auto &t : w.towns) {
        const auto &code = w.budgets[t.gov[Local]].code;
        const auto it = checkpoints.constFind(code);
        bool current = players.contains(code) && it != checkpoints.cend() && it->month >= w.month - 1;
        t.workforce = current ? it->workforce : 1.;
        t.delivery = current ? it->delivery : 1.;
    }
}
void Session::advance() {
    if (!host())
        return;
    applyCityResults();
    w.tick();
    checkpoint();
    changed();
}
void Session::broadcast() {
    if (players.size() < 2)
        return;
    QJsonArray roster, loads, demand;
    QJsonObject states;
    for (auto &p : players) {
        roster.append(identity(p));
        if (checkpoints.contains(p.code))
            states[p.code] = checkpoints.value(p.code).state();
    }
    for (auto &t : w.towns)
        demand.append(QJsonArray{t.access, t.activity, t.exported, t.workforce, t.delivery, t.imports,
                                 t.shipments, t.crossMoves});
    for (auto &p : w.projects)
        loads.append(QJsonArray{p.people, p.freight, p.capacity, p.peak, p.served, p.income, p.passengerKm,
                                p.tonneKm});
    auto data = w.state();
    data["served"] = demand;
    data["load"] = loads;
    auto bytes = frame({{"type", "frame"},
                        {"world", data},
                        {"roster", roster},
                        {"states", states},
                        {"speed", speed},
                        {"revision", revision},
                        {"authority", me.code}});
    for (auto *s : peers.keys()) {
        if (!peers.contains(s) || peers[s].player.code.isEmpty())
            continue;
        if (bytes.size() > maxState + 4) {
            reject(s, "World too large for this room");
            continue;
        }
        if (s->bytesToWrite() > maxState) {
            s->abort();
            continue;
        }
        s->write(bytes);
    }
}
bool Session::acceptSnapshot(const QJsonObject &obj) {
    auto data = obj["world"].toObject();
    int rate = obj["speed"].toInt(-1);
    if (!validRate(rate) || !data["existing"].isBool())
        return false;
    bool first = mode == Joining;
    if (first)
        w.reset(data["existing"].toBool(), true, true, data["continental"].toBool());
    if (!w.restore(data, true))
        return false;
    QMap<QString, Player> next;
    for (auto entry : obj["roster"].toArray()) {
        auto o = entry.toObject();
        Player p{cleanName(o["name"].toString()), o["area"].toString(), o["town"].toInt(-1)};
        if (p.town < 0 || p.town >= w.fixedTowns || p.name.isEmpty() || next.contains(p.code) ||
            p.code != w.budgets[w.towns[p.town].gov[Local]].code)
            return false;
        next.insert(p.code, p);
    }
    if (!next.contains(me.code) || next.size() > maxPlayers || !next.contains(obj["authority"].toString()))
        return false;
    players = next;
    me = players.value(me.code);
    w.home = me.town;
    speed = rate;
    revision = obj["revision"].toInteger();
    auto states = obj["states"].toObject();
    for (auto it = states.begin(); it != states.end(); ++it) {
        CitySimulation c;
        if (players.contains(it.key()) && c.restore(it.value().toObject()) && c.area == it.key() &&
            c.month <= w.month)
            checkpoints[it.key()] = c;
    }
    if (first) {
        mode = Guest;
        city = checkpoints.value(me.code);
    }
    checkpoint();
    if (first && joined)
        joined();
    if (refresh)
        refresh();
    return true;
}
bool Session::controls(int budget) const {
    if (!active())
        return true;
    if (budget < 0 || budget >= int(w.budgets.size()))
        return false;
    return w.budgets[budget].tier == Local ? w.budgets[budget].code == me.code : host();
}
bool Session::canEdit(int index) const {
    return index >= 0 && index < int(w.projects.size()) && controls(w.projects[index].payer);
}
QJsonObject Session::construction(const Project &p, bool row) {
    QJsonArray path;
    for (P point : p.line)
        path.append(pairJson(point));
    return {{"action", "build"},  {"kind", p.kind}, {"scale", p.scale}, {"style", p.style},
            {"floors", p.floors}, {"path", path},   {"row", row}};
}
QJsonObject Session::edit(int index, QString type, P pos, int value) {
    return {{"action", type}, {"index", index}, {"point", pairJson(pos)}, {"value", value}};
}
QString Session::submit(QJsonObject command) {
    if (!active())
        return "No connected room";
    command["type"] = "action";
    command["revision"] = revision;
    if (host())
        return apply(command, me, true);
    if (frame(command).size() > maxCommand + 4)
        return "Split this project into shorter pieces";
    send(upstream, command);
    return {};
}
QString Session::apply(const QJsonObject &o, const Player &actor, bool master) {
    const QString action = o["action"].toString();
    const int id = w.budgetIndex.value(actor.code, -1);
    const int value = o["value"].toInt(-1);
    const QString denied = "Outside your municipality or reserved for the host";
    if (id < 0)
        return denied;
    auto inside = [&](P point) { return w.municipalCode(point) == actor.code; };
    auto owns = [&](int payer) { return payer == id || (master && w.budgets[payer].tier != Local); };
    bool geometryChanged = false;
    if (action == "build") {
        Project p;
        p.kind = o["kind"].toInt(-1);
        p.scale = o["scale"].toInt(-1);
        p.style = o["style"].toInt(-1);
        p.floors = o["floors"].toInt(-1);
        auto points = o["path"].toArray();
        bool row = o["row"].toBool();
        if (p.kind < Road || p.kind > Park || p.scale < 1 || p.scale > 3 || p.style < 0 ||
            p.style > (route(p.kind) ? 2 : 5) || p.floors < 0 || p.floors > 30 || points.isEmpty() ||
            points.size() > (row ? 40 : 512) ||
            (route(p.kind) ? (row || points.size() < 2) : (!row && points.size() != 1)))
            return "Invalid project";
        if (w.projects.size() + size_t(row ? points.size() : 1) > 2400 ||
            w.towns.size() + size_t(row ? points.size() : 1) > 15000)
            return "Room project limit reached";
        for (auto point : points)
            if (!coordinates(point.toArray()))
                return "Invalid position";
        auto path = geometry(points);
        for (P pt : path)
            if ((!master || !route(p.kind)) && !inside(pt))
                return denied;
        int shape = o["shape"].toInt(0);
        if (shape) {
            if (row || shape < 1 || shape > 3 || !route(p.kind))
                return denied;
            p.line = path;
            QString issue = engineering::construct(w, p, shape, o["spacing"].toDouble(0), master ? -1 : id);
            if (issue.isEmpty()) {
                ++revision;
                changed();
            }
            return issue;
        }
        if (route(p.kind)) {
            if (geo::length(path) > (w.continental ? 24000000 : 1200000))
                return "Route too long";
            p.line = path;
            const int payer = w.payerFor(p);
            if (!owns(payer))
                return denied;
            if (!master || payer == id) {
                if (p.kind != Road || p.scale == 3)
                    return denied;
                // Check the entire polyline, including concavities and enclaves.
                if (w.continental && w.atlas->hubIndex.contains(actor.code)) {
                    for (int i = 1; i < path.size(); ++i) {
                        auto a = path[i - 1], b = path[i];
                        int steps = std::max(1, int(std::ceil(geo::distance(a, b) / 500.)));
                        for (int j = 1; j < steps; j++)
                            if (!inside(a + (b - a) * j / steps))
                                return denied;
                    }
                } else {
                    const auto &shapes = w.foreign.contains(actor.code) ? w.foreign : w.districts.areas;
                    auto area = shapes.constFind(actor.code);
                    if (area == shapes.cend())
                        return denied;
                    QPainterPath centre;
                    centre.moveTo(path.first());
                    for (int i = 1; i < path.size(); ++i)
                        centre.lineTo(path[i]);
                    QPainterPathStroker band;
                    band.setWidth(.5);
                    if (!area->boundary.contains(band.createStroke(centre)))
                        return denied;
                }
            }
        }
        // Keep shared snapshots and host frame times bounded independently of batch size.
        qsizetype vertices = path.size();
        for (const auto &built : w.projects)
            if (!built.original)
                vertices += built.line.size();
        if (vertices > 36000)
            return "Room geometry limit reached";
        int built = 0;
        auto oldTowns = w.towns.size();
        for (P pt : path) {
            if (!route(p.kind))
                p.line = {pt};
            auto error = w.build(p, true);
            if (!error.isEmpty()) {
                if (!built)
                    return error;
                w.rebuild(oldTowns != w.towns.size());
                ++revision;
                changed();
                return QString("%1 lots built · %2").arg(built).arg(error);
            }
            built++;
            if (!row)
                break;
        }
        w.rebuild(oldTowns != w.towns.size() ||
                  (route(p.kind) && w.budgets[w.projects.back().payer].tier != Local));
        geometryChanged = true;
    } else if (action == "rate" || action == "spend") {
        int account = w.budgetIndex.value(o["code"].toString(), -1);
        if (account < 0 || !owns(account))
            return denied;
        auto &b = w.budgets[account];
        if (value < 0 || value > (action == "rate" ? maxRate[b.tier] : 2))
            return "Invalid policy";
        if (action == "rate")
            b.rate = value;
        else
            b.spending = value;
        w.assess();
    } else if (action == "supply") {
        const auto cc = o["code"].toString();
        if (!master || !w.capitals.contains(cc) || !w.supply.setOrder(cc, value))
            return denied;
    } else if (action == "plan") {
        if (!master || !w.setAllocation(o["code"].toString(), value))
            return denied;
    } else if (action == "grant") {
        int recipient = w.budgetIndex.value(o["code"].toString(), -1);
        if (!master || value < 1 || value > 500)
            return denied;
        if (!w.grant(recipient, value))
            return "Parent has insufficient funds";
    } else if (action == "move" || action == "erase" || action == "service" || action == "operations") {
        int index = o["index"].toInt(-1);
        if (o["revision"].toInteger(-1) != revision)
            return "The map changed. Select the project again";
        if (index < 0 || index >= int(w.projects.size()) || !owns(w.projects[index].payer))
            return denied;
        auto &p = w.projects[index];
        if (action == "operations") {
            auto error = w.configure(index, o["settings"].toObject());
            if (!error.isEmpty())
                return error;
            geometryChanged = true;
        } else if (action == "move") {
            auto point = o["point"].toArray();
            if (!coordinates(point))
                return "Invalid position";
            P pt(point[0].toDouble(), point[1].toDouble());
            if (!inside(pt) || !w.move(index, pt))
                return "Choose free land in your municipality";
            geometryChanged = true;
        } else if (action == "erase") {
            if (!w.erase(index))
                return "Cannot remove a starter corridor";
            geometryChanged = true;
        } else {
            if (value < 0 || value > 2 || !route(p.kind))
                return "Invalid service level";
            p.service = value;
            w.assess();
        }
    } else
        return denied;
    if (geometryChanged)
        ++revision;
    changed();
    return {};
}
