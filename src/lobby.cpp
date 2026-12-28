#include "game.hpp"
#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDialog>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QNetworkInterface>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QVBoxLayout>

using namespace paint;
namespace {
struct Sheet : QDialog {
    QVBoxLayout *body;
    explicit Sheet(QWidget *parent, QString title) : QDialog(parent) {
        setWindowTitle("Wisła  /  " + title);
        resize(std::min(730, parent->width() - 20), std::min(670, parent->height() - 30));
        setStyleSheet(R"(
        QWidget {background:#f5f6ef;color:#122733;font:14px "Noto Sans";}
        QLabel#title {font-size:24px;font-weight:700;}
        QLabel#note {font-size:12px;color:#52666c;}
        QLabel#metric {background:#122733;color:#affaDA;border-radius:8px;padding:12px;font-weight:600;}
        QLabel#error {color:#963d29;font-weight:600;}
        QLineEdit,QComboBox,QSpinBox,QListWidget {background:white;color:#142d37;border:1px solid #cad7d1;border-radius:6px;padding:6px;selection-background-color:#1b7563;selection-color:white;}
        QListWidget::item {padding:5px 8px;}
        QListWidget::item:selected {background:#16715e;color:white;}
        QPushButton {border:none;background:#dfe9e2;color:#123442;font-weight:600;border-radius:8px;padding:10px 13px;}
        QPushButton:hover {background:#a5e3c9;}
        QPushButton#primary {background:#136d5e;color:white;}
        QPushButton#primary:hover {background:#195949;}
        QPushButton:disabled {background:#e2e7e2;color:#73837b;}
        QPushButton#exit {color:#973b2f;background:#f4ddd3;}
        )");
        auto layout = new QVBoxLayout(this);
        auto scroll = new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        auto pane = new QWidget;
        scroll->setWidget(pane);
        layout->addWidget(scroll);
        body = new QVBoxLayout(pane);
        body->setContentsMargins(15, 9, 15, 12);
        body->setSpacing(10);
        label(title, "title");
    }
    QLabel *label(QString content, QString name = "note") {
        auto l = new QLabel(content);
        l->setTextFormat(Qt::PlainText);
        l->setObjectName(name);
        l->setWordWrap(true);
        body->addWidget(l);
        return l;
    }
    QHBoxLayout *row() {
        auto row = new QHBoxLayout;
        body->addLayout(row);
        return row;
    }
    QPushButton *button(QHBoxLayout *row, QString label, QString name = {}) {
        auto b = new QPushButton(label);
        b->setAutoDefault(false);
        b->setObjectName(name);
        row->addWidget(b);
        return b;
    }
};
QString addressList() {
    QStringList addresses;
    for (const auto &ip : QNetworkInterface::allAddresses())
        if (ip.protocol() == QAbstractSocket::IPv4Protocol && !ip.isLoopback())
            addresses << ip.toString();
    if (addresses.isEmpty())
        addresses << "127.0.0.1";
    return addresses.join("   /   ");
}
} // namespace
void Game::showMyCity() {
    if (!room.active())
        return;
    local = true;
    compact = false;
    tab = 0;
    fiscalTier = Local;
    w.home = room.me.town;
    focus(w.home, true);
}
void Game::backToMenu() {
    room.stop();
    w.reset(true);
    selected = 0;
    setup = true;
    selectedProject = -1;
    customSite = compact = confirm = local = agents = accounts = ledger = stats = help = search =
        installPrompt = false;
    category = speed = carry = tab = 0;
    fiscalTier = State;
    inspected.reset();
    chooseTool(Inspect);
    country();
    hits.clear();
    labels.clear();
}
void Game::initRoom() {
    room.message = [this](QString s) { inform(s); };
    room.ended = [this] { backToMenu(); };
    room.joined = [this] {
        setup = confirm = accounts = ledger = customSite = search = agents = stats = help = false;
        carry = 0;
        speed = room.speed;
        seenRevision = room.revision;
        chooseTool(Inspect);
        showMyCity();
        hits.clear();
        labels.clear();
        inform(room.host() ? "Hosting   ·   F3 for invite   ·   Space starts time"
                           : "Joined   ·   F3 for players and city details");
    };
    room.refresh = [this] {
        speed = room.speed;
        if (seenRevision != room.revision) {
            seenRevision = room.revision;
            if (room.guest()) {
                moving = -1;
                selectedProject = -1;
                inspected.reset();
                hits.clear();
            }
            dirty = true;
        }
        if (layer == 3 || mpp >= 7)
            dirty = true;
        update();
    };
}
QString Game::post(QJsonObject action) {
    auto error = room.submit(action);
    if (error.isEmpty() && room.guest())
        inform("Waiting for host");
    return error;
}
bool Game::setPolicy(QString action, int id, int value) {
    auto error = post({{"action", action}, {"code", w.budgets[id].code}, {"value", value}});
    if (!error.isEmpty()) {
        grantNotice = error;
        inform(error);
        return false;
    }
    return true;
}
void Game::lobby() {
    if (room.active()) {
        roomPanel();
        return;
    }
    if (!setup || room.mode != Session::Offline)
        return;
    Sheet d(this, "Multiplayer");
    d.label("Up to 8 players on a trusted LAN or private VPN. Each player runs one municipality. The host "
            "runs shared time, intercity routes and international links.");
    auto type = d.row();
    auto role = new QComboBox;
    role->addItems({"Host a new game", "Join a game"});
    if (QFile::exists(room.saveFile))
        role->addItem("Resume hosted game");
    type->addWidget(role);
    auto player = new QLineEdit;
    player->setMaxLength(26);
    player->setPlaceholderText("Your player name");
    type->addWidget(player, 1);
    auto port = new QSpinBox;
    port->setRange(1, 65535);
    port->setValue(Session::defaultPort);
    port->setPrefix("Port  ");
    type->addWidget(port);
    auto server = d.row();
    auto host = new QLineEdit;
    host->setPlaceholderText("Host IPv4 address or name");
    auto key = new QLineEdit;
    key->setPlaceholderText("Room code");
    key->setMaxLength(16);
    server->addWidget(host);
    server->addWidget(key);
    auto note = d.label("", "metric");
    auto filters = d.row();
    auto countries = new QComboBox;
    countries->addItems({"All countries", "Poland", "Czechia", "Germany", "Slovakia"});
    auto filter = new QLineEdit;
    filter->setPlaceholderText("Filter municipalities");
    filters->addWidget(countries);
    filters->addWidget(filter, 1);
    auto list = new QListWidget;
    list->setMinimumHeight(155);
    d.body->addWidget(list, 1);
    QString initial = w.budgets[w.towns[selected].gov[Local]].code;
    auto addArea = [&](QString code, QString name, QString nation, QString region) {
        QString label = name + "    ·    " + nation;
        if (!region.isEmpty())
            label += "    /    " + region;
        auto item = new QListWidgetItem(label + "    ·    " + code, list);
        item->setData(Qt::UserRole, code);
        item->setData(Qt::UserRole + 1, nation);
        if (code == initial)
            list->setCurrentItem(item);
    };
    for (auto &b : w.budgets)
        if (b.tier == Local)
            addArea(b.code, b.name, "Poland", w.budgets[b.parent].name);
    for (auto entry : readJson(":/international/cities.json").array()) {
        auto o = entry.toObject();
        addArea(o["code"].toString(), o["name"].toString(), o["country"].toString(), {});
    }
    list->sortItems();
    list->scrollToItem(list->currentItem());
    auto updateFilter = [&] {
        auto plain = [](QString s) {
            return s.toLower()
                .replace("ł", "l")
                .normalized(QString::NormalizationForm_D)
                .remove(QRegularExpression("\\p{Mn}"));
        };
        auto needle = plain(filter->text().trimmed());
        QListWidgetItem *first = nullptr;
        for (int i = 0; i < list->count(); ++i) {
            auto item = list->item(i);
            bool hide = (countries->currentIndex() &&
                         item->data(Qt::UserRole + 1).toString() != countries->currentText()) ||
                        (!needle.isEmpty() && !plain(item->text()).contains(needle));
            item->setHidden(hide);
            if (!hide && !first)
                first = item;
        }
        if (!list->currentItem() || list->currentItem()->isHidden())
            list->setCurrentItem(first);
        if (list->currentItem())
            list->scrollToItem(list->currentItem());
    };
    connect(filter, &QLineEdit::textChanged, &d, updateFilter);
    connect(countries, &QComboBox::currentIndexChanged, &d, updateFilter);
    d.label("The room code and simulation traffic travel without encryption. Share the code privately. Only "
            "host on a network you trust.");
    auto status = d.label("", "error");
    auto bottom = d.row();
    auto cancel = d.button(bottom, "Cancel");
    bottom->addStretch();
    auto begin = d.button(bottom, "Host", "primary");
    auto options = [&] {
        int i = role->currentIndex();
        host->setVisible(i == 1);
        key->setVisible(i == 1);
        begin->setText(QStringList{"Host game", "Join game", "Resume game"}[i]);
        note->setText(
            i == 1   ? "Select an unclaimed municipality. The host supplies the game state."
            : i == 2 ? "Restore the last shared world. Players can reclaim saved areas."
                     : (w.settled ? "Populated" : "Empty") +
                           QString(" start   ·   Separate multiplayer save   ·   TCP %1").arg(port->value()));
    };
    options();
    connect(role, &QComboBox::currentIndexChanged, &d, options);
    connect(port, &QSpinBox::valueChanged, &d, options);
    connect(cancel, &QPushButton::clicked, &d, &QDialog::reject);
    QTimer monitor;
    host->setMaxLength(200);
    connect(&monitor, &QTimer::timeout, &d, [&] {
        if (room.active()) {
            d.accept();
            return;
        }
        if (room.mode == Session::Offline) {
            monitor.stop();
            status->setText(room.lastError);
            begin->setEnabled(true);
            role->setEnabled(true);
        }
    });
    connect(begin, &QPushButton::clicked, &d, [&] {
        auto item = list->currentItem();
        if (!item || item->isHidden() || player->text().trimmed().isEmpty()) {
            status->setText("Enter your name and select an area.");
            return;
        }
        auto code = item->data(Qt::UserRole).toString();
        int i = role->currentIndex();
        if (i == 1) {
            if (host->text().trimmed().isEmpty() || key->text().trimmed().size() != 16) {
                status->setText("Enter a host and its 16-character room code.");
                return;
            }
            status->setText("Connecting…");
            begin->setEnabled(false);
            role->setEnabled(false);
            room.join(host->text(), port->value(), key->text().trimmed(), player->text(), code);
            monitor.start(100);
        } else {
            if (!i && QFile::exists(room.saveFile)) {
                auto archive = QFileInfo(room.saveFile).path() + "/archive";
                auto file = archive + "/room-" +
                            QDateTime::currentDateTimeUtc().toString("yyyyMMdd-HHmmss-zzz") + ".json";
                if (!QDir().mkpath(archive) || !QFile::copy(room.saveFile, file)) {
                    status->setText("Could not archive previous multiplayer save.");
                    return;
                }
            }
            if (room.open(player->text(), code, port->value(), w.settled, i == 2))
                d.accept();
            else
                status->setText(room.lastError);
        }
    });
    d.exec();
    if (room.mode == Session::Joining) {
        room.stop();
        inform("Connection cancelled");
    }
    if (room.host())
        roomPanel();
}
void Game::roomPanel() {
    if (!room.active())
        return;
    Sheet d(this, room.host() ? "Host controls" : "Multiplayer");
    if (room.host()) {
        auto hosts = addressList();
        auto label = d.label(QString("Host   %1     ·     TCP %2\nRoom code    %3")
                                 .arg(hosts)
                                 .arg(room.port())
                                 .arg(room.invite),
                             "metric");
        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        auto buttons = d.row();
        auto copy = d.button(buttons, "Copy room code");
        auto clockButton = d.button(buttons, speed ? "Pause time" : "Start time");
        auto saveBtn = d.button(buttons, "Save world");
        connect(copy, &QPushButton::clicked, &d, [&, copy] {
            QApplication::clipboard()->setText(room.invite);
            copy->setText("Copied");
        });
        connect(clockButton, &QPushButton::clicked, &d, [&, clockButton] {
            chooseSpeed(speed ? 0 : 1);
            clockButton->setText(speed ? "Pause time" : "Start time");
        });
        connect(saveBtn, &QPushButton::clicked, &d,
                [&, saveBtn] { saveBtn->setText(room.save() ? "Saved" : "Save failed"); });
    } else
        d.label("The host manages shared time, long-distance routes and grants. Build inside your own "
                "municipality.");
    auto metrics = d.label("", "metric");
    auto roster = new QListWidget;
    roster->setMinimumHeight(125);
    d.body->addWidget(roster, 1);
    auto status = d.label("");
    auto draw = [&] {
        if (!room.active()) {
            d.reject();
            return;
        }
        auto &sim = room.city;
        metrics->setText(
            QString("%1   ·   %2 min commute   ·   %3% staffed   ·   %4% delivered   ·   %5 t queued")
                .arg(w.towns[room.me.town].name)
                .arg(sim.commuteMinutes, 0, 'f', 1)
                .arg(num(sim.workforce * 100), num(sim.delivery * 100), num(sim.backlog)));
        auto old = roster->currentItem() ? roster->currentItem()->data(Qt::UserRole).toString() : QString();
        roster->clear();
        for (auto &player : room.players) {
            auto &t = w.towns[player.town];
            auto item =
                new QListWidgetItem(QString("%1%2    ·    %3    /    %4    ·    %5 residents")
                                        .arg(player.name, player.code == room.me.code ? " (you)" : "", t.name,
                                             t.province, num(w.budgets[t.gov[Local]].residents)),
                                    roster);
            item->setData(Qt::UserRole, player.code);
            if (old == player.code)
                roster->setCurrentItem(item);
        }
        if (!roster->currentItem() && roster->count())
            roster->setCurrentRow(0);
    };
    draw();
    QTimer refresh;
    connect(&refresh, &QTimer::timeout, &d, draw);
    refresh.start(1200);
    if (room.host()) {
        d.label("Build a straight shared link between two player centres, or draw your own on the map.");
        auto choose = d.row();
        auto from = new QComboBox;
        auto to = new QComboBox;
        auto type = new QComboBox;
        type->addItems({"Rail", "Road"});
        auto link = d.button(choose, "Build link", "primary");
        choose->insertWidget(0, from, 1);
        choose->insertWidget(1, to, 1);
        choose->insertWidget(2, type);
        auto quote = [&, from, to, type, link] {
            if (!room.active())
                return;
            for (auto *box : {from, to}) {
                const QSignalBlocker block(box);
                QString id = box->currentData().toString();
                box->clear();
                for (auto &p : room.players)
                    box->addItem(w.towns[p.town].name, p.code);
                box->setCurrentIndex(box->findData(id) >= 0 ? box->findData(id)
                                     : box == from          ? 0
                                                            : std::min(1, box->count() - 1));
            }
            bool valid = from->currentIndex() != to->currentIndex();
            link->setEnabled(valid);
            if (!valid) {
                status->setText("Select two different player areas.");
                return;
            }
            Project route;
            route.kind = type->currentIndex() == 0 ? Rail : Road;
            for (auto *box : {from, to})
                route.line << w.towns[room.players.value(box->currentData().toString()).town].pos;
            link->setText("Build · zł " + num(w.cost(route)) + " m");
            status->setText((w.international(route) ? QString("International") : QString("Intercity")) +
                            "   /   " + km(length(route.line)) + "   /   " +
                            w.budgets[w.payerFor(route)].name);
        };
        auto refreshLink = [&, from, to, quote] {
            if (room.active() && (from->count() != room.players.size() ||
                                  !room.players.contains(from->currentData().toString()) ||
                                  !room.players.contains(to->currentData().toString())))
                quote();
        };
        quote();
        connect(&refresh, &QTimer::timeout, &d, refreshLink);
        for (auto *box : {from, to, type})
            connect(box, &QComboBox::currentIndexChanged, &d, quote);
        connect(link, &QPushButton::clicked, &d, [&, from, to, type, quote] {
            if (!room.active())
                return;
            Project route;
            route.kind = type->currentIndex() == 0 ? Rail : Road;
            for (auto *box : {from, to}) {
                auto code = box->currentData().toString();
                if (!room.players.contains(code)) {
                    quote();
                    return;
                }
                route.line << w.towns[room.players.value(code).town].pos;
            }
            auto error = post(Session::construction(route));
            status->setText(error.isEmpty() ? "Link built. Select it on the map to manage service." : error);
        });
    }
    auto bottom = d.row();
    auto leave = d.button(bottom, room.host() ? "Save & end room" : "Leave room", "exit");
    auto view = d.button(bottom, "View selected");
    auto mine = d.button(bottom, "My city");
    auto back = d.button(bottom, "Return", "primary");
    connect(back, &QPushButton::clicked, &d, &QDialog::accept);
    connect(mine, &QPushButton::clicked, &d, [&] {
        if (room.active())
            showMyCity();
        d.accept();
    });
    connect(view, &QPushButton::clicked, &d, [&] {
        if (!room.active() || !roster->currentItem())
            return;
        auto p = room.players.value(roster->currentItem()->data(Qt::UserRole).toString());
        if (p.town < 0)
            return;
        focus(p.town, true);
        local = true;
        d.accept();
    });
    connect(leave, &QPushButton::clicked, &d, [&] {
        if (room.host() && !room.save()) {
            status->setText("Save failed. Check free disk space.");
            return;
        }
        backToMenu();
        d.accept();
    });
    d.exec();
}
void Game::roomBar(QPainter &p) {
    double x = compact && !local ? 22 : 368;
    double y = local ? 144 : 90;
    R b(x, y, 414, 40);
    box(p, b, ink, 10);
    icon(p, IPeople, {x + 22, y + 20}, 18, mint);
    text(p, b.adjusted(40, 0, -12, 0),
         QString("%1 · %2/8    /    %3    /    %4 min    ·    F3")
             .arg(room.host() ? "Host" : "Player")
             .arg(room.players.size())
             .arg(w.towns[room.me.town].name)
             .arg(num(room.city.commuteMinutes)),
         13, mint, 650);
    hit(b, [this] { roomPanel(); }, "Players, local simulation and host controls");
}
