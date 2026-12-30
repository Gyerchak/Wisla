#include "bootstrap.hpp"
#include "game.hpp"
#include "sheet.hpp"
#include <QApplication>
#include <QComboBox>
#include <QFileDialog>
#include <QHeaderView>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QTableWidget>
#include <numeric>
using namespace paint;
namespace {
constexpr int mid = Qt::AlignCenter;
QString pretty(double n) {
    if (std::abs(n) > 999999999.)
        return QString::number(n / 1.e9, 'f', 3) + " bn";
    return compactNum(n);
}
QString normalName(QString s) {
    return geo::searchable(s).trimmed();
}
void stableLabel(QPainter &p, R rect, QString value, Color color, int size) {
    auto f = paint::font(size, 700);
    QPainterPath path;
    path.addText(
        {rect.center().x() - QFontMetricsF(f).horizontalAdvance(value) / 2, rect.center().y() + size * .35},
        f, value);
    p.setBrush(color);
    p.setPen(QPen(Color(10, 36, 40, 198), 3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPath(path);
    p.fillPath(path, color);
}
} // namespace
double Game::eastScale() const {
    if (!w.continental || mpp > 5500)
        return 1.;
    if (lastMpp != mpp || centre != scaleAt) {
        scaleAt = centre;
        lastMpp = mpp;
        const double blend = clamp((5500. - mpp) / 4900., 0., 1.);
        lastScale = 1 + (geo::scaleX(centre) - 1) * blend;
    }
    return lastScale;
}
void Game::switchMap(bool extended) {
    if (!setup || room.mode != Session::Offline)
        return;
    w.reset(w.settled, false, false, extended);
    savePath = extended ? "saves/continents.json" : "saves/poland.json";
    room.saveFile = extended ? "saves/continents-room.json" : "saves/multiplayer.json";
    selected = 0;
    selectedProject = -1;
    site = -1;
    customSite = false;
    search = false;
    setWindowTitle(extended ? "Wisła  /  Continental network" : "Wisła  /  Poland");
    labels.clear();
    siteLabels.clear();
    country();
}
void Game::pickSector(P where) {
    centre = where;
    mpp = sectorKm * 1000. / std::max(240., std::min(H - 225., W - (compact ? 175. : 512.)));
    showSectorFrame = setup;
    invalidate();
}
void Game::showSector() {
    pickSector(customSite ? custom : site >= 0 ? w.atlas->places[site].pos : w.towns[selected].pos);
}
void Game::fitNation(QString code) {
    if (!w.continental || !w.atlas->countryIndex.contains(code))
        return;
    const auto &nation = w.atlas->nations.at(w.atlas->countryIndex.value(code));
    if (w.towns[selected].nation != code)
        focus(w.capitals.value(code), false);
    auto box = nation.bounds;
    centre = box.center();
    mpp = std::max(3., box.height() / (H - 225.));
    for (int i = 0; i < 4; i++)
        mpp = std::max(
            {3., box.height() / (H - 225.), box.width() * eastScale() / (W - (compact ? 125. : 459.))});
    showSectorFrame = false;
    local = agents = false;
    invalidate();
}
void Game::chooseSite(int id) {
    if (!w.continental || id < 0 || id >= int(w.atlas->places.size()))
        return;
    const auto &place = w.atlas->places[id];
    int district = place.hub >= 0 ? World::basePoland + place.hub : w.districtByCode.value(place.code, -1);
    if (district < 0)
        district = w.nearCity(place.pos);
    if (district < 0)
        return;
    focus(district, false);
    site = id;
    centre = place.pos;
    mpp = setup ? 4. : 1.15;
    showSectorFrame = false;
    if (!setup && !room.active()) {
        local = true;
        w.home = district;
        fiscalTier = Local;
    }
    inform(place.name + "   ·   " + w.towns[district].name + " district");
    invalidate();
}
void Game::drawBorders(QPainter &p, const QTransform &trans) {
    if (mpp < 6)
        return;
    const auto visible = bounds();
    const auto active = w.towns[selected].nation;
    QPainterPath dimmer;
    dimmer.addRect({0, 0, W, H});
    p.save();
    p.setClipRect(R(0, 0, W, H));
    for (const auto &region : w.atlas->nations) {
        if (!visible.intersects(region.bounds))
            continue;
        const auto &path = region.code == "PL" ? (mpp > 190 ? terrain.outline : terrain.border)
                                               : (mpp > 1800 ? region.overview : region.border);
        auto mapped = trans.map(path);
        dimmer.addPath(mapped);
    }
    p.fillPath(dimmer, Color(10, 31, 43, 117));
    for (const auto &n : w.atlas->nations) {
        if (!visible.intersects(n.bounds))
            continue;
        bool on = n.code == active;
        if (!on && mpp < 180)
            continue;
        const auto &path = n.code == "PL" ? (mpp > 190 ? terrain.outline : terrain.border)
                                          : (mpp > 1800 ? n.overview : n.border);
        auto mapped = trans.map(path);
        p.setBrush(on && mpp > 350 ? QBrush(Color(255, 218, 101, 28)) : QBrush(Qt::NoBrush));
        p.setPen(QPen(on ? Color(12, 44, 54, 170) : Color(21, 46, 54, 156), on ? 3.5 : 1.75));
        p.drawPath(mapped);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(on ? gold : Color(239, 236, 205, 202), on ? 1.8 : .72));
        p.drawPath(mapped);
    }
    if (showRegions && visible.intersects(terrain.border.boundingRect())) {
        p.setPen(QPen(Color(255, 255, 255, 141), 1, Qt::DashLine));
        p.drawPath(trans.map(terrain.regions));
    }
    p.restore();
}
void Game::atlasLabels(QPainter &p, vector<R> &used) {
    const R area(6, 70, W - 12, H - (setup ? 101 : 182));
    auto free = [&](R rect) {
        if (!area.contains(rect))
            return false;
        for (auto &u : used)
            if (u.intersects(rect))
                return false;
        return true;
    };
    auto pin = [&](P pos, QString name, int i, bool important, bool small) {
        P at = screen(pos);
        if (!area.contains(at))
            return;
        int px = important ? 15 : small ? 11 : 13;
        double width = QFontMetricsF(paint::font(px, 700)).horizontalAdvance(name) + 12;
        R rect(at.x() + 6, at.y() - 11, width, 22);
        if (important)
            rect = R(at.x() - width / 2 - 5, at.y() - 41, width + 10, 27);
        if (!important && !free(rect.adjusted(-9, -1, 2, 1)))
            return;
        used.push_back(rect.adjusted(-12, -5, 9, 4));
        auto full = rect.united(R(at.x() - 6, at.y() - 6, 12, 12));
        if (small)
            siteLabels.emplace_back(full, i);
        else
            labels.emplace_back(full, i);
        p.setPen(QPen(ink, important ? 2. : 1.4));
        p.setBrush(important ? gold : small ? paper : mint);
        double radius = important ? 6 : small ? 2.5 : 4;
        p.drawEllipse(at, radius, radius);
        if (important) {
            box(p, rect, ink, 7);
            text(p, rect, name, px, white, 700, mid);
        } else
            stableLabel(p, rect, name, small ? paper : white, px);
    };
    auto &t = w.towns[selected];
    if (!customSite && !room.active()) {
        if (site >= 0) {
            auto &point = w.atlas->places[site];
            pin(point.pos, point.name, site, true, true);
        } else
            pin(t.pos, t.name, selected, true, false);
    }
    if (mpp > 2100) {
        vector<int> order(w.atlas->nations.size());
        std::iota(order.begin(), order.end(), 0);
        std::sort(order.begin(), order.end(), [&](int a, int b) {
            const auto &names = w.atlas->nations;
            return names[a].bounds.width() * names[a].bounds.height() >
                   names[b].bounds.width() * names[b].bounds.height();
        });
        for (int i : order) {
            auto &nation = w.atlas->nations[i];
            auto box = nation.bounds;
            if (!box.intersects(bounds()))
                continue;
            P at = screen(box.center());
            if (!nation.border.contains(box.center()) || nation.code == "GB" || nation.code == "NO")
                at = screen(w.towns[w.capitals.value(nation.code)].pos);
            auto caption = nation.name.toUpper();
            const auto f = paint::font(12, 700);
            double width = QFontMetricsF(f).horizontalAdvance(caption) + 10;
            if (box.width() / mpp < width * .68 && box.height() / mpp < 40)
                continue;
            R rect(at.x() - width / 2, at.y() - 12, width, 24);
            if (!free(rect))
                continue;
            stableLabel(p, rect, caption, nation.code == t.nation ? gold : paper, 12);
            used.push_back(rect.adjusted(-6, -5, 6, 5));
            labels.emplace_back(rect, w.capitals.value(nation.code));
        }
    }
    if (mpp < 11000) {
        double threshold = mpp > 3000   ? 1250000
                           : mpp > 1000 ? 210000
                           : mpp > 500  ? 90000
                           : mpp > 200  ? 30000
                           : mpp > 40   ? 4000
                                        : 0;
        vector<int> candidates;
        auto visible = bounds();
        for (int i = 0; i < int(w.towns.size()); ++i) {
            auto &city = w.towns[i];
            if ((i == selected && site < 0) || !visible.contains(city.pos) ||
                room.players.contains(w.budgets[city.gov[Local]].code))
                continue;
            if (city.rural && mpp > 43)
                continue;
            if (std::max(city.coreResidents, city.pop) < threshold && w.capitals.value(city.nation) != i &&
                w.settled)
                continue;
            candidates.push_back(i);
        }
        std::stable_sort(candidates.begin(), candidates.end(),
                         [&](int a, int b) { return w.towns[a].coreResidents > w.towns[b].coreResidents; });
        for (int i : candidates) {
            const auto &city = w.towns[i];
            pin(city.pos, city.name, i, false, false);
            if (used.size() > 240)
                break;
        }
    }
    if (mpp < 130)
        for (int id : w.atlas->nearby(bounds())) {
            const auto &place = w.atlas->places[id];
            if (id != site)
                pin(place.pos, place.name, id, false, true);
            if (used.size() > 250)
                break;
        }
    if (setup && showSectorFrame) {
        auto at = screen(customSite ? custom : site >= 0 ? w.atlas->places[site].pos : t.pos);
        const double size = sectorKm * 1000. / mpp;
        if (size < 2 * W) {
            p.setPen(QPen(gold, 1.8, Qt::DashLine));
            p.setBrush(Qt::NoBrush);
            R rect(at.x() - size / 2, at.y() - size / 2, size, size);
            p.drawRect(rect);
            R tag(rect.left(), rect.bottom() - 27, 138, 27);
            box(p, tag, ink, 4);
            text(p, tag, QString("%1 × %1 km").arg(sectorKm), 12, gold, 630, mid);
        }
    }
}
void Game::showAtlas() {
    if (!w.continental)
        return;
    const auto &atlas = *w.atlas;
    Sheet d(this, "Choose a place");
    d.label("Select a country and a starting square. Zoom in to choose the exact site. The rest of the map "
            "stays open for construction and trade.");
    auto row = d.row();
    auto countries = new QComboBox;
    countries->addItem("All countries", QString());
    QStringList names = atlas.names.values();
    names.sort();
    for (auto &name : names)
        countries->addItem(name, atlas.names.key(name));
    row->addWidget(countries);
    auto find = new QLineEdit;
    find->setPlaceholderText("City, town or village");
    row->addWidget(find, 1);
    auto stats = d.label("", "metric");
    auto list = new QListWidget;
    list->setMinimumHeight(190);
    d.body->addWidget(list, 1);
    auto footer = d.label("", "note");
    auto controls = d.row();
    auto square = new QComboBox;
    for (int size : {50, 100, 250, 500, 750, 1000})
        square->addItem(QString("%1 × %1 km").arg(size), size);
    square->setCurrentIndex(square->findData(sectorKm));
    controls->addWidget(square);
    controls->addStretch();
    auto nation = d.button(controls, "Country");
    auto sector = d.button(controls, "Start square");
    auto street = d.button(controls, "Local view", "primary");
    auto update = [&] {
        const auto code = countries->currentData().toString();
        const auto phrase = normalName(find->text());
        list->clear();
        struct Choice {
            QString name, cc, key;
            int home, place, score;
            double people;
        };
        vector<Choice> options;
        auto score = [&](QString key) {
            if (phrase.isEmpty())
                return 0;
            if (key == phrase)
                return 4;
            if (key.startsWith(phrase))
                return 3;
            return key.contains(phrase) ? 1 : -1;
        };
        for (int i = 0; i < int(w.towns.size()); ++i) {
            auto &t = w.towns[i];
            if (!code.isEmpty() && code != t.nation)
                continue;
            int n = score(normalName(t.name));
            if (n < 3 && !phrase.isEmpty()) {
                if (atlas.aliases.value(t.code).contains("|" + phrase + "|"))
                    n = 3;
                if ((t.name == "Warszawa" && phrase == "warsaw") ||
                    (t.name == "Kraków" && phrase == "cracow"))
                    n = 3;
            }
            if (n < 0)
                continue;
            options.push_back({t.name, t.nation, t.province, i, -1, n, t.coreResidents});
        }
        for (int i = 0; i < int(atlas.places.size()); ++i) {
            auto &pt = atlas.places[i];
            if (!code.isEmpty() && pt.country != code)
                continue;
            int n = score(pt.sortKey);
            if (n < 0)
                continue;
            options.push_back({pt.name, pt.country, pt.country == "PL" ? "PRNG locality" : "GeoNames", 0, i,
                               n, double(pt.people)});
        }
        int limit = std::min(350, int(options.size()));
        std::partial_sort(options.begin(), options.begin() + limit, options.end(), [](auto &a, auto &b) {
            if (a.score != b.score)
                return a.score > b.score;
            if (a.people != b.people)
                return a.people > b.people;
            if ((a.place == -1) != (b.place == -1))
                return a.place == -1;
            return a.name < b.name;
        });
        for (int i = 0; i < limit; ++i) {
            auto &e = options[i];
            if (e.place >= 0) {
                const auto &pt = atlas.places[e.place];
                if (pt.country == "PL") {
                    const int district = w.districtByCode.value(pt.code, -1);
                    if (district >= 0) {
                        const auto &t = w.towns[district];
                        e.key = t.name + " · " + t.province + " · " + pt.code;
                    }
                } else if (pt.hub >= 0) {
                    const auto &hub = atlas.hubs[pt.hub];
                    e.key = hub.name + " · " + hub.regionName;
                }
            }
            auto caption = e.name + "   ·   " + atlas.names.value(e.cc) + "   /   " + e.key;
            if (e.people > 0 && w.settled)
                caption += "    ·    " + pretty(e.people);
            if (e.cc != "PL") {
                const auto place = e.place >= 0 ? atlas.places[e.place].pos : w.towns[e.home].pos;
                const auto ref = e.place >= 0 ? atlas.places[e.place].code : w.towns[e.home].code;
                if (offline.ready(territory::sourceFor(e.cc, geo::degrees(place), ref)))
                    caption += "    ·    Offline";
            }
            auto item = new QListWidgetItem(caption, list);
            item->setToolTip(caption);
            item->setData(Qt::UserRole, e.home);
            item->setData(Qt::UserRole + 1, e.place);
            item->setData(Qt::UserRole + 2, e.cc);
        }
        if (limit)
            list->setCurrentRow(0);
        stats->setText(
            QString(options.size() == 1 ? "%1    ·    %2 location    ·    %3 residents"
                                        : "%1    ·    %2 locations    ·    %3 residents")
                .arg(code.isEmpty() ? QString("Continental map") : atlas.names.value(code),
                     num(options.size()),
                     pretty(code.isEmpty() ? w.pop : w.budgets[w.budgetIndex.value(code)].residents)));
        footer->setText(QString("Results shown   %1    ·    City counts come from source records. Nearby "
                                "places share a district economy.")
                            .arg(limit));
        sector->setEnabled(limit > 0);
        street->setEnabled(limit > 0);
        nation->setEnabled(!code.isEmpty() || limit > 0);
    };
    connect(countries, &QComboBox::currentIndexChanged, &d, update);
    connect(find, &QLineEdit::textChanged, &d, update);
    auto select = [&](int mode) {
        auto item = list->currentItem();
        auto cc = countries->currentData().toString();
        if (cc.isEmpty() && item)
            cc = item->data(Qt::UserRole + 2).toString();
        sectorKm = square->currentData().toInt();
        if (mode == 0 && !cc.isEmpty())
            fitNation(cc);
        else if (item) {
            auto id = item->data(Qt::UserRole + 1).toInt();
            if (id < 0)
                focus(item->data(Qt::UserRole).toInt(), false);
            else
                chooseSite(id);
            if (mode == 1) {
                showSector();
                local = agents = false;
            }
            if (mode == 2) {
                if (id < 0)
                    focus(selected, true);
                else
                    centre = atlas.places[id].pos;
                mpp = 1.15;
                showSectorFrame = false;
                if (!setup) {
                    local = true;
                    fiscalTier = Local;
                    if (!room.active())
                        w.home = selected;
                }
                invalidate();
            }
        }
        d.accept();
    };
    connect(street, &QPushButton::clicked, &d, [&] { select(2); });
    connect(sector, &QPushButton::clicked, &d, [&] { select(1); });
    connect(nation, &QPushButton::clicked, &d, [&] { select(0); });
    connect(list, &QListWidget::itemDoubleClicked, &d, [&] { select(1); });
    connect(find, &QLineEdit::returnPressed, &d, [&] {
        if (list->currentItem())
            select(1);
    });
    update();
    find->setFocus();
    d.exec();
}
void Game::importNeighbourhood() {
    P ll = geo::degrees(centre);
    if (!w.playable(centre)) {
        inform("Centre the map over a playable location");
        return;
    }
    if (neighbourhood.busy()) {
        inform("A download is pending");
        return;
    }
    inform("Checking the selected OpenStreetMap cell…");
    neighbourhood.request(ll);
}
void Game::geographicTools(QPainter &p) {
    if (setup) {

        btn(
            p, {W - 224, 15, 142, 38}, "Map packs",
            [this] {
                if (w.continental)
                    offlineAtlas();
                else
                    fetchProvince();
            },
            false, ILayers);
        btn(p, {372, 15, 113, 38}, "Poland", [this] { switchMap(false); }, !w.continental, IMap);
        btn(
            p, {492, 15, 132, 38}, "World atlas", [this] { switchMap(true); }, w.continental, ILayers,
            "Europe, North Africa and northern Eurasia");
        if (w.continental) {
            R b(369, 88, 296, 43);
            box(p, b, ink, 9);
            hit(b);
            text(p, b.adjusted(14, 0, -88, 0), "Starting square   ·   " + num(sectorKm) + " km", 13, white,
                 600);
            for (int i = 0; i < 2; ++i)
                btn(
                    p, {b.right() - 80 + i * 39, b.y() + 5, 34, 33}, "",
                    [this, i] {
                        constexpr int sizes[] = {50, 100, 250, 500, 750, 1000};
                        int k =
                            int(std::find(std::begin(sizes), std::end(sizes), sectorKm) - std::begin(sizes));
                        sectorKm = sizes[clamp(k + (i ? 1 : -1), 0, 5)];
                        showSector();
                    },
                    false, i ? IPlus : IMinus);
        }
    }
    if (w.continental && setup && mpp > 3600) {
        QStringList groups = {"Europe",       "Mediterranean", "North Africa", "Caucasus",
                              "Central Asia", "Russia",        "Mongolia"};
        const std::array<P, 7> middle = {P(13, 52), P(16, 37),  P(8, 24),  P(44, 42),
                                         P(66, 44), P(104, 62), P(104, 47)};
        const std::array<double, 7> width = {5050, 5800, 5600, 1600, 4300, 11900, 2200};
        double x = 364;
        for (int i = 0; i < groups.size(); ++i) {
            const auto group = groups[i];
            double v = QFontMetricsF(paint::font(12, 650)).horizontalAdvance(group) + 27;
            R r(x, H - 76, v, 35);
            if (r.right() > W - 180)
                break;
            box(p, r, r.contains(pointer) ? mint : ink, 9);
            text(p, r, group, 12, r.contains(pointer) ? ink : white, 650, mid);
            hit(r, [this, ll = middle[i], span = width[i]] {
                centre = geo::project(ll);
                mpp = span * 1000. / std::min(W - 456., (H - 198.) * 1.65);
                showSectorFrame = false;
                invalidate();
            });
            x += v + 5;
        }
    }
    if (!setup && !compact && tool == Inspect) {
        btn(p, {22, 633, 160, 36}, "Supply · F6", [this] { showTrade(); }, false, Mill);
        btn(
            p, {188, 633, 160, 36}, w.continental ? "Atlas · F4" : "Map packs",
            [this] {
                if (w.continental)
                    showAtlas();
                else
                    fetchProvince();
            },
            false, IMap);
    }
    double top = setup ? 350 : 405;
    if (mpp < 12 || (!setup && tool == Inspect))
        btn(p, {W - 67, top + 105, 43, 43}, "3D", [this] { showCity3D(); }, true, -1, "3D flyover  ·  F7");

    if (w.continental && w.settled && mpp < 4 && !terrain.inside(centre)) {
        const bool installed = offline.available(w.countryCode(centre), geo::degrees(centre));
        btn(
            p, {W - 233, top + 3, 209, 39}, installed ? "Offline map · F9" : "Get area map · F9",
            [this] { offlineAtlas(); }, installed, ILayers, "Offline buildings, streets and railways");
        if (installed)
            return;
        R area(W - 233, top + 53, 209, 39);
        btn(
            p, {W - 233, top + 104, 155, 42}, liveCity.enabled() ? "Stream on" : "Stream streets",
            [this] { toggleStreaming(); }, liveCity.enabled(), ISun, "View online OSM detail as you pan");
        btn(
            p, area, neighbourhood.busy() ? "Loading…" : "Save centre cell",
            [this] { importNeighbourhood(); }, false, IPlus,
            "Fetch this cell from OpenStreetMap via Overpass");
    }
}
void Game::showTrade() {
    if (setup)
        return;
    Sheet d(this, "Production & trade");
    const auto home = w.towns[selected];
    auto row = d.row();
    auto country = new QComboBox;
    for (auto it = w.capitals.cbegin(); it != w.capitals.cend(); ++it)
        country->addItem(w.countryName(it.key()), it.key());
    country->model()->sort(0);
    country->setCurrentIndex(country->findData(home.nation));
    row->addWidget(country, 1);
    auto policy = new QComboBox;
    policy->addItems({"Balanced", "Food first", "Construction first", "Export surplus"});
    row->addWidget(policy, 1);
    auto apply = d.button(row, "Set order", "primary");
    apply->setEnabled(!room.guest());
    auto top = d.label("", "metric");
    auto table = new QTableWidget(3, 5);
    table->setHorizontalHeaderLabels({"Commodity", "Produced", "Demand", "Satisfied", "In depot"});
    table->setSelectionMode(QAbstractItemView::NoSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->verticalHeader()->hide();
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table->setFixedHeight(135);
    d.body->addWidget(table);
    auto flows = d.label("", "metric");
    auto trade = d.label("");
    auto district = d.label("");
    auto explanation = d.label("");
    d.label("Flows are modelled in tonnes per month. Orders dispatch goods using capacity on operating "
            "routes. The planning share reserves industrial output for building, while market sales earn a "
            "taxable surplus.");
    auto controls = d.row();
    auto state = d.button(controls, "Government budget");
    auto show = d.button(controls, "View country");
    controls->addStretch();
    auto done = d.button(controls, "Close", "primary");
    auto update = [&] {
        auto code = country->currentData().toString();
        auto c = w.supply.countries.value(code);
        auto id = w.continental ? w.budgetIndex.value(code) : 0;
        auto &b = w.budgets[id];
        top->setText(QString("Month %1   /   %2 people   ·   Local prices %3%   ·   Treasury zł %4 m")
                         .arg(w.month)
                         .arg(pretty(b.residents), num(100 * c.price), num(b.cash)));
        if (w.continental)
            top->setText(top->text() + "\nInternational works fund   ·   zł " + num(w.budgets[0].cash) +
                         " m");
        auto display = [&](int i, QString name, double made, double need, double fill, double stored) {
            QStringList row = {name, pretty(made), need < 0 ? QString("Industrial") : pretty(need),
                               fill < 0 ? "—" : num(fill * 100) + "%", pretty(stored)};
            for (int j = 0; j < 5; ++j) {
                auto item = new QTableWidgetItem(row[j]);
                item->setTextAlignment(j ? Qt::AlignCenter : Qt::AlignLeft | Qt::AlignVCenter);
                table->setItem(i, j, item);
            }
        };
        display(0, "Food", c.foodMade, c.foodNeed, c.foodFilled, c.food);
        display(1, "Timber", c.timberMade, -1, -1, c.timber);
        display(2, "Goods", c.goodsMade, c.goodsNeed, c.goodsFilled, c.goods);
        flows->setText(QString("Rail %1 t   /   Road %2 t   /   Water %3 t\nImports %4 t    ·    Exports %5 "
                               "t    ·    Construction %6 kt")
                           .arg(pretty(c.rail), pretty(c.road), pretty(c.ship), pretty(c.imports),
                                pretty(c.exports), QString::number(c.materialsKt, 'f', 2)));
        double moves = 0;
        for (auto &t : w.towns)
            if (t.nation == code)
                moves += t.crossMoves;
        trade->setText(QString("Market surplus zł %1 m   ·   Public receipts next month zł %2 m   ·   Net "
                               "moves across borders %3")
                           .arg(QString::number(c.margin, 'f', 2),
                                QString::number(w.supply.dividend(w, id), 'f', 2), signedNum(moves)));
        if (auto depot = w.supply.depot(selected); depot && home.nation == code) {
            district->setText(QString("%1 depot    ·    Food %2 t    ·    Timber %3 t    ·    Goods %4 t    "
                                      "·    Shortage cost %5 pts")
                                  .arg(home.name, pretty(depot->food), pretty(depot->timber),
                                       pretty(depot->goods), QString::number(100 * depot->shortage, 'f', 1)));
        } else
            district->setText(w.month ? "Select a district on the map for local stock."
                                      : "Advance time to see the first monthly report.");
    };
    auto choose = [&] {
        policy->setCurrentIndex(w.supply.countries.value(country->currentData().toString()).order);
        update();
    };
    connect(country, &QComboBox::currentIndexChanged, &d, choose);
    connect(policy, &QComboBox::currentIndexChanged, &d, [&](int order) {
        explanation->setText(QStringList{"Meet local needs, then dispatch spare cargo.",
                                         "Protect food shipments when households run short.",
                                         "Prioritise industrial inputs and public construction.",
                                         "Sell extra stock to connected districts."}
                                 .value(order));
    });
    connect(apply, &QPushButton::clicked, &d, [&] {
        auto code = country->currentData().toString();
        int value = policy->currentIndex();
        if (room.active()) {
            auto err = post({{"action", "supply"}, {"code", code}, {"value", value}});
            if (!err.isEmpty()) {
                explanation->setText(err);
                return;
            }
        } else
            w.supply.setOrder(code, value);
        explanation->setText("Freight order set for the next month.");
        update();
    });
    connect(state, &QPushButton::clicked, &d, [&] {
        focus(w.capitals.value(country->currentData().toString()), false);
        d.accept();
        showBudget(State);
    });
    connect(show, &QPushButton::clicked, &d, [&] {
        d.accept();
        if (w.continental)
            fitNation(country->currentData().toString());
        else
            this->country();
    });
    connect(done, &QPushButton::clicked, &d, &QDialog::accept);
    QTimer timer;
    connect(&timer, &QTimer::timeout, &d, [&] {
        if (setup)
            d.reject();
        else
            update();
    });
    timer.start(900);
    choose();
    d.exec();
}
void Game::fetchProvince(bool fromAtlas) {
    if (room.active()) {
        inform("Use Map packs on the start screen between sessions.");
        return;
    }
    Sheet d(this, "Poland · Map packs");
    const auto specs = bootstrap::provinces();
    auto status = d.label("", "metric");
    if (!fromAtlas) {
        auto jump = d.row();
        auto maps = d.button(jump, "World atlas maps   ·   F9");
        connect(maps, &QPushButton::clicked, &d, [&] {
            d.accept();
            offlineAtlas();
        });
    }
    d.label(
        "The core map includes ten city counties and Przeworsk county. Additional packs contain individual "
        "building footprints, reported floors and street axes. Only visible cells are loaded while playing.");
    auto list = new QListWidget;
    list->setMinimumHeight(190);
    d.body->addWidget(list, 1);
    auto note = d.label("");
    auto actions = d.row();
    auto open = d.button(actions, "Open files…");
    auto all = d.button(actions, "Download all");
    auto one = d.button(actions, "Download selected", "primary");
    auto close = d.button(actions, "Done");
    qint64 download = 0, expanded = 0;
    auto display = [&] {
        list->clear();
        download = expanded = 0;
        int select = 0;
        for (auto v : specs) {
            auto s = v.toObject();
            bool present = bootstrap::installed(s);
            auto caption = s["name"].toString();
            if (s["code"].toString() == w.towns[selected].code.left(2))
                select = list->count();
            auto bytes = s["bytes"].toInteger();
            auto item = new QListWidgetItem(caption + "    ·    " + QString::number(bytes / 1e6, 'f', 1) +
                                                " MB    ·    " + (present ? "Ready" : "Available"),
                                            list);
            item->setData(Qt::UserRole, present);
            item->setToolTip(s["filename"].toString());
            if (!present) {
                download += bytes;
                for (auto file : s["files"].toArray())
                    expanded += file.toObject()["size"].toInteger();
            }
        }
        if (list->count())
            list->setCurrentRow(select);
        if (!download && packPath.size() == 370)
            status->setText(
                "380 / 380 counties installed    ·    All Polish street and building packs are ready");
        else
            status->setText(QString("%1 / 380 counties installed    ·    %2 GB to download    ·    %3 GB of "
                                    "additional disk space")
                                .arg(10 + packPath.size())
                                .arg(download / 1e9, 0, 'f', 2)
                                .arg(expanded / 1e9, 0, 'f', 2));
        all->setEnabled(download > 0);
        open->setEnabled(download > 0);
        one->setEnabled(list->currentItem() && !list->currentItem()->data(Qt::UserRole).toBool());
    };
    auto install = [&](QJsonObject spec, QString source = {}) {
        try {
            if (!bootstrap::obtain(spec, source))
                return false;
            note->setText(spec["name"].toString() + " ready.");
            return true;
        } catch (const std::exception &e) {
            note->setText(QString::fromUtf8(e.what()));
            return false;
        }
    };
    auto finish = [&] {
        readExtras();
        display();
        invalidate();
    };
    connect(list, &QListWidget::currentRowChanged, &d,
            [&](int i) { one->setEnabled(i >= 0 && !list->item(i)->data(Qt::UserRole).toBool()); });
    connect(close, &QPushButton::clicked, &d, &QDialog::accept);
    connect(all, &QPushButton::clicked, &d, [&] {
        if (QMessageBox::question(&d, "Install Polish detail",
                                  QString("Download %1 GB from GitHub and install %2 GB of data?")
                                      .arg(download / 1e9, 0, 'f', 2)
                                      .arg(expanded / 1e9, 0, 'f', 2)) != QMessageBox::Yes)
            return;
        for (auto v : specs)
            if (!install(v.toObject()))
                break;
        finish();
    });
    connect(one, &QPushButton::clicked, &d, [&] {
        int i = list->currentRow();
        if (i < 0)
            return;
        install(specs[i].toObject());
        finish();
    });
    connect(open, &QPushButton::clicked, &d, [&] {
        for (auto &path :
             QFileDialog::getOpenFileNames(&d, "Open Polish map packs", {}, "Map packs (*.wmap)")) {
            bool found = false;
            for (auto v : specs)
                if (v.toObject()["bytes"].toInteger() == QFileInfo(path).size()) {
                    found = true;
                    install(v.toObject(), path);
                    break;
                }
            if (!found) {
                note->setText("Unknown pack: " + QFileInfo(path).fileName());
                break;
            }
        }
        finish();
    });
    display();
    d.exec();
}
void Game::toggleStreaming() {
    if (liveCity.enabled()) {
        liveCity.setEnabled(false);
        inform("Live streets off");
        return;
    }
    QMessageBox consent(
        QMessageBox::Information, "Live international streets",
        "Show roads and buildings as you pan at street level outside Poland?\n\nThe configured OpenStreetMap "
        "tile provider receives the currently visible tile locations. Visible tiles are cached for at least "
        "seven days. The provider can be busy or unavailable. You can turn streaming off at any time.",
        QMessageBox::Cancel, this);
    auto *yes = consent.addButton("Enable for this session", QMessageBox::AcceptRole);
    consent.exec();
    if (consent.clickedButton() == yes)
        liveCity.setEnabled(true);
}
void Game::drawWater(QPainter &p, const QTransform &trans) {
    struct Water {
        bool lake;
        int rank;
        QPainterPath geometry;
        R box;
    };
    static const auto features = [] {
        vector<Water> list;
        for (auto entry : readJson(":/landscape/water.json").array()) {
            auto record = entry.toArray();
            Water water{record[0].toBool(), record[1].toInt(), {}, {}};
            for (auto ring : record[3].toArray()) {
                Line line;
                for (auto pt : ring.toArray()) {
                    auto q = pt.toArray();
                    line << geo::project({q[0].toDouble(), q[1].toDouble()});
                }
                water.geometry.addPolygon(line);
            }
            water.box = water.geometry.boundingRect();
            list.push_back(std::move(water));
        }
        return list;
    }();
    const auto view = bounds();
    p.save();
    for (auto &f : features) {
        if (!view.intersects(f.box) || (mpp > 9000 && f.rank > 4) || (mpp > 2800 && f.rank > 7))
            continue;
        if (!w.continental && mpp > 400 && !f.box.intersects(terrain.border.boundingRect()))
            continue;
        auto outline = trans.map(f.geometry);
        if (f.lake) {
            p.fillPath(outline, Color(53, 115, 148, 220));
        } else {
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(Color(50, 119, 154, mpp > 2500 ? 150 : 185), clamp((11. - f.rank) * .16, .6, 2.),
                          Qt::SolidLine, Qt::RoundCap));
            p.drawPath(outline);
        }
    }
    p.restore();
}
