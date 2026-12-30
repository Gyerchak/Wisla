#include "session.hpp"
#include <QThread>
#include <iostream>
#define CHECK(v)                                                                                             \
    do {                                                                                                     \
        if (!(v)) {                                                                                          \
            std::cerr << "Multiplayer line " << __LINE__ << ": " #v << "\n";                                 \
            return 1;                                                                                        \
        }                                                                                                    \
    } while (0)
static bool until(std::function<bool()> done, int ms = 8000) {
    QElapsedTimer timer;
    timer.start();
    while (!done() && timer.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 15);
        QThread::msleep(3);
    }
    return done();
}
static Project projectAt(int kind, P at) {
    Project p;
    p.kind = kind;
    p.line = {at};
    return p;
}
int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    Terrain terrain;
    World master(terrain), east(terrain), west(terrain);
    Session host(master), polish(east), german(west);
    QDir().mkpath("scratch");
    host.saveFile = "scratch/multiplayer-test.json";
    auto before = master.state();
    const auto wa = master.find("Warszawa"), kr = master.find("Kraków");
    const auto warsaw = master.towns[wa].pos, krakow = master.towns[kr].pos;
    CHECK(host.open("Ania", "146501", 0, true, false, QHostAddress::LocalHost));
    CHECK(master.shared && master.fixedTowns == 3209 && host.port() != 0);
    const auto go = master.find("Görlitz");
    CHECK(go >= 3203);
    const auto germanCentre = master.towns[go].pos;
    for (int i = 3203; i < master.fixedTowns; i++) {
        const auto &t = master.towns[i];
        CHECK(master.municipalCode(t.pos) == t.code && master.location(t.pos) == t.gov);
        CHECK(master.playable(t.pos) && t.pop > 0);
    }
    int rejected = 0;
    german.ended = [&] { rejected++; };
    auto join = [&](Session &s, QString name, QString area, QString key) {
        s.join("127.0.0.1", host.port(), key, name, area);
    };
    join(german, "Tim", "DE409676", "bad");
    CHECK(until([&] { return rejected == 1; }));
    CHECK(!german.active() && host.players.size() == 1);
    join(german, "Tim", "146501", host.invite);
    CHECK(until([&] { return rejected == 2; }));
    CHECK(host.players.size() == 1);
    join(polish, "Ola", "126101", host.invite);
    join(german, "Tim", "DE409676", host.invite);
    CHECK(until([&] {
        return host.players.size() == 3 && polish.guest() && german.guest() && polish.players.size() == 3;
    }));
    CHECK(east.home == kr && west.home == go && master.home == wa);
    CHECK(east.graph.nodes.empty() && west.graph.edges.empty());
    CHECK(until([&] { return host.checkpoints.size() == 3; }));
    CHECK(host.city.area == "146501" && polish.city.area == "126101" && german.city.area == "DE409676");
    const int first = master.projects.size();
    int notices = 0;
    QString msg;
    polish.message = [&](QString text) {
        msg = text;
        notices++;
    };
    auto rejectCommand = [&](QJsonObject action) {
        int count = notices;
        polish.submit(action);
        return until([&] { return notices > count; }) && !msg.contains("confirmed");
    };
    CHECK(rejectCommand(Session::construction(projectAt(Housing, warsaw))));
    CHECK(rejectCommand({{"action", "rate"}, {"code", "PL"}, {"value", 0}}));
    CHECK(rejectCommand(Session::edit(0, "service", {}, 2)));
    CHECK(rejectCommand({{"action", "grant"}, {"code", "126101"}, {"value", 500}}));
    CHECK(rejectCommand({{"action", "build"}, {"kind", Housing}, {"path", QJsonArray{QJsonArray{1, 1}}}}));
    CHECK(master.projects.size() == size_t(first));
    Project rail;
    rail.kind = Rail;
    rail.line = {krakow, germanCentre};
    CHECK(rejectCommand(Session::construction(rail)));
    CHECK(!host.submit(Session::construction(projectAt(Park, krakow))).isEmpty());
    auto house = projectAt(Housing, krakow);
    house.floors = 6;
    auto foreign = projectAt(Office, germanCentre);
    foreign.floors = 5;
    polish.submit(Session::construction(house));
    german.submit(Session::construction(foreign));
    CHECK(until([&] {
        return east.projects.size() == size_t(first + 2) && west.projects.size() == east.projects.size();
    }));
    CHECK(master.towns[kr].publicHomes.buildings == 1 && master.towns[go].units[Office] > 0);
    int h = master.projects[first].kind == Housing ? first : first + 1;
    CHECK(rejectCommand(Session::edit(h, "move", warsaw)));
    CHECK(rejectCommand(Session::edit(h == first ? first + 1 : first, "erase")));
    Project street;
    street.kind = Road;
    street.line = {krakow + P(20, 0), krakow + P(100, 0)};
    polish.submit(Session::construction(street));
    CHECK(until([&] { return master.projects.size() == size_t(first + 3); }));
    CHECK(master.projects.back().municipal);
    auto links = master.graph.edges.size();
    CHECK(master.international(rail));
    double reserves = master.budgets[0].cash;
    master.budgets[0].cash = 0;
    CHECK(!host.submit(Session::construction(rail)).isEmpty());
    CHECK(master.projects.size() == size_t(first + 3));
    master.budgets[0].cash = reserves;
    auto result = host.submit(Session::construction(rail));
    if (!result.isEmpty())
        std::cerr << result.toStdString() << '\n';
    CHECK(result.isEmpty() && master.projects.back().payer == 0);
    CHECK(master.graph.edges.size() > links);
    CHECK(until([&] {
        return west.projects.size() == master.projects.size() &&
               east.projects.size() == master.projects.size();
    }));
    CHECK(west.projects.back().people == master.projects.back().people && west.projects.back().people > 0);
    CHECK(west.graph.edges.empty());
    polish.submit({{"action", "rate"}, {"code", "126101"}, {"value", 6}});
    CHECK(
        until([&] { return master.taxRate(master.towns[kr]) == 20 && west.taxRate(west.towns[kr]) == 20; }));
    CHECK(master.taxRate(master.towns[wa]) == 18);
    host.setSpeed(3);
    host.advance();
    CHECK(
        until([&] { return east.month == 1 && west.month == 1 && host.checkpoints["DE409676"].month == 1; }));
    CHECK(east.towns[wa].pop == master.towns[wa].pop && polish.speed == 3);
    CHECK(west.towns[kr].workforce == master.towns[kr].workforce);
    CHECK(host.save());
    auto cityState = german.city.state();
    german.stop();
    CHECK(until([&] { return host.players.size() == 2; }));
    join(german, "Jan", "DE409676", host.invite);
    CHECK(until([&] { return german.guest(); }));
    CHECK(german.city.state() == cityState);
    const auto cash = master.budgets[0].cash;
    host.stop();
    CHECK(until([&] { return !polish.active() && !german.active(); }));
    CHECK(host.open("Ania", "146501", 0, false, true, QHostAddress::LocalHost));
    CHECK(master.month == 1 && master.settled && master.budgets[0].cash == cash &&
          master.projects.size() == size_t(first + 4));
    CHECK(host.checkpoints["DE409676"].state() == cityState);
    host.stop();
    CHECK(host.open("Ania", "146501", 0, false, false, QHostAddress::LocalHost));
    CHECK(master.pop == 0 && master.projects.size() == 4);
    std::vector<std::unique_ptr<World>> worlds;
    std::vector<std::unique_ptr<Session>> guests;
    for (QString area : {"126101", "DE62430", "DE409676", "CZ437002", "CZ437354", "CZ439073", "SK1859537"}) {
        worlds.push_back(std::make_unique<World>(terrain));
        guests.push_back(std::make_unique<Session>(*worlds.back()));
        join(*guests.back(), "Player " + area, area, host.invite);
    }
    CHECK(until(
        [&] {
            return host.players.size() == 8 && host.checkpoints.size() == 8 &&
                   std::all_of(guests.begin(), guests.end(),
                               [](auto &peer) { return peer->guest() && peer->players.size() == 8; });
        },
        20000));
    auto previous = rejected;
    join(german, "Extra", "026401", host.invite);
    CHECK(until([&] { return rejected > previous; }));
    CHECK(host.players.size() == 8);
    guests.back()->submit(Session::construction(projectAt(Housing, master.towns[master.find("Žilina")].pos)));
    CHECK(until([&] { return master.projects.size() == 5; }));
    host.advance();
    CHECK(until(
        [&] {
            return std::all_of(worlds.begin(), worlds.end(),
                               [](auto &x) { return x->month == 1 && x->pop > 0 && x->graph.edges.empty(); });
        },
        20000));
    std::cout << "Eight players, four countries, empty world and capacity limit passed.\n";
    host.stop();
    master.reset(true);
    CHECK(before == master.state());
    master.reset(true, false, false, true);
    CHECK(host.open("Ania", "146501", 0, true, false, QHostAddress::LocalHost));
    CHECK(master.continental && master.budgetIndex.contains("DE-2950159") &&
          master.budgetIndex.contains("MN-2028462"));
    CHECK(polish.mode == Session::Offline && german.mode == Session::Offline);
    german.message = [](QString s) { std::cerr << "DE: " << s.toStdString() << "\n"; };
    polish.message = [](QString s) { std::cerr << "MN: " << s.toStdString() << "\n"; };
    host.message = [](QString s) { std::cerr << "Host: " << s.toStdString() << "\n"; };
    join(german, "Alex", "DE-2950159", host.invite);
    join(polish, "Naraa", "MN-2028462", host.invite);
    CHECK(until([&] { return german.guest() && polish.guest() && host.checkpoints.size() == 3; }, 20000));
    CHECK(west.towns[west.home].nation == "DE" && east.towns[east.home].nation == "MN");
    auto berlin = west.towns[west.home].pos, ulaan = east.towns[east.home].pos;
    CHECK(west.continental && east.continental && east.replica && east.graph.edges.empty());
    german.submit(Session::construction(projectAt(Housing, berlin)));
    CHECK(until([&] { return master.projects.size() == 5; }));
    polish.submit(Session::construction(projectAt(Mill, ulaan)));
    CHECK(until([&] { return master.projects.size() == 6; }));
    rail.line = {berlin, ulaan};
    rail.style = 1;
    CHECK(host.submit(Session::construction(rail)).isEmpty());
    CHECK(until([&] { return east.projects.size() == 7; }));
    CHECK(west.projects.back().payer == 0 && master.international(master.projects.back()));
    double old = master.materials;
    host.advance();
    CHECK(until([&] { return host.checkpoints.value("MN-2028462").month == 1; }));
    CHECK(east.materials == master.materials && old != east.materials);
    CHECK(west.supply.state() == master.supply.state());
    CHECK(!master.graph.connections.empty() && east.graph.connections.empty());
    CHECK(host.submit({{"action", "supply"}, {"code", "DE"}, {"value", 2}}).isEmpty());
    CHECK(until([&] { return west.supply.countries.value("DE").order == 2; }));
    CHECK(host.submit({{"action", "plan"}, {"code", "DE"}, {"value", 80}}).isEmpty());
    CHECK(until([&] { return east.allocation("DE") == 80 && west.allocation("DE") == 80; }));
    CHECK(west.allocation("MN") == 50 && master.allocation("PL") == 50);
    CHECK(!host.submit({{"action", "plan"}, {"code", "DE-2950159"}, {"value", 40}}).isEmpty());
    host.stop();
    CHECK(until([&] { return !polish.active() && !german.active(); }));
    std::cout << "Pass: three continental seats, real city IDs and shared freight policy\n";
    std::cout << "Pass: host + two clients, isolation, cross-border flow, saves, reconnect\n";
}
