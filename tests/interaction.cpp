#include "game.hpp"
#include <QApplication>
#include <QDialog>
#include <QListWidget>
#include <QPushButton>
#include <iostream>
void Game::runTest() {
    pulse.stop();
    auto out = qEnvironmentVariable("WISLA_CAPTURE", "scratch/ui");
    QDir().mkpath(out);
    QDir().mkpath("scratch");
    QDir().mkpath("docs");
    auto frame = [&](QString tag) {
        QImage img(size(), QImage::Format_RGB32);
        render(&img);
        if (!img.save(out + "/" + tag + ".png"))
            throw std::runtime_error("frame write failed");
        std::cout << tag.toStdString() << "  " << visibleCount << " footprints, " << paths.size()
                  << " paths, " << vehicleCount << " agents\n";
    };
    auto click = [&](P pt) {
        pointer = pt;
        if (auto h = hovered(); h && h->click) {
            auto action = h->click;
            action();
        } else
            mapClick(pt);
        update();
    };
    resize(1440, 900);
    dimensions();
    country();
    savePath = "scratch/no-persistence-at-start.json";
    frame("start");
    savePath = "scratch/ui-test-save.json";
    click({173, std::max(88., H * .5 - 263) + 485});
    if (setup)
        throw std::runtime_error("start click failed");
    notice.clear();
    frame("country");
    click({177, 297});
    if (!ledger || ledgerNational)
        throw std::runtime_error("district ledger");
    frame("households");
    click({W / 2 - 480 + 831, H / 2 - 319 + 39});
    if (!ledgerNational)
        throw std::runtime_error("Poland ledger");
    frame("national-housing");
    ledger = false;
    frame("country");
    click({180, 531});
    if (!local)
        throw std::runtime_error("local click failed");
    agents = true;
    simTime = 7;
    speed = 1;
    frame("warszawa");
    if (visibleCount < 40 || paths.empty() || !vehicleCount)
        throw std::runtime_error("local features missing");
    mpp = .39;
    invalidate();
    frame("street");
    auto before = w.state();
    simTime += 15;
    frame("traffic-check");
    if (w.state() != before)
        throw std::runtime_error("agents changed economy");
    bool picked = false;
    for (auto &lot : lots) {
        auto at = lot.first.boundingRect().center();
        if (!R(450, 200, 500, 280).contains(at) || !lot.first.containsPoint(at, Qt::OddEvenFill))
            continue;
        mapClick(at);
        if (inspected) {
            picked = true;
            break;
        }
    }
    if (!picked)
        throw std::runtime_error("building inspection failed");
    frame("building");
    inspected.reset();
    focus(w.find("Przeworsk"), true);
    w.home = selected;
    frame("przeworsk");
    if (visibleCount == 0)
        throw std::runtime_error("extra county missing");
    focus(w.find("Warszawa"), true);
    w.home = selected;
    toggleLocal();
    chooseTool(Rail);
    draft << w.towns[w.find("Poznań")].pos;
    pointer = screen(w.towns[w.find("Wrocław")].pos);
    frame("construction");
    mapClick(pointer);
    if (w.projects.size() != 5)
        throw std::runtime_error("route click failed");
    chooseTool(Inspect);
    tab = 2;
    resize(960, 640);
    dimensions();
    country();
    notice.clear();
    frame("compact");
    save();
    resume();
    if (w.projects.size() != 5)
        throw std::runtime_error("save/load failed");
    notice.clear();
    for (int i = 0; i < 15; i++)
        w.tick();
    // Check the budget hit targets at the compact window size.
    showBudget(State);
    frame("state-budget");
    showBudget(County);
    frame("county-budget");
    showBudget(Local);
    frame("government");
    double x = W / 2 - 419, y = H / 2 - 315;
    auto &fund = w.budgets[accountId()];
    double cash = fund.cash;
    click({x + 470, y + 472});
    if (fund.cash != cash + 5)
        throw std::runtime_error("budget transfer failed");
    click({x + 788, y + 245});
    if (fund.rate != 5)
        throw std::runtime_error("local tax button failed");
    click({x + 520, y + 133});
    frame("regional-budget");
    if (fiscalTier != Region)
        throw std::runtime_error("regional selector failed");
    click({x + 677, y + 42});
    if (accounts || tab != 2 || mpp > 620)
        throw std::runtime_error("budget map failed");
    frame("region");
    country();
    tab = 0;
    fiscalTier = State;
    stats = true;
    frame("statistics");
    stats = false;
    help = true;
    frame("guide");
    help = false;
    w.reset(false);
    setup = true;
    country();
    frame("empty");
    start(false);
    toggleLocal();
    chooseTool(Housing);
    scale = 2;
    frame("floor-design");
    click({W / 2 - 223 + 390, H - 256 + 23});
    if (floors != 7)
        throw std::runtime_error("floor increment");
    frame("seven-floors");
    rows = true;
    mapClick(anchor());
    mapClick(anchor() + P(119., 0));
    if (w.projects.size() != 9)
        throw std::runtime_error("row tool");
    if (w.projects.back().storeys() != 7 || w.towns[selected].publicHomes.floors != 35)
        throw std::runtime_error("wrong row storeys");
    chooseTool(Office);
    mapClick(anchor() + P(50., 60));
    chooseTool(Road);
    mapClick(anchor() + P(-120., 30));
    mapClick(anchor() + P(195., 30));
    for (int i = 0; i < 6; i++)
        w.tick();
    if (w.pop < 1 || w.projects.size() != 11)
        throw std::runtime_error("new district");
    notice.clear();
    chooseTool(Inspect);
    mpp = .38;
    invalidate();
    frame("new-town");
    auto &district = w.towns[selected];
    district.pop = district.homes + 10;
    w.assess();
    showHomes();
    frame("crowding");
    if (district.occupancy.penalty <= 0)
        throw std::runtime_error("missing crowding penalty");

    backToMenu();
    resize(1440, 900);
    dimensions();
    country();
    bool inspectedLobby = false;
    QTimer::singleShot(100, this, [&] {
        auto dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        auto list = dialog->findChild<QListWidget *>();
        inspectedLobby = list && list->count() == 2485;
        dialog->grab().save(out + "/multiplayer.png");
        dialog->reject();
    });
    lobby();
    if (!inspectedLobby)
        throw std::runtime_error("Missing lobby areas");
    room.saveFile = "scratch/ui-multiplayer.json";
    if (!room.open("Ania", "146501", 0, true, false, QHostAddress::LocalHost))
        throw std::runtime_error("Unable to start local test host");
    Game guest;
    guest.pulse.stop();
    guest.resize(1200, 780);
    guest.dimensions();
    guest.room.join("127.0.0.1", room.port(), room.invite, "Tomas", "CZ437354");
    auto waitFor = [&](auto predicate) {
        QElapsedTimer timer;
        timer.start();
        while (!predicate() && timer.elapsed() < 7000) {
            QApplication::processEvents(QEventLoop::AllEvents, 20);
            QThread::msleep(3);
        }
        if (!predicate())
            throw std::runtime_error("Lobby sync timeout");
    };
    waitFor([&] { return guest.room.guest() && room.checkpoints.size() == 2; });
    if (!guest.local || guest.w.towns[guest.selected].name != "Ostrava")
        throw std::runtime_error("Wrong guest city");
    guest.chooseTool(Housing);
    guest.mapClick(guest.anchor());
    waitFor([&] { return guest.w.projects.size() == 5; });
    guest.chooseTool(Inspect);
    guest.chooseSpeed(8);
    if (guest.speed != 0)
        throw std::runtime_error("Guest controlled host speed");
    Project cross;
    cross.kind = Rail;
    cross.line = {w.towns[w.find("Kraków")].pos, w.towns[w.find("Ostrava")].pos};
    if (!room.submit(Session::construction(cross)).isEmpty())
        throw std::runtime_error("Shared rail purchase");
    room.advance();
    waitFor([&] { return guest.w.month == 1 && guest.w.projects.size() == 6; });
    toggleLocal();
    notice.clear();
    frame("network");
    guest.notice.clear();
    guest.toggleLocal();
    QImage view(guest.size(), QImage::Format_RGB32);
    guest.render(&view);
    view.save(out + "/client.png");
    bool checkedPanel = false;
    QTimer::singleShot(100, &guest, [&] {
        auto dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        auto list = dialog->findChild<QListWidget *>();
        checkedPanel = list && list->count() == 2;
        dialog->grab().save(out + "/players.png");
        dialog->reject();
    });
    guest.roomPanel();
    if (!checkedPanel)
        throw std::runtime_error("Guest roster failed");
    bool hostLink = false;
    QTimer::singleShot(100, this, [&] {
        auto dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        for (auto button : dialog->findChildren<QPushButton *>())
            if (button->text().startsWith("Build ·")) {
                int n = int(w.projects.size());
                button->click();
                hostLink = int(w.projects.size()) == n + 1;
                break;
            }
        dialog->reject();
    });
    roomPanel();
    if (!hostLink)
        throw std::runtime_error("Host quick link failed");
    backToMenu();
    waitFor([&] { return guest.setup && !guest.room.active(); });
}
