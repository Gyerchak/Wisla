#include "engineering.hpp"
#include "game.hpp"
#include "sheet.hpp"
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QSpinBox>
#include <QTableWidget>
#include <QTimeEdit>
#include <QTimer>
#include <numbers>

using namespace paint;
using namespace engineering;
namespace {
constexpr int mid = Qt::AlignCenter;
void chart(QLabel &label, const Profile &data) {
    QImage img(636, 96, QImage::Format_RGB32);
    img.fill(ink);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    double span = std::max(40., double(data.high - data.low));
    Line hill;
    for (P v : data.samples)
        hill << P(14 + v.x() / std::max(1., data.metres) * 608, 80. - 55 * (v.y() - data.low) / span);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(mint, 2));
    p.drawPolyline(hill);
    hill << P(622, 88) << P(14, 88);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(160, 226, 197, 36));
    p.drawPolygon(hill);
    text(p, {14, 1, 607, 23},
         QString("Terrain  %1 – %2 m      Climb  %3 m      Max sampled grade  %4%      Water  %5")
             .arg(num(data.low), num(data.high), num(data.ascent),
                  QString::number(data.steepest * 100, 'f', 1), km(data.water)),
         12, white, 650);
    label.setPixmap(QPixmap::fromImage(img));
}
} // namespace
void Game::showRoute() {
    const int id = selectedProject;
    if (id < 0 || id >= int(w.projects.size()) || !route(w.projects[id].kind))
        return;
    const auto revision = room.revision;
    const Project route = w.projects[id];
    Sheet d(this, route.ref + "   /   Operations");
    auto shape = engineering::profile(terrain, route.line);
    auto info = d.label(QString("%1   ·   %2 passenger-km   ·   %3 tonne-km per day   ·   zł %4 m / month")
                            .arg(km(shape.metres), compactNum(route.passengerKm), compactNum(route.tonneKm),
                                 QString::number(route.income, 'f', 2)),
                        "metric");
    info->setToolTip("Revenue uses modelled passenger and freight rates for a 30-day operating period.");
    auto elevation = new QLabel;
    elevation->setScaledContents(true);
    elevation->setMaximumHeight(96);
    elevation->setMinimumSize(250, 60);
    chart(*elevation, shape);
    d.body->addWidget(elevation);
    auto row = d.row();
    auto tier = new QComboBox;
    QStringList options = route.kind == Road   ? QStringList{"Street", "Avenue", "Motorway"}
                          : route.kind == Rail ? QStringList{"Single track", "Double track", "Express"}
                                               : QStringList{"Small ship", "Medium ship", "Large ship"};
    for (int k = route.scale; k <= 3; ++k)
        if (!route.municipal || k != 3)
            tier->addItem(options[k - 1], k);
    row->addWidget(tier);
    auto speed = new QSpinBox;
    speed->setRange(0, route.kind == Rail ? 320 : route.kind == Road ? 140 : 70);
    speed->setSpecialValueText("Default speed");
    speed->setSuffix(" km/h");
    speed->setValue(route.speedLimit);
    row->addWidget(speed);
    auto priority = new QComboBox;
    priority->addItems({"Mixed loads", "Passengers first", "Freight first"});
    priority->setCurrentIndex(route.priority);
    row->addWidget(priority);
    auto calendar = d.row();
    auto runs = new QSpinBox;
    runs->setRange(0, 192);
    runs->setSpecialValueText("Auto frequency");
    runs->setSuffix(" runs / day");
    runs->setValue(route.departures);
    auto first = new QTimeEdit(QTime(0, 0).addSecs(60 * route.firstDeparture));
    first->setDisplayFormat("HH:mm");
    calendar->addWidget(new QLabel("First departure"));
    calendar->addWidget(first);
    calendar->addWidget(new QLabel("Daily departures"));
    calendar->addWidget(runs);
    auto times = d.label("", "note");
    auto stops = FlowGraph::stops(w.towns, route);
    auto stopList = new QListWidget;
    stopList->setMinimumHeight(90);
    d.body->addWidget(stopList, 1);
    std::array<QCheckBox *, 5> links{};
    if (route.kind != Ship) {
        auto utilities = d.row();
        for (int i = 0; i < 5; i++) {
            links[i] = new QCheckBox(QStringList{"Power", "Water", "Sewer", "Heat", "Fibre"}[i]);
            links[i]->setChecked(route.utilities & (1 << i));
            links[i]->setToolTip(QString("Maximum length per connected section: %1 km")
                                     .arg(std::array{1200, 70, 45, 24, 2000}[i]));
            utilities->addWidget(links[i]);
        }
    }
    auto mask = [&] {
        int out = 0;
        for (int k = 0; k < 5; k++)
            if (links[k] && links[k]->isChecked())
                out |= 1 << k;
        return out;
    };
    auto feedback = d.label("");
    auto actions = d.row();
    auto all = d.button(actions, "Serve all");
    auto express = d.button(actions, "Major stops");
    auto view = d.button(actions, "Fit route");
    actions->addStretch();
    auto back = d.button(actions, "Close");
    auto apply = d.button(actions, "Apply", "primary");
    auto quote = [&] {
        Project edited = route;
        edited.departures = runs->value();
        edited.speedLimit = speed->value();
        edited.scale = tier->currentData().toInt();
        QTime start = first->time();
        QStringList next;
        for (int i = 0; i < std::min(5, edited.frequency()); ++i)
            next << start.addSecs(86400 * i / edited.frequency()).toString("HH:mm");
        times->setText(QString("%1 runs per day     ·     %2     ·     %3 km/h\nStop order follows the "
                               "alignment. Uncheck intermediate stops to bypass them.")
                           .arg(edited.frequency())
                           .arg(next.join("    "))
                           .arg(edited.cruise()));
        for (int i = 0; i < stopList->count(); ++i) {
            auto &[at, town] = stops[i];
            auto name = w.towns[town].name;
            int seconds = qRound(3.6 * at / edited.cruise());
            stopList->item(i)->setText(QString("%1    ·    %2    ·    %3    ·    %4 residents")
                                           .arg(start.addSecs(seconds).toString("HH:mm"), km(at), name,
                                                compactNum(w.towns[town].pop)));
        }
        if (room.revision != revision) {
            feedback->setText("Network changed. Close and reopen this route.");
            apply->setEnabled(false);
            return;
        }
        auto cost = w.upgradeCost(id, edited.scale) + utilityInstall(mask() & ~route.utilities, shape.metres);
        feedback->setText(QString("%1   ·   %2 stops in range   ·   Upgrade zł %3 m")
                              .arg(w.budgets[route.payer].name)
                              .arg(stops.size())
                              .arg(QString::number(cost, 'f', 2)));
    };
    for (auto &[at, town] : stops) {
        auto item = new QListWidgetItem("", stopList);
        item->setCheckState(route.skip.contains(town) ? Qt::Unchecked : Qt::Checked);
        if (geo::distance(w.towns[town].pos, route.line.first()) < 25 ||
            geo::distance(w.towns[town].pos, route.line.last()) < 25)
            item->setFlags(item->flags() & ~Qt::ItemIsUserCheckable);
    }
    if (!room.canEdit(id)) {
        apply->setEnabled(false);
        stopList->setEnabled(false);
    }
    connect(all, &QPushButton::clicked, &d, [&] {
        for (int i = 0; i < stopList->count(); i++)
            stopList->item(i)->setCheckState(Qt::Checked);
    });
    connect(express, &QPushButton::clicked, &d, [&] {
        for (int i = 0; i < stopList->count(); i++) {
            auto item = stopList->item(i);
            if (!(item->flags() & Qt::ItemIsUserCheckable))
                continue;
            item->setCheckState(w.towns[stops[i].second].pop >= 75000 ? Qt::Checked : Qt::Unchecked);
        }
    });
    for (auto button : links)
        if (button)
            connect(button, &QCheckBox::toggled, &d, quote);
    connect(tier, &QComboBox::currentIndexChanged, &d, quote);
    connect(speed, &QSpinBox::valueChanged, &d, quote);
    connect(first, &QTimeEdit::timeChanged, &d, quote);
    connect(runs, &QSpinBox::valueChanged, &d, quote);
    connect(view, &QPushButton::clicked, &d, [&] {
        auto r = route.line.boundingRect();
        centre = r.center();
        mpp = std::max({.35, r.height() / (H - 212.), r.width() / (W - 474.)});
        invalidate();
        d.accept();
    });
    connect(back, &QPushButton::clicked, &d, &QDialog::accept);
    connect(apply, &QPushButton::clicked, &d, [&] {
        if (room.revision != revision || id >= int(w.projects.size())) {
            feedback->setText("The route changed. Reopen its inspector.");
            return;
        }
        QJsonArray skips;
        for (int i = 0; i < stopList->count(); i++)
            if (stopList->item(i)->checkState() == Qt::Unchecked)
                skips.append(stops[i].second);
        QJsonObject data{{"runs", runs->value()},
                         {"speed", speed->value()},
                         {"priority", priority->currentIndex()},
                         {"utilities", mask()},
                         {"tier", tier->currentData().toInt()},
                         {"first", first->time().msecsSinceStartOfDay() / 60000},
                         {"skip", skips}};
        QString error;
        if (room.active()) {
            auto command = Session::edit(id, "operations");
            command["settings"] = data;
            error = post(command);
        } else
            error = w.configure(id, data);
        if (!error.isEmpty()) {
            feedback->setText(error);
            return;
        }
        invalidate();
        if (!room.guest())
            inform("Operating plan updated");
        d.accept();
    });
    QTimer monitor;
    connect(&monitor, &QTimer::timeout, &d, [&] {
        if (setup)
            d.reject();
        else if (room.revision != revision) {
            feedback->setText("Route list changed. Reopen the inspector.");
            apply->setEnabled(false);
        }
    });
    monitor.start(500);
    quote();
    d.exec();
}
void Game::routeTools(QPainter &p, P origin) {
    const double x = origin.x(), y = origin.y();
    R b(x, y, 690, 48);
    hit(b);
    box(p, b, deep, 11);
    for (int i = 0; i < 4; i++) {
        R btnRect(x + 10 + 104 * i, y + 8, 99, 32);
        if ((i == 2 && (tool != Road || scale == 3)) || (tool == Ship && i != 0)) {
            text(p, btnRect, QStringList{"Standard", "Parallel", "Grid", "Survey"}[i], 12, muted, 580, mid);
            continue;
        }
        bool active = pattern == i;
        box(p, btnRect, active ? mint : btnRect.contains(pointer) ? Color("#345060") : Color("#223b48"), 7);
        text(p, btnRect, QStringList{"Standard", "Parallel", "Grid", "Survey"}[i], 12, active ? ink : white,
             640, mid);
        hit(
            btnRect,
            [this, i] {
                pattern = i;
                draft.clear();
                curve = chain = false;
                if (i == 2)
                    spacing = 100;
                else if (i == 1)
                    spacing = 32;
            },
            QStringList{"Normal centreline", "Build a second parallel alignment",
                        "Baseline, direction, then block depth", "Choose a path over the terrain"}[i]);
    }
    if (pattern == Parallel || pattern == Grid) {
        btn(
            p, {x + 458, y + 8, 38, 32}, "",
            [this] {
                spacing = std::max(pattern == Grid ? 40. : 16., spacing - (pattern == Grid ? 20. : 8.));
            },
            false, IMinus);
        text(p, {x + 499, y + 7, 134, 34}, km(spacing) + " spacing", 13, mint, 600, mid);
        btn(
            p, {x + 638, y + 8, 38, 32}, "",
            [this] {
                spacing = std::min(pattern == Grid ? 500. : 160., spacing + (pattern == Grid ? 20. : 8.));
            },
            false, IPlus);
    } else
        text(p, {x + 436, y + 8, 243, 32},
             pattern == Survey ? "Avoid steep slopes and water" : "Click a route to edit service", 12, dim,
             600, mid);
}
void Game::drawOrders(QPainter &p) {
    if (setup || mpp < 12 || !showRoutes || !showFleet || low)
        return;
    for (auto &route : w.projects) {
        if (!::route(route.kind) || route.kind == Road || (route.people + route.freight) < 1)
            continue;
        const double span = geo::length(route.line);
        if (span / mpp < 24)
            continue;
        int n = clamp(route.frequency() / 18, 1, 9);
        if (route.kind == Ship)
            n = 2;
        for (int k = 0; k < n; k++) {
            double cycle =
                std::fmod((serviceClock - route.firstDeparture * 60.) * route.cruise() / 3.6 / span +
                              k / double(n) + 1000.,
                          2.);
            if (cycle < 0)
                cycle += 2;
            bool reverse = cycle > 1;
            double target = (reverse ? 2 - cycle : cycle) * span;
            for (int j = 1; j < route.line.size(); ++j) {
                P a = route.line[j - 1], b = route.line[j];
                double length = geo::distance(a, b);
                if (target > length) {
                    target -= length;
                    continue;
                }
                if (length < .1)
                    continue;
                auto at = screen(a + (b - a) * target / length);
                if (!R(0, 65, W, H - 148).contains(at))
                    break;
                auto dir = screen(b) - screen(a);
                p.save();
                p.translate(at);
                p.rotate(std::atan2(dir.y(), dir.x()) * 180 / std::numbers::pi + (reverse ? 180 : 0));
                if (route.kind == Rail) {
                    box(p, {-9, -3, 19, 6}, ink, 2);
                    box(p, {4, -2, 5, 4}, gold, 1);
                    for (int i = 0; i < 2; ++i)
                        box(p, {-8. + 6 * i, -2, 5, 4}, i ? white : rail, 1);
                } else {
                    p.setPen(QPen(ink, 1));
                    p.setBrush(white);
                    p.drawPolygon(Line{{-9, -3}, {6, -3}, {11, 0}, {6, 3}, {-9, 3}});
                }
                p.restore();
                break;
            }
        }
    }
}
void Game::showServices() {
    Sheet d(this, "Utilities & weather");
    const int town = selected;
    const auto &t = w.towns[town];
    d.label(t.name + "    /    " + w.countryName(t.nation) + "    ·    " + QString::number(t.grade, 'f', 0) +
                " m ASL",
            "metric");
    auto table = new QTableWidget(5, 6);
    table->setHorizontalHeaderLabels({"Service", "Produced", "Demand", "Received", "Sent", "Coverage"});
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table->verticalHeader()->hide();
    table->setSelectionMode(QAbstractItemView::NoSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setFixedHeight(195);
    d.body->addWidget(table);
    const auto &m = t.utility;
    auto value = [](double n) { return std::abs(n) < 100 ? QString::number(n, 'f', 2) : compactNum(n); };
    for (int k = 0; k < 5; k++) {
        auto name = QStringList{"Grid MW", "Water m³/d", "Sewer m³/d", "Heat MW", "Data users"}[k];
        QStringList row{name,
                        value(m.produced[k]),
                        value(m.demand[k]),
                        value(m.received[k]),
                        value(m.sent[k]),
                        num(t.services[k] * 100) + "%"};
        for (int j = 0; j < row.size(); j++) {
            auto item = new QTableWidgetItem(row[j]);
            item->setTextAlignment(Qt::AlignCenter);
            table->setItem(k, j, item);
        }
    }
    d.label(QString("Estimated weather    /    %1 °C    ·    Wind %2 m/s    ·    Rain %3 mm/month\nReservoir "
                    "%4%    ·    Water quality %5%    ·    Drainage to %6")
                .arg(value(m.temperature), value(m.wind), num(m.rain), num(t.stock * 100),
                     num(t.quality * 100),
                     t.downstream < 0 ? QString("local basin") : w.towns[t.downstream].name),
            "metric");
    d.label(QString("Local generation %1 MW    /    Gas %2    ·    Wind %3    ·    Solar %4    ·    Hydro %5 "
                    "MW installed")
                .arg(value(m.generation), value(m.plants[0]), value(m.plants[1]), value(m.plants[2]),
                     value(m.plants[3])));
    int connected = 0;
    for (auto &c : w.distribution)
        if (c.a == town || c.b == town)
            ++connected;
    d.label(QString("%1 connections. Inspect a road or railway and open its settings to add a grid line, "
                    "pipes or fibre. Adjacent districts exchange surpluses within the corridor’s reach.")
                .arg(connected));
    d.label("Estimates use land cover, latitude, time of year, terrain, employment and utility investments. "
            "The five service capacities are separate.");
    d.body->addStretch();
    auto bottom = d.row();
    auto power = d.button(bottom, "Build a plant");
    auto water = d.button(bottom, "Water intake");
    auto treatment = d.button(bottom, "Treatment");
    auto close = d.button(bottom, "Close", "primary");
    connect(power, &QPushButton::clicked, &d, [&] {
        chooseTool(Power);
        d.accept();
    });
    connect(water, &QPushButton::clicked, &d, [&] {
        chooseTool(Pump);
        d.accept();
    });
    connect(treatment, &QPushButton::clicked, &d, [&] {
        chooseTool(Sewage);
        d.accept();
    });
    connect(close, &QPushButton::clicked, &d, &QDialog::accept);
    d.exec();
}
