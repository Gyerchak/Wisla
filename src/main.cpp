#include "bootstrap.hpp"
#include "game.hpp"
#include <QApplication>
#include <QInputDialog>
#include <QKeyEvent>
#include <QMessageBox>
#include <QMouseEvent>
#include <QWheelEvent>
#include <iostream>
using namespace paint;
Game::Game() {
    setWindowTitle("Wisła  /  Poland");
#if !defined(Q_OS_IOS) && !defined(Q_OS_ANDROID)
    setMinimumSize(900, 600);
#endif
    setMouseTracking(true);
    setAttribute(Qt::WA_OpaquePaintEvent);
    resize(1440, 900);
    dimensions();
    country();
    QFile f("settlements/coverage.txt");
    if (f.open(QIODevice::ReadOnly))
        coverage = QString::fromUtf8(f.readAll()).trimmed().replace("\n", ", ");
    else
        coverage = "Warszawa, Kraków, Gdynia";
    for (auto v : readJson("transport/structures_exact.json").array()) {
        auto obj = v.toObject();
        auto key = obj["ref"].toString();
        structures[key].push_back({obj["begin"].toDouble() + obj["beginFraction"].toDouble(),
                                   obj["end"].toDouble() - 1 + obj["endFraction"].toDouble(),
                                   obj["kind"] == "tunnel" ? 2 : 1});
    }
    readExtras();
#ifdef WISLA_COUNTY_IMPORT
    connect(&importer, &QProcess::readyReadStandardOutput, this, [this] {
        while (importer.canReadLine())
            progress = QString::fromUtf8(importer.readLine()).trimmed();
        update();
    });
    connect(&importer, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        if (!code && status == QProcess::NormalExit) {
            readExtras();
            inform("County " + importing + " installed");
            invalidate();
        } else
            inform(QString::fromUtf8(importer.readAllStandardError()).trimmed().right(102));
        importing.clear();
        progress.clear();
    });
    connect(&importer, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            inform(importer.errorString());
            importing.clear();
            progress.clear();
        }
    });
#endif
    initRoom();
    clock.start();
    connect(&pulse, &QTimer::timeout, this, [this] { tick(); });
    pulse.start(33);
}
void Game::readExtras() {
    QDir dir("settlements/extra");
    for (QString code : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks)) {
        if (!QRegularExpression("^[0-9]{4}$").match(code).hasMatch() || extraBuildings.contains(code))
            continue;
        QString prefix = "extra/" + code + "/";
        try {
            auto b = std::make_unique<CellStore>(prefix + "buildings");
            auto st = std::make_unique<CellStore>(prefix + "streets");
            extraBuildings.emplace(code, std::move(b));
            extraStreets.emplace(code, std::move(st));
        } catch (const std::exception &e) {
            std::cerr << e.what() << '\n';
        }
    }
}
void Game::importCounty() {
    installPrompt = false;
#ifdef WISLA_COUNTY_IMPORT
    if (importer.state() != QProcess::NotRunning)
        return;
    importing = w.towns[selected].code.left(4);
    progress = "Connecting to Geoportal…";
    importer.start("python3", {"settlements/expand.py", importing});
#endif
}
void Game::openSearch() {
    query.clear();
#if defined(Q_OS_IOS) || defined(Q_OS_ANDROID)
    bool ok = false;
    query = QInputDialog::getText(this, "Wisła", "City or municipality", QLineEdit::Normal, {}, &ok);
    if (!ok)
        return;
#endif
    search = true;
}
void Game::dimensions() {
    ui = clamp(std::min(width() / 1240., height() / 770.), .22, 1.35);
    W = width() / ui;
    H = height() / ui;
}
void Game::resizeEvent(QResizeEvent *) {
    dimensions();
    if (setup)
        country();
    invalidate();
}
void Game::country() {
    if (room.active()) {
        centre = P(512000, 473000);
        mpp = std::max(739000. / (W - (compact ? 130 : 460)), 670000. / (H - 232));
        invalidate();
        return;
    }
    centre = P(516000, 454000);
    mpp = std::max(704000. / (W - (compact ? 130 : 434)), 654000. / (H - 157));
    invalidate();
}
void Game::inform(QString s) {
    notice = s;
    until = clock.elapsed() + 3200;
    update();
}
void Game::focus(int i, bool close) {
    if (i < 0 || i >= int(w.towns.size()))
        return;
    inspected.reset();
    selected = i;
    customSite = false;
    selectedProject = -1;
    search = false;
    query.clear();
    if (close) {
        centre = w.towns[i].pos;
        mpp = 1.15;
    } else if (mpp < 420)
        centre = w.towns[i].pos;
    invalidate();
}
void Game::start(bool existing) {
    if (room.mode != Session::Offline)
        return;
    if (QFile::exists(savePath)) {
        auto archive = QFileInfo(savePath).path() + "/archive";
        QString copy =
            archive + "/" + QDateTime::currentDateTimeUtc().toString("yyyyMMdd-HHmmss-zzz") + ".json";
        if (!QDir().mkpath(archive) || !QFile::copy(savePath, copy)) {
            inform("Could not archive previous save");
            return;
        }
    }
    if (w.settled != existing || w.month || w.projects.size() > 4 || w.towns.size() > 3203)
        w.reset(existing);
    if (customSite)
        selected = w.found(custom);
    if (selected < 0 || selected >= int(w.towns.size()))
        selected = 0;
    w.home = selected;
    fiscalTier = State;
    w.rebuild();
    setup = false;
    customSite = false;
    local = false;
    agents = false;
    tab = 0;
    speed = 0;
    confirm = false;
    search = false;
    chooseTool(Inspect);
    invalidate();
    inform("Paused   ·   Space to run   /   L for local view");
}
void Game::save() {
    if (room.active()) {
        if (room.guest()) {
            inform("The host saves this room");
            return;
        }
        inform(room.save() ? "Multiplayer game saved" : "Room save failed");
        return;
    }
    QDir().mkpath(QFileInfo(savePath).path());
    inform(w.save(savePath) ? "Game saved" : "Save failed");
}
void Game::resume() {
    if (room.mode != Session::Offline)
        return;
    if (!w.load(savePath)) {
        inform("No readable save for this map");
        return;
    }
    setup = local = agents = confirm = search = false;
    speed = tab = 0;
    fiscalTier = State;
    selected = w.home;
    selectedProject = -1;
    customSite = false;
    chooseTool(Inspect);
    country();
    inform("Restored   ·   Space to run");
}
void Game::toggleLocal() {
    if (local) {
        inspected.reset();
        local = agents = false;
        fiscalTier = State;
        country();
    } else {
        local = true;
        fiscalTier = Local;
        if (!room.active())
            w.home = selected;
        focus(w.home, true);
    }
}
void Game::chooseTool(int k) {
    rows = false;
    inspected.reset();
    dirty |= selectedProject >= 0;
    tool = k;
    draft.clear();
    moving = -1;
    style = 0;
    floors = 0;
    scale = 1;
    curve = chain = false;
    selectedProject = -1;
    update();
}
void Game::chooseSpeed(int s) {
    if (room.guest()) {
        inform("Only the host can change network time");
        return;
    }
    if (room.host())
        room.setSpeed(s);
    speed = s;
    if (s)
        priorSpeed = s;
    carry = 0;
    update();
}
void Game::zoom(P mouse, double factor) {
    P a = world(mouse);
    mpp = clamp(mpp * factor, .13, 1450.);
    centre += a - world(mouse);
    invalidate();
}
void Game::tick() {
    auto t = clock.elapsed();
    int dt = clamp(int(t - last), 0, 120);
    last = t;
    if (!setup && speed && (room.active() || (!confirm && !help && !installPrompt && !accounts && !ledger))) {
        if (!room.guest())
            carry += dt * speed;
        if (carry >= 2500) {
            carry -= 2500;
            if (room.host()) {
                room.advance();
                if (w.month % 6 == 0 && !room.save())
                    inform("Room autosave failed");
            } else if (!room.guest())
                w.tick();
            if (layer == 3)
                dirty = true;
            update();
        }
        if (agents && local && mpp < 20) {
            simTime += dt * .001 * std::sqrt(speed);
            update();
        }
    }
    if (!notice.isEmpty() && t > until) {
        notice.clear();
        update();
    }
}
Hit *Game::hovered() {
    for (auto i = hits.rbegin(); i != hits.rend(); ++i)
        if (i->rect.contains(pointer))
            return &*i;
    return nullptr;
}
P Game::snapped(P p) const {
    if (!snap || !route(tool))
        return p;
    P best = p;
    double limit = 12 * mpp;
    auto test = [&](P v) {
        double d = dist(p, v);
        if (d < limit) {
            best = v;
            limit = d;
        }
    };
    int town = w.nearest(p, limit);
    if (town >= 0)
        test(w.towns[town].pos);
    for (auto &r : w.projects) {
        if (!route(r.kind)) {
            test(r.line[0]);
            continue;
        }
        for (int i = 1; i < r.line.size(); i++)
            test(project(p, r.line[i - 1], r.line[i]));
    }
    if (!draft.isEmpty() && best == p) {
        if (std::abs(p.x() - draft.last().x()) < 6 * mpp)
            best.setX(draft.last().x());
        if (std::abs(p.y() - draft.last().y()) < 6 * mpp)
            best.setY(draft.last().y());
    }
    return best;
}
int Game::pick(P p, bool ownedOnly) const {
    int idx = -1;
    double limit = std::max(14., 11 * mpp);
    for (int j = 0; j < int(w.projects.size()); j++) {
        auto &r = w.projects[j];
        if (ownedOnly && r.original)
            continue;
        auto test = [&](P v) {
            if (double d = dist(p, v); d < limit) {
                idx = j;
                limit = d;
            }
        };
        if (!route(r.kind)) {
            const P base = r.line.first();
            if ((r.kind == Housing || r.kind == Office) && mpp < 3) {
                // Invert the roof projection used by drawMap, including tilt.
                P roof = base + P(0, r.storeys() * 3.2 * (1 - tilt()) * 1.6 / tilt());
                test(project(p, base, roof));
            } else
                test(base);
        } else
            for (int i = 1; i < r.line.size(); i++)
                test(project(p, r.line[i - 1], r.line[i]));
    }
    return idx;
}
Project Game::preview(bool ghost) const {
    Project p;
    p.kind = tool;
    p.scale = scale;
    p.style = style;
    p.floors = floors;
    p.line = draft;
    if (ghost)
        p.line << snapped(world(pointer));
    if (curve && route(tool) && p.line.size() == 3) {
        auto a = p.line[0], b = p.line[1], c = p.line[2];
        p.line.clear();
        for (int i = 0; i <= 32; i++) {
            double t = i / 32.;
            p.line << a * ((1 - t) * (1 - t)) + b * (2 * t * (1 - t)) + c * (t * t);
        }
    }
    return p;
}
void Game::finish() {
    if (!route(tool) || draft.size() < 2)
        return;
    auto p = preview(false);
    QString error = room.active() ? post(Session::construction(p)) : w.build(p);
    if (error.isEmpty()) {
        if (!room.guest())
            inform("Built " + km(length(p.line)) + "   ·   zł " + QString::number(w.cost(p), 'f', 1) + " m");
        draft.clear();
        invalidate();
    } else {
        inform(error);
        draft.removeLast();
    }
}
Line Game::rowSites(P end) const {
    Line sites;
    if (draft.isEmpty())
        return sites;
    P a = draft.first();
    double d = dist(end, a);
    int pieces = std::min(40, 1 + int(d / 32.));
    for (int i = 0; i < pieces; i++)
        sites << a + (end - a) * (i * 32. / std::max(1., d));
    return sites;
}
void Game::mapClick(P at) {
    if (search) {
        search = false;
        update();
        return;
    }
    P p = world(at);
    inspected.reset();
    if (setup || tool == Inspect) {
        for (auto &[r, i] : labels)
            if (r.contains(at)) {
                focus(i, false);
                return;
            }
        if (!setup) {
            selectedProject = pick(p);
            if (selectedProject >= 0) {
                tab = 0;
                invalidate();
                return;
            }
            for (auto it = lots.rbegin(); it != lots.rend(); ++it)
                if (it->first.containsPoint(at, Qt::OddEvenFill)) {
                    inspected = *it->second;
                    update();
                    return;
                }
        }
        if (!w.playable(p)) {
            inform("Select a playable location");
            return;
        }
        if (setup && terrain.buildable(p)) {
            custom = p;
            customSite = true;
            selected = w.nearest(p);
            invalidate();
            return;
        }
        focus(w.nearest(p), false);
        return;
    }
    if (route(tool)) {
        auto s = snapped(p);
        if (!draft.isEmpty() && dist(draft.last(), s) < 1)
            return;
        draft << s;
        if ((!curve && !chain && draft.size() == 2) || (curve && draft.size() == 3))
            finish();
    } else if (tool == Erase) {
        if (room.active()) {
            auto error = post(Session::edit(pick(p, true), "erase"));
            if (!error.isEmpty())
                inform(error);
            else if (room.host())
                inform("Project removed");
            return;
        }
        if (w.erase(pick(p, true))) {
            selectedProject = -1;
            inform("Removed   ·   25% returned to the original payer");
            invalidate();
        } else
            inform("Choose a project you built");
    } else if (tool == Move) {
        if (moving < 0) {
            moving = pick(p, true);
            if (moving >= 0 && (!room.canEdit(moving) || route(w.projects[moving].kind)))
                moving = -1;
            inform(moving < 0 ? "Select a player building" : "Choose its new location");
        } else if (room.active()) {
            auto error = post(Session::edit(moving, "move", p));
            moving = -1;
            if (!error.isEmpty())
                inform(error);
        } else if (w.move(moving, p)) {
            moving = -1;
            invalidate();
            inform("Building moved");
        } else
            inform("Choose free land within the paying authority");
    } else {
        if (rows && draft.isEmpty()) {
            draft << p;
            inform("Click again to place a row of up to 40 lots");
            return;
        }
        if (rows) {
            Line sites = rowSites(p);
            draft.clear();
            int built = 0;
            Project lot;
            lot.kind = tool;
            lot.scale = scale;
            lot.style = style;
            lot.floors = floors;
            if (room.active()) {
                lot.line = sites;
                auto error = post(Session::construction(lot, true));
                if (!error.isEmpty())
                    inform(error);
                return;
            }
            QString error;
            for (P site : sites) {
                lot.line = {site};
                if (!(error = w.build(lot, true)).isEmpty())
                    break;
                selected = w.projects.back().owner;
                built++;
            }
            if (built)
                w.rebuild();
            inform(num(built) + " lots built" + (error.isEmpty() ? QString() : "   /   " + error));
            invalidate();
            return;
        }
        Project b;
        b.kind = tool;
        b.scale = scale;
        b.style = style;
        b.floors = floors;
        b.line = {p};
        if (room.active()) {
            auto error = post(Session::construction(b));
            if (!error.isEmpty())
                inform(error);
            return;
        }
        QString error = w.build(b);
        if (error.isEmpty()) {
            selected = w.projects.back().owner;
            invalidate();
            inform(QString(items[tool].name) + " built in " + w.towns[selected].name);
        } else
            inform(error);
    }
    update();
}
void Game::mousePressEvent(QMouseEvent *e) {
    pointer = pressAt = prior = e->position() / ui;
    pressed = true;
    drag = false;
    pan = false;
    if (e->button() == Qt::RightButton) {
        pressed = false;
        if (!draft.isEmpty())
            draft.clear();
        else
            chooseTool(Inspect);
        update();
        return;
    }
    pan = e->button() == Qt::MiddleButton || !hovered();
}
void Game::mouseMoveEvent(QMouseEvent *e) {
    pointer = e->position() / ui;
    if (pressed && pan) {
        if (dist(pointer, pressAt) > 3)
            drag = true;
        if (drag) {
            centre += world(prior) - world(pointer);
            invalidate();
        }
    }
    prior = pointer;
    auto h = hovered();
    setCursor(drag              ? Qt::ClosedHandCursor
              : h && h->click   ? Qt::PointingHandCursor
              : tool == Inspect ? Qt::ArrowCursor
                                : Qt::CrossCursor);
    update();
}
void Game::mouseReleaseEvent(QMouseEvent *e) {
    pointer = e->position() / ui;
    if (pressed && !drag && e->button() == Qt::LeftButton) {
        if (auto h = hovered()) {
            auto a = h->click;
            if (a && h->rect.contains(pressAt))
                a();
        } else if (pan)
            mapClick(pointer);
    }
    pan = drag = pressed = false;
    update();
}
void Game::mouseDoubleClickEvent(QMouseEvent *e) {
    pointer = e->position() / ui;
    if (hovered())
        return;
    if (chain)
        finish();
    else if (tool == Inspect)
        zoom(pointer, .33);
}
void Game::wheelEvent(QWheelEvent *e) {
    pointer = e->position() / ui;
    if (!hovered())
        zoom(pointer, std::pow(.71, e->angleDelta().y() / 120.));
}
void Game::keyPressEvent(QKeyEvent *e) {
    int k = e->key();
    if (k == Qt::Key_Escape) {
        if (ledger)
            ledger = false;
        else if (accounts)
            accounts = false;
        else if (confirm || help || installPrompt || stats)
            confirm = help = installPrompt = stats = false;
        else if (inspected)
            inspected.reset();
        else if (search)
            search = false;
        else if (!draft.isEmpty())
            draft.clear();
        else if (tool != Inspect)
            chooseTool(Inspect);
        else if (selectedProject >= 0) {
            selectedProject = -1;
            invalidate();
        } else if (!setup)
            confirm = true;
    } else if (ledger) {
        return;
    } else if (search) {
        if (k == Qt::Key_Backspace)
            query.chop(1);
        else if (k == Qt::Key_Return) {
            if (firstMatch >= 0) {
                focus(firstMatch, local);
                if (!local) {
                    centre = w.towns[selected].pos;
                    mpp = std::min(mpp, 180.);
                    invalidate();
                }
            }
        } else if (!e->text().isEmpty() && e->text().front().isPrint() && query.size() < 45)
            query += e->text();
    } else if (accounts) {
        if (k == Qt::Key_F2)
            accounts = false;
    } else if (help || confirm || installPrompt || stats)
        return;
    else if (k == Qt::Key_F) {
        openSearch();
    } else if (k == Qt::Key_Home)
        country();
    else if (k == Qt::Key_Plus || k == Qt::Key_Equal)
        zoom(anchor(), .6);
    else if (k == Qt::Key_Minus)
        zoom(anchor(), 1 / .6);
    else if (k == Qt::Key_F11)
        isFullScreen() ? showNormal() : showFullScreen();
    else if (k == Qt::Key_F3 && (setup || room.active()))
        lobby();
    else if (k == Qt::Key_F1)
        help = true;
    else if (!setup) {
        if (k == Qt::Key_F2)
            showBudget(fiscalTier);
        if (k == Qt::Key_Space)
            chooseSpeed(speed ? 0 : priorSpeed);
        if (k == Qt::Key_L)
            toggleLocal();
        if (k == Qt::Key_N)
            stats = true;
        if (k == Qt::Key_T && local)
            agents = !agents;
        if (k == Qt::Key_R)
            chooseTool(Road);
        if (k == Qt::Key_G)
            chooseTool(Rail);
        if (k == Qt::Key_B)
            chooseTool(Erase);
        if (k == Qt::Key_Return)
            finish();
        if (k == Qt::Key_Backspace && !draft.isEmpty())
            draft.removeLast();
        if (k == Qt::Key_F5)
            save();
        if (k == Qt::Key_Tab) {
            compact = !compact;
            invalidate();
        }
    }
    update();
}
void Game::closeEvent(QCloseEvent *e) {
    if (!setup && !room.guest()) {
        QDir().mkpath(QFileInfo(savePath).path());
        if (!(room.host() ? room.save() : w.save(savePath))) {
            if (QMessageBox::warning(
                    this, "Save failed", "Wisła could not write the save. Close without saving?",
                    QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
                e->ignore();
                return;
            }
        }
    }
    e->accept();
}
void Game::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.scale(ui, ui);
    p.setRenderHint(QPainter::Antialiasing);
    if (dirty || background.isNull()) {
        background = QImage(size(), QImage::Format_RGB32);
        QPainter b(&background);
        b.scale(ui, ui);
        b.setRenderHint(QPainter::Antialiasing);
        drawMap(b);
        dirty = false;
    }
    p.drawImage(R(0, 0, W, H), background);
    drawTraffic(p);
    overlay(p);
    hits.clear();
    hud(p);
}
int main(int argc, char **argv) {
    QApplication app(argc, argv);
    QApplication::setApplicationName("Wisla");
    QApplication::setOrganizationName("Gyerchak");
    QApplication::setOrganizationDomain("gyerchak.github.io");
    const auto args = app.arguments();
    const bool batch = args.contains("--test") || args.contains("--smoke") || args.contains("--install-map");
    try {
        app.setQuitOnLastWindowClosed(false);
        if (!bootstrap::prepare(args))
            return 0;
        app.setQuitOnLastWindowClosed(true);
        Game game;
#ifdef WISLA_TESTS
        if (args.contains("--test")) {
            game.runTest();
            return 0;
        }
#endif
#if defined(Q_OS_IOS) || defined(Q_OS_ANDROID)
        QObject::connect(&app, &QGuiApplication::applicationStateChanged, &game,
                         [&game](Qt::ApplicationState state) {
                             if (state != Qt::ApplicationActive && !game.setup)
                                 game.save();
                         });
        game.showFullScreen();
#else
        game.showMaximized();
#endif
        return app.exec();
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        if (!batch)
            QMessageBox::critical(nullptr, "Wisła", e.what());
        return 1;
    }
}
