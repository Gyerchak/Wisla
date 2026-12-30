#include "game.hpp"
#include <QApplication>
#include <QDesktopServices>
#include <QMouseEvent>
#include <iostream>
using namespace paint;
namespace paint {
QFont font(int size, int weight, bool mono) {
    QFont f(mono ? "DejaVu Sans Mono" : "Noto Sans");
    f.setPixelSize(size);
    f.setWeight(QFont::Weight(weight));
    return f;
}
void text(QPainter &p, R r, QString s, int px, Color c, int weight, int align, bool mono) {
    p.setFont(font(px, weight, mono));
    p.setPen(c);
    if (!s.isEmpty())
        p.drawText(r, align, QFontMetricsF(p.font()).elidedText(s, Qt::ElideRight, r.width()));
}
void box(QPainter &p, R r, Color fill, double rad, Color stroke) {
    p.setPen(stroke.alpha() ? QPen(stroke, 1) : QPen(Qt::NoPen));
    p.setBrush(fill);
    p.drawRoundedRect(r, rad, rad);
}
void card(QPainter &p, R r, Color fill) {
    for (int i = 1; i <= 5; i++)
        box(p, r.adjusted(-i, -i, i, i).translated(0, 4), Color(5, 20, 29, 9), 16 + i);
    box(p, r, fill, 16);
}
QString num(double n) {
    return QLocale(QLocale::English, QLocale::UnitedStates).toString(qRound64(n)).replace(",", " ");
}
QString signedNum(double n) {
    return (n > 0 ? "+" : "") + num(n);
}
QString compactNum(double n) {
    return std::abs(n) >= 1e6     ? QString::number(n / 1e6, 'f', 2) + " M"
           : std::abs(n) >= 10000 ? QString::number(n / 1000, 'f', 1) + " k"
                                  : num(n);
}
QString km(double m) {
    return m >= 1000 ? QString::number(m * .001, 'f', m >= 10000 ? 0 : 1) + " km" : num(m) + " m";
}
void icon(QPainter &p, int id, P at, double size, Color c) {
    p.save();
    p.translate(at);
    p.scale(size / 24., size / 24.);
    p.translate(-12, -12);
    p.setPen(QPen(c, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    auto path = [&](Line l) { p.drawPolyline(l); };
    auto rect = [&](double x, double y, double w, double h) { p.drawRoundedRect(R(x, y, w, h), 1.6, 1.6); };
    auto circ = [&](double x, double y, double r) { p.drawEllipse(P(x, y), r, r); };
    switch (id) {
    case Inspect:
    case ISearch:
        circ(10, 10, 6.6);
        path({{15, 15}, {21, 21}});
        break;
    case Road:
        path({{3, 21}, {8, 3}});
        path({{21, 21}, {16, 3}});
        path({{12, 4}, {12, 8}});
        path({{12, 13}, {12, 19}});
        break;
    case Rail:
        rect(5, 2, 14, 16);
        rect(8, 5, 8, 5);
        path({{8, 18}, {5, 22}});
        path({{16, 18}, {19, 22}});
        circ(9, 14, .6);
        circ(15, 14, .6);
        break;
    case Ship:
        path({{2, 12}, {12, 8}, {22, 12}, {19, 18}, {5, 18}, {2, 12}});
        path({{6, 10}, {6, 5}, {18, 5}, {18, 10}});
        path({{12, 2}, {12, 5}});
        path({{4, 21}, {20, 21}});
        break;
    case Housing:
    case IHome:
        path({{2, 11}, {12, 3}, {22, 11}});
        path({{5, 9}, {5, 21}, {10, 21}, {10, 14}, {14, 14}, {14, 21}, {19, 21}, {19, 9}});
        break;
    case Office:
        rect(4, 3, 11, 18);
        path({{16, 10}, {21, 10}, {21, 21}, {13, 21}});
        for (int y : {7, 11, 15})
            path({{8., double(y)}, {11., double(y)}});
        break;
    case Mill:
        path({{3, 21}, {3, 3}, {7, 3}, {8, 12}, {14, 8}, {14, 12}, {21, 8}, {21, 21}, {3, 21}});
        path({{8, 17}, {11, 17}});
        path({{15, 17}, {17, 17}});
        break;
    case Farm:
    case Park:
        path({{12, 22}, {12, 12}});
        path({{12, 15}, {6, 13}, {4, 7}, {10, 9}, {12, 15}, {18, 12}, {21, 4}, {14, 6}, {12, 12}});
        break;
    case Power:
        path({{14, 2}, {4, 14}, {11, 14}, {10, 22}, {20, 10}, {13, 10}, {14, 2}});
        break;
    case Pump:
    case Sewage: {
        QPainterPath a;
        a.moveTo(12, 2);
        a.cubicTo(10, 6, 5, 11, 5, 14);
        a.cubicTo(5, 24, 19, 24, 19, 14);
        a.cubicTo(19, 11, 14, 6, 12, 2);
        p.drawPath(a);
        if (id == Sewage)
            path({{8, 15}, {11, 17}, {15, 13}});
        break;
    }
    case Heat:
        for (int x : {6, 12, 18}) {
            QPainterPath a;
            a.moveTo(x, 21);
            a.cubicTo(x + 7, 15, x - 6, 9, x, 3);
            p.drawPath(a);
        }
        break;
    case Signal:
        path({{7, 21}, {12, 8}, {17, 21}});
        circ(12, 8, 2);
        p.drawArc(R(4, 1, 16, 15), -44 * 16, 90 * 16);
        p.drawArc(R(4, 1, 16, 15), 135 * 16, 90 * 16);
        break;
    case Station:
    case IBank:
        path({{2, 9}, {12, 3}, {22, 9}, {2, 9}});
        path({{3, 21}, {21, 21}});
        for (double x : {6., 12., 18.})
            path({{x, 12}, {x, 18}});
        break;
    case Move:
        for (int i = 0; i < 4; i++) {
            path({{12, 12}, {12, 2}, {8, 6}});
            path({{12, 2}, {16, 6}});
            p.translate(24, 0);
            p.rotate(90);
        }
        break;
    case Erase:
        path({{3, 14}, {14, 3}, {22, 11}, {12, 21}, {10, 21}, {3, 14}});
        path({{8, 10}, {16, 17}});
        path({{11, 21}, {22, 21}});
        break;
    case IMap:
        path({{2, 5}, {9, 2}, {15, 5}, {22, 2}, {22, 19}, {15, 22}, {9, 19}, {2, 22}, {2, 5}});
        path({{9, 2}, {9, 19}});
        path({{15, 5}, {15, 22}});
        break;
    case IPlus:
        path({{12, 4}, {12, 20}});
        [[fallthrough]];
    case IMinus:
        path({{4, 12}, {20, 12}});
        break;
    case ITarget:
        circ(12, 12, 7);
        circ(12, 12, 2);
        for (int i = 0; i < 4; i++) {
            path({{12, 2}, {12, 5}});
            p.translate(24, 0);
            p.rotate(90);
        }
        break;
    case IPlay:
    case IFast:
        p.setBrush(c);
        p.drawPolygon(Line{{6, 4}, {18, 12}, {6, 20}});
        if (id == IFast)
            path({{21, 5}, {21, 19}});
        break;
    case IPause:
        p.fillRect(R(6, 4, 4, 16), c);
        p.fillRect(R(14, 4, 4, 16), c);
        break;
    case ILayers:
    case ITilt:
        path({{2, 8}, {12, 3}, {22, 8}, {12, 13}, {2, 8}});
        path({{2, 13}, {12, 18}, {22, 13}});
        if (id == ILayers)
            path({{2, 17}, {12, 22}, {22, 17}});
        break;
    case ISave:
        path({{3, 3}, {17, 3}, {21, 7}, {21, 21}, {3, 21}, {3, 3}});
        rect(7, 13, 10, 8);
        path({{8, 3}, {8, 8}, {15, 8}, {15, 3}});
        break;
    case IEye:
        path({{2, 12}, {7, 6}, {17, 6}, {22, 12}, {17, 18}, {7, 18}, {2, 12}});
        circ(12, 12, 3);
        break;
    case IPeople:
        circ(10, 8, 4);
        p.drawArc(R(2, 14, 16, 14), 0, 180 * 16);
        p.drawArc(R(13, 5, 7, 7), -80 * 16, 165 * 16);
        path({{18, 14}, {21, 16}, {22, 20}});
        break;
    case IChart:
        path({{3, 3}, {3, 21}, {21, 21}});
        path({{6, 15}, {11, 10}, {15, 13}, {21, 5}});
        break;
    case IHelp:
        circ(12, 12, 9.5);
        text(p, {3, 1, 18, 21}, "?", 15, c, 750, Qt::AlignCenter);
        break;
    case IClose:
        path({{6, 6}, {18, 18}});
        path({{18, 6}, {6, 18}});
        break;
    case ICheck:
        path({{4, 12}, {10, 18}, {21, 6}});
        break;
    case IMarker:
        circ(12, 9, 3);
        path({{12, 22}, {5, 13}, {5, 6}, {9, 2}, {15, 2}, {19, 6}, {19, 13}, {12, 22}});
        break;
    case IBack:
        path({{20, 12}, {4, 12}, {10, 6}});
        path({{4, 12}, {10, 18}});
        break;
    case INext:
        path({{4, 12}, {20, 12}, {14, 6}});
        path({{20, 12}, {14, 18}});
        break;
    case IEmpty:
        path({{2, 19}, {9, 7}, {14, 14}, {17, 10}, {22, 19}, {2, 19}});
        circ(16, 5, 2);
        break;
    case ISliders:
        for (int i = 0; i < 3; i++) {
            double y = 6 + i * 6, x = 8 + (i % 2) * 8;
            path({{3, y}, {x - 2, y}});
            circ(x, y, 2);
            path({{x + 2, y}, {21, y}});
        }
        break;
    default:
        circ(12, 12, 8);
        break;
    }
    p.restore();
}
} // namespace paint
namespace {
const Color debt("#ae4736");
QString cashText(double amount, bool sign = false) {
    QString unit = " m";
    if (std::abs(amount) < 1 && std::abs(amount) > .0000001) {
        amount *= 1000;
        unit = " k";
    }
    return (sign && amount > 0 ? "+zł " : "zł ") + QString::number(amount, 'f', 2) + unit;
}
void tag(QPainter &p, R r, QString s, Color c = muted) {
    text(p, r, s, 11, c, 700, Qt::AlignLeft | Qt::AlignVCenter, true);
}
void rule(QPainter &p, double x, double y, double w) {
    p.fillRect(R(x, y, w, 1), line);
}
QString percent(double v) {
    return num(v * 100) + "%";
}
constexpr int mid = Qt::AlignCenter, right = Qt::AlignRight | Qt::AlignVCenter;
void meter(QPainter &p, R r, double value, Color color) {
    box(p, r, Color("#dce4dd"), r.height() / 2);
    if (value > 0)
        box(p, R(r.x(), r.y(), r.width() * clamp(value, 0., 1.), r.height()), color, r.height() / 2);
}
void legend(QPainter &p, double x, double y, Color hue, QString s, bool dashed) {
    p.setPen(QPen(hue, 3, dashed ? Qt::DashLine : Qt::SolidLine, Qt::RoundCap));
    p.drawLine(P(x, y), P(x + 24, y));
    text(p, {x + 34, y - 12, 112, 24}, s, 12, white, 600);
}
} // namespace
void Game::btn(QPainter &p, R r, QString label, Action action, bool active, int ico, QString tip) {
    hit(r, action, tip);
    Color bg = active ? mint : Color("#e4eae4"), c = active ? Color("#075846") : ink;
    if (r.contains(pointer))
        bg = active ? mint.lighter(106) : Color("#d4e4dc");
    box(p, r, bg, 8);
    if (ico >= 0)
        icon(p, ico, label.isEmpty() ? r.center() : P(r.x() + 19, r.center().y()), 18, c);
    if (!label.isEmpty())
        text(p, ico < 0 ? r : r.adjusted(32, 0, -6, 0), label, 13, c, 650,
             ico < 0 ? mid : Qt::AlignLeft | Qt::AlignVCenter);
}
void Game::intro(QPainter &p) {
    double x = 24, y = std::max(88., H * .5 - 263);
    R r(x, y, 326, 550);
    hit(r);
    card(p, r, paper);
    tag(p, {x + 22, y + 17, 221, 20},
        w.continental ? ("02   /   " + w.countryName(w.towns[selected].nation).toUpper())
                      : QString("01   /   POLAND"),
        teal);
    if (w.continental)
        icon(p, IMap, {x + 284, y + 30}, 24, teal);
    else {
        box(p, {x + 269, y + 20, 32, 10}, white, 1, line);
        box(p, {x + 269, y + 29, 32, 9}, Color("#d34251"), 1);
    }
    text(p, {x + 21, y + 42, 292, 40}, "Choose your start", 26, ink, 740);
    text(p, {x + 22, y + 84, 286, 23},
         w.continental ? "Select a country, square and site." : "Select a city or click the map.", 14, muted);
    R searchBox(x + 21, y + 120, 284, 40);
    box(p, searchBox, white, 9, line);
    icon(p, ISearch, {x + 42, y + 140}, 17, muted);
    text(p, searchBox.adjusted(38, 0, -32, 0), w.continental ? "Browse countries and places" : "Find a place",
         14, muted);
    tag(p, {x + 281, y + 130, 20, 20}, "F");
    hit(searchBox, [this] { openSearch(); });
    auto &t = w.towns[selected];
    tag(p, {x + 22, y + 177, 285, 18},
        customSite ? "CUSTOM SITE   /   NEAR " + t.name.toUpper() : t.province.toUpper());
    text(p, {x + 21, y + 198, 274, 35},
         customSite  ? "New settlement"
         : site >= 0 ? w.atlas->places[site].name
                     : t.name,
         23, ink, 720);
    auto a = customSite ? custom : site >= 0 ? w.atlas->places[site].pos : t.pos;
    icon(p, IPeople, {x + 31, y + 250}, 17, teal);
    text(p, {x + 46, y + 237, 116, 26},
         customSite  ? QString("0")
         : site >= 0 ? (w.atlas->places[site].people && w.settled ? compactNum(w.atlas->places[site].people)
                                                                  : QString("Locality"))
                     : compactNum(t.pop),
         14, ink, 650);
    icon(p, IEmpty, {x + 180, y + 250}, 18, teal);
    text(p, {x + 195, y + 237, 112, 26}, num(terrain.land(a).z) + " m ASL", 14, ink, 650);
    rule(p, x + 22, y + 276, 282);
    tag(p, {x + 22, y + 288, 268, 18}, "STARTING WORLD");
    for (int k = 0; k < 2; k++) {
        R b(x + 21, y + 315 + k * 67, 284, 59);
        bool on = w.settled == (k == 0);
        box(p, b, on ? Color("#def2e7") : white, 10, on ? teal : line);
        icon(p, k ? int(IEmpty) : int(Office), {b.x() + 24, b.center().y()}, 23, on ? teal : muted);
        text(p, b.adjusted(47, 7, -24, -29), k ? "Empty map" : "Populated map", 14, ink, 700);
        text(p, b.adjusted(47, 29, -10, -6),
             k               ? "Starter routes only"
             : w.continental ? "GUS · World Bank · GeoNames"
                             : "GUS · June 2026",
             12, muted);
        if (on)
            icon(p, ICheck, {b.right() - 21, b.center().y()}, 16, teal);
        hit(b, [this, k] {
            if (w.settled != (k == 0)) {
                w.reset(k == 0, false, false, w.continental);
                invalidate();
            }
        });
    }
    R play(x + 21, y + 463, 284, 47);
    box(p, play, play.contains(pointer) ? teal : ink, 10);
    text(p, play.adjusted(17, 0, 0, 0), "Start simulation", 16, white, 700);
    icon(p, INext, {play.right() - 25, play.center().y()}, 21, mint);
    hit(play, [this] { start(w.settled); });
    R multiplayer(x + 1, y + 562, 324, 49);
    box(p, multiplayer, multiplayer.contains(pointer) ? mint.lighter(106) : mint, 12);
    icon(p, IPeople, {x + 27, y + 586}, 22, ink);
    text(p, multiplayer.adjusted(50, 0, -52, 0), "Multiplayer", 16, ink, 740);
    text(p, multiplayer.adjusted(230, 0, -18, 0), "F3", 13, teal, 680, right);
    hit(multiplayer, [this] { lobby(); }, "Host or join a LAN game");
    R lastRow(x + 21, y + 514, 284, 29);
    if (QFile::exists(savePath)) {
        text(p, lastRow, "Continue saved game", 13, teal, 650, mid);
        hit(lastRow, [this] { resume(); });
    } else
        text(p, lastRow, "Starts paused   ·   One month per tick", 11, muted, 500, mid);
}
void Game::panel(QPainter &p) {
    if (compact)
        return;
    const double x = 22, y = 88;
    R r(x, y, 326, 486);
    card(p, r, paper);
    hit(r);
    const auto &t = w.towns[selected];
    if (inspected) {
        auto &b = *inspected;
        auto area = [](const Line &l) {
            double a = 0;
            for (int j = 1; j < l.size(); j++)
                a += l[j - 1].x() * l[j].y() - l[j - 1].y() * l[j].x();
            return std::abs(a) * .5;
        };
        double size = area(b.foot);
        for (auto &hole : b.holes)
            size -= area(hole);
        size *= geo::scaleX(b.bounds.center());
        tag(p, {x + 20, y + 16, 290, 24},
            b.osm.isEmpty() ? "BDOT10k   /   FOOTPRINT" : "OPENSTREETMAP   /   FOOTPRINT", teal);
        QString use =
            QMap<int, QString>{{110, "Residential"}, {101, "Industrial"}, {103, "Retail"}, {105, "Office"}}
                .value(b.use, "Building");
        text(p, {x + 19, y + 48, 288, 43}, b.name.isEmpty() ? use : b.name, b.name.isEmpty() ? 24 : 18, ink,
             710);
        auto bounds = b.foot.boundingRect();
        double fit = std::min(227. / std::max(1., bounds.width()), 134. / std::max(1., bounds.height()));
        QTransform tr;
        tr.translate(x + 163, y + 176);
        tr.scale(fit, -fit);
        tr.translate(-bounds.center().x(), -bounds.center().y());
        QPainterPath shape;
        shape.addPolygon(tr.map(b.foot));
        for (auto &hole : b.holes)
            shape.addPolygon(tr.map(hole));
        p.setPen(QPen(teal, 1.6));
        p.setBrush(mint);
        p.drawPath(shape);
        text(p, {x + 23, y + 276, 285, 30}, "Footprint      " + num(size) + " m²", 16, ink, 670);
        text(p, {x + 23, y + 310, 285, 30},
             (b.osm.isEmpty() ? QString("Storeys         ") : QString("Floors / estimate     ")) +
                 (b.floors ? num(b.floors) : QString("Unknown")),
             15, ink);
        text(p, {x + 23, y + 346, 285, 30},
             b.osm.isEmpty() ? ("KŚT code      " + (b.use ? num(b.use) : QString("Unknown")))
                             : "OSM use        " + b.osm,
             15, ink);
        if (b.use == 110) {
            auto plan = housing::surveyed(b.style(), b.levels(), size);
            auto code = w.districts.codeAt(b.bounds.center());
            const Town *place = nullptr;
            for (const auto &candidate : w.towns) {
                if (code.isEmpty() || !candidate.code.startsWith(code))
                    continue;
                if (!place || dist(candidate.pos, b.bounds.center()) < dist(place->pos, b.bounds.center()))
                    place = &candidate;
            }
            int homes = std::max(1, qRound((place ? place->dwellingFactor : 1.) * plan.dwellings()));
            auto places = qRound(double(plan.capacity()) * homes / std::max(1, plan.dwellings()));
            text(p, {x + 23, y + 379, 285, 25},
                 "Est. " + num(homes) + " homes   ·   " + num(places) + " places", 14, teal, 680);
        } else
            text(p, {x + 23, y + 380, 285, 25}, "No residential capacity", 12, muted);
        btn(p, {x + 20, y + 423, 285, 42}, "Back to district", [this] { inspected.reset(); }, true, IBack);
        return;
    }
    bool project = selectedProject >= 0 && selectedProject < int(w.projects.size());
    tag(p, {x + 20, y + 14, 233, 20},
        project              ? "PROJECT DETAIL"
        : t.rural            ? "RURAL MUNICIPALITY"
        : selected == w.home ? "HOME   /   " + t.province.toUpper()
                             : t.province.toUpper(),
        teal);
    text(p, {x + 19, y + 34, 250, 39}, project ? w.projects[selectedProject].ref : t.name, 23, ink, 740);
    btn(
        p, {x + 267, y + 22, 39, 39}, "",
        [this] {
            if (selectedProject >= 0) {
                selectedProject = -1;
                invalidate();
            } else {
                openSearch();
            }
        },
        false, project ? IClose : ISearch, project ? "Close project" : "Find a place  ·  F");
    const double left = x + 20;
    auto row = [&](double yy, QString title, QString value, Color c = ink) {
        text(p, {left, y + yy, 165, 25}, title, 13, muted, 550);
        text(p, {left + 133, y + yy, 152, 25}, value, 14, c, 670, right);
    };
    if (project) {
        auto &pr = w.projects[selectedProject];
        rule(p, left, y + 84, 286);
        row(99, "Network", items[pr.kind].name);
        const auto &payer = w.budgets[pr.payer];
        text(p, {left, y + 132, 285, 25}, QString(tierName[payer.tier]) + " budget    /    " + payer.name, 13,
             teal, 650);
        hit(
            {left, y + 130, 285, 30},
            [this] {
                int id = w.projects[selectedProject].payer;
                if (w.continental && id == 0) {
                    showTrade();
                    return;
                }
                int tier = w.budgets[id].tier;
                if (w.towns[selected].gov[tier] != id) {
                    for (int i = 0; i < int(w.towns.size()); ++i)
                        if (w.towns[i].gov[tier] == id) {
                            selected = i;
                            break;
                        }
                }
                showBudget(tier);
            },
            "View the paying government");
        if (route(pr.kind)) {
            row(165, w.international(pr) ? "International route" : "Length", km(geo::length(pr.line)));
            row(198, "Peak trips / day", num(pr.people));
            row(231, "Peak tonnes / day", num(pr.freight));
            row(264, "Daily capacity", num(pr.capacity));
            double ratio = pr.peak;
            row(304, "Load", percent(ratio), ratio >= 1 ? Color("#b14633") : teal);
            meter(p, {left, y + 337, 285, 7}, ratio, ratio >= 1 ? Color("#b14633") : teal);
            btn(
                p, {left, y + 346, 285, 25},
                pr.kind == Road ? "Road settings  /  upgrade   ·   F8" : "Timetable  /  stops   ·   F8",
                [this] { showRoute(); }, true);
            for (int i = 0; i < 3; i++)
                btn(
                    p, {left + 96 * i, y + 375, 92, 32}, QStringList{"Lean", "Normal", "Boost"}[i],
                    [this, i] {
                        if (room.active()) {
                            auto reason = post(Session::edit(selectedProject, "service", {}, i));
                            if (!reason.isEmpty())
                                inform(reason);
                            return;
                        }
                        w.projects[selectedProject].service = i;
                        w.assess();
                        invalidate();
                    },
                    pr.service == i, -1,
                    QStringList{"55% capacity, 65% upkeep", "Standard capacity and cost",
                                "165% capacity, 185% upkeep"}[i]);
        } else {
            row(167, "District", w.towns[pr.owner].name);
            if (pr.kind == Housing || pr.kind == Office) {
                row(202, "Floors", num(pr.storeys()));
                if (pr.kind == Housing) {
                    auto stock = housing::design(pr.style, pr.storeys());
                    row(272, "Dwellings / places", num(stock.dwellings()) + "  /  " + num(stock.capacity()),
                        teal);
                    row(305, "Up to 1 / 2 / 3 / 5",
                        num(stock.units[0]) + " / " + num(stock.units[1]) + " / " + num(stock.units[2]) +
                            " / " + num(stock.units[3]));
                    const auto &owner = w.towns[pr.owner];
                    const auto living =
                        housing::buildingShare(owner.stockHomes, owner.occupancy, pr.unitStart, stock);
                    row(335, "Residents / crowded",
                        num(living.population()) + " / " + num(living.affectedTotal()),
                        living.affectedTotal() ? Color("#a7442e") : teal);
                    btn(
                        p, {left, y + 371, 285, 37}, "Housing ledger",
                        [this] {
                            selected = w.projects[selectedProject].owner;
                            showHomes();
                        },
                        false, Housing);
                }
            } else
                row(202, "Tier", num(pr.scale));
            row(237, "Build cost", "zł " + num(pr.cost) + " m");
        }
        if (room.active() && !room.canEdit(selectedProject) && route(pr.kind)) {
            R noEdit(left, y + 372, 285, 37);
            box(p, noEdit, Color("#e4eae4"), 7);
            text(p, noEdit, "Read only   /   Managed by another player", 12, muted, 620, mid);
            hit(noEdit);
        }
        btn(
            p, {left, y + 422, 285, 43}, "Back to district",
            [this] {
                selectedProject = -1;
                invalidate();
            },
            true, IBack);
        return;
    }
    for (int k = 0; k < 3; k++) {
        R b(left + k * 96, y + 82, 91, 33);
        bool on = tab == k;
        box(p, b, on ? ink : Color("#e4eae4"), 7);
        text(p, b, QStringList{"District", "Services", "Economy"}[k], 12, on ? white : ink, 650, mid);
        hit(b, [this, k] {
            tab = k;
            invalidate();
        });
    }
    if (tab == 0) {
        tag(p, {left, y + 132, 254, 19},
            w.continental && t.nation != "PL" ? "CATCHMENT RESIDENTS" : "RESIDENTS");
        text(p, {left, y + 149, 202, 40}, num(t.pop), 27, ink, 740);
        text(p, {left + 180, y + 152, 104, 30}, signedNum(t.change) + " / mo", 12,
             t.change < 0 ? Color("#b55336") : teal, 650, right);
        btn(
            p, {left, y + 193, 285, 33}, "Housing   ·   " + num(t.homes) + " places   ›",
            [this] { showHomes(); }, false, Housing, "View dwellings, crowding and living conditions");
        row(231, "Jobs", num(t.jobs));
        row(260, "Net migration", signedNum(t.migration));
        row(289, "Daily trips", num(t.activity));
        row(318, "Freight per day", num(t.exported) + " t");
        row(345, "Rent / wage indices", percent(t.rent) + "  /  " + percent(t.wage));
        row(373, "Quality of life", percent(t.appeal), teal);
        meter(p, {left, y + 402, 285, 6}, t.appeal, teal);
    } else if (tab == 1) {
        for (int i = 0; i < 5; i++) {
            double v = t.services[i];
            double by = 133 + i * 38;
            row(by,
                QStringList{"Power", "Drinking water", "Wastewater", "District heating",
                            "Internet & radio"}[i],
                percent(v));
            meter(p, {left, y + by + 25, 285, 4}, v, v > .75 ? teal : Color("#d79a36"));
        }
        row(327, "Water level / quality", percent(t.stock) + "  /  " + percent(t.quality));
        row(355, "Cropland / trees", percent(t.crop) + "  /  " + percent(t.trees));
        btn(
            p, {left, y + 379, 285, 32}, "Plants, pipes and weather", [this] { showServices(); }, true,
            Power);
    } else {
        const auto &budget = w.budgets[accountId()];
        for (int i = 0; i < 4; i++) {
            int tier = Local - i;
            btn(
                p, {left + i * 72, y + 130, 69, 32}, tierName[tier],
                [this, tier] {
                    fiscalTier = tier;
                    invalidate();
                },
                tier == fiscalTier);
        }
        text(p, {left, y + 171, 238, 30}, budget.name, 18, ink, 720);
        btn(
            p, {left + 247, y + 170, 38, 31}, "", [this] { viewJurisdiction(); }, false, IMap,
            "Fit this jurisdiction");
        row(206, "Treasury", cashText(budget.cash), budget.cash < 0 ? debt : teal);
        row(234, "Residents", num(budget.residents));
        row(262, "Last month", cashText(budget.result(), true), budget.result() < 0 ? debt : teal);
        row(290, "Tax / combined", num(budget.rate) + "%  /  " + num(w.taxRate(t)) + "%");
        row(318, "Services", QStringList{"Lean", "Standard", "Enhanced"}[budget.spending]);
        btn(
            p, {left, y + 358, 285, 42}, "Manage budget   ·   F2", [this] { showBudget(fiscalTier); }, false,
            IBank);
    }
    if (local) {
        btn(
            p, {left, y + 421, 139, 43}, room.active() ? "My city" : "Set home",
            [this] {
                if (room.active()) {
                    showMyCity();
                    return;
                }
                w.home = selected;
                if (w.continental && site >= 0) {
                    centre = w.atlas->places[site].pos;
                    invalidate();
                    inform("Home moved to " + w.atlas->places[site].name);
                } else {
                    focus(selected, true);
                    inform("Home moved to " + w.towns[selected].name);
                }
            },
            selected == w.home, ITarget);
        btn(
            p, {left + 146, y + 421, 139, 43}, agents ? "Agents on" : "Agents off",
            [this] {
                agents = !agents;
                if (agents && !speed)
                    inform("Press Space to start the clock");
            },
            agents, IPeople, "Local travel samples  ·  T");
    } else {
        btn(
            p, {left, y + 421, 285, 43}, room.active() ? "Manage my city" : "Manage this place",
            [this] { toggleLocal(); }, true, ITarget, "Enter local view  ·  L");
    }
}
void Game::toolbox(QPainter &p) {
    double y = H - 98;
    static const std::array<QStringList, 3> titles = {QStringList{"Straight", "Curve", "Chain"},
                                                      QStringList{"Street", "Avenue", "Motorway"},
                                                      QStringList{"Ground", "Bridge", "Tunnel"}};
    static const QStringList styles = {"Old town", "Modernist", "Brutalist", "Panel", "Glass", "New build"};
    double x = W / 2 - 525;
    R bar(x, y, 1050, 76);
    card(p, bar, deep);
    hit(bar);
    for (int i = 0; i < Count; i++) {
        R b(x + 9 + 57.4 * i, y + 8, 55, 60);
        bool on = tool == i;
        if (on || b.contains(pointer))
            box(p, b, on ? mint : Color("#203947"), 9);
        Color c = on           ? ink
                  : i == Erase ? Color("#ffb097")
                  : i <= Ship  ? Color("#9be2e2")
                  : i <= Farm  ? gold
                               : white;
        icon(p, i, {b.center().x(), y + 29}, 22, c);
        text(p, b.adjusted(0, 35, 0, 0),
             QStringList{"Inspect", "Road", "Rail", "Ferry", "Homes", "Office", "Factory", "Farm", "Power",
                         "Pump", "Sewage", "Heat", "Data", "Hub", "Park", "Move", "Remove"}[i],
             10, c, 600, mid);
        hit(b, [this, i] { chooseTool(i); }, items[i].help);
    }
    if (tool == Inspect)
        return;
    if (tool == Move || tool == Erase) {
        R b(x + 300, y - 58, 450, 43);
        card(p, b, paper);
        hit(b);
        text(p, b, items[tool].help, 13, ink, 620, mid);
        return;
    }
    bool expand = route(tool) || tool == Housing || tool == Office;
    const double bx = W / 2 - 223, by = y - (expand ? 158 : 118);
    R b(bx, by, 690, expand ? 145 : 105);
    card(p, b, paper);
    hit(b);
    text(p, {bx + 17, by + 10, 150, 25}, items[tool].name, 17, ink, 740);
    Project sample;
    sample.kind = tool;
    sample.scale = scale;
    sample.style = style;
    sample.floors = floors;
    sample.line = {{500000, 460000}, {501000, 460000}};
    text(p, {bx + 126, by + 10, 154, 25},
         "zł " + QString::number(w.cost(sample), 'f', 1) + " m" + (route(tool) ? " / km" : ""), 13, teal,
         660);
    const QStringList levels = tool == Road   ? titles[1]
                               : tool == Rail ? QStringList{"Single", "Double", "Express"}
                                              : QStringList{"Low", "Medium", "High"};
    if (tool == Housing || tool == Office) {
        const int n = sample.storeys();
        btn(p, {bx + 248, by + 9, 37, 30}, "−", [this, n] { floors = std::max(1, n - 1); });
        text(p, {bx + 286, by + 9, 88, 30}, num(n) + (n == 1 ? " floor" : " floors"), 14, ink, 700, mid);
        btn(p, {bx + 375, by + 9, 37, 30}, "+", [this, n] { floors = std::min(30, n + 1); });
        for (int k = 0; k < 3; k++) {
            int preset = housing::defaultFloors(k + 1);
            btn(
                p, {bx + 429 + 66 * k, by + 9, 61, 30}, num(preset) + " F",
                [this, k] {
                    scale = k + 1;
                    floors = 0;
                },
                n == preset, -1, "Set floor count");
        }
    } else
        for (int k = 0; k < 3; k++)
            btn(
                p, {bx + 292 + k * 96, by + 9, 92, 29}, levels[k],
                [this, k] {
                    scale = k + 1;
                    if (pattern == 2 && scale == 3) {
                        pattern = 0;
                        draft.clear();
                    }
                },
                scale == k + 1);
    btn(p, {bx + 642, by + 9, 32, 29}, "", [this] { chooseTool(Inspect); }, false, IClose);
    if (route(tool)) {
        routeTools(p, {bx, by - 53});
        for (int k = 0; k < 3; k++) {
            btn(
                p, {bx + 16 + k * 88, by + 49, 84, 31}, titles[0][k],
                [this, k] {
                    if (pattern >= 2)
                        pattern = 0;
                    curve = k == 1;
                    chain = k == 2;
                    draft.clear();
                },
                (k == 0 && !curve && !chain && pattern < 2) || (k == 1 && curve) || (k == 2 && chain));
            if (tool != Ship)
                btn(
                    p, {bx + 292 + k * 96, by + 49, 92, 31}, titles[2][k], [this, k] { style = k; },
                    style == k);
        }
        btn(p, {bx + 587, by + 49, 86, 31}, "Snap", [this] { snap = !snap; }, snap);
        text(p, {bx + 17, by + 94, 445, 29},
             pattern == 2   ? "Start → baseline end → perpendicular depth"
             : pattern == 3 ? "Choose endpoints. Survey seeks a gentler grade."
             : curve        ? "Start, control point, end"
             : chain        ? "Add points. Enter to build."
                            : "Click the start and end. Right-click cancels.",
             13, muted);
        btn(p, {bx + 472, by + 93, 99, 32}, "Undo", [this] {
            if (!draft.isEmpty())
                draft.removeLast();
        });
        btn(p, {bx + 578, by + 93, 95, 32}, "Build", [this] { finish(); }, true);
    } else if (tool == Housing || tool == Office) {
        btn(
            p, {bx + 16, by + 95, 135, 33}, "Single lot",
            [this] {
                rows = false;
                draft.clear();
            },
            !rows);
        btn(
            p, {bx + 157, by + 95, 144, 33}, "Build a row",
            [this] {
                rows = true;
                draft.clear();
            },
            rows);
        if (tool == Housing) {
            auto block = housing::design(style, sample.storeys());
            text(p, {bx + 316, by + 91, 356, 23},
                 num(block.dwellings()) + " homes   ·   " + num(block.capacity()) + " places per building",
                 14, teal, 680);
            text(p, {bx + 316, by + 113, 356, 21},
                 rows ? "Choose two points   ·   32 m spacing" : "Click to place   ·   312 m² footprint", 12,
                 muted);
        } else
            text(p, {bx + 316, by + 95, 356, 33},
                 rows ? "Choose two points  ·  32 m spacing" : "Click to place a building", 13, muted);
        for (int k = 0; k < 6; k++) {
            auto plan = housing::design(k, sample.storeys());
            btn(
                p, {bx + 16 + k * 110, by + 50, 105, 34}, styles[k], [this, k] { style = k; }, style == k, -1,
                tool == Housing ? num(plan.dwellings()) + " homes   ·   " + num(plan.capacity()) + " places"
                                : QString());
        }
    } else if (tool == Power) {
        for (int i = 0; i < 4; i++)
            btn(
                p, {bx + 16 + 165 * i, by + 50, 159, 36}, QStringList{"Gas", "Wind", "Solar", "Hydro"}[i],
                [this, i] { style = i; }, style == i);
    } else
        text(p, {bx + 17, by + 50, 630, 35}, QString(items[tool].help) + "    /    Click a site to build", 14,
             muted, 550);
}
void Game::viewTools(QPainter &p) {
    const double x = W - 67, y = 92;
    bool showMenu = category == 1;
    auto darkButton = [&](double yy, int id, QString tip, Action a, bool active = false) {
        R b(x, yy, 43, 43);
        box(p, b, active ? mint : b.contains(pointer) ? Color("#284756") : ink, 10);
        icon(p, id, b.center(), 21, active ? ink : white);
        hit(b, a, tip);
    };
    darkButton(y, ILayers, "Map layers", [this] { category = category == 1 ? 0 : 1; }, showMenu);
    darkButton(y + 51, IMap,
               w.continental   ? "Fit atlas  ·  Home"
               : room.active() ? "Fit network  ·  Home"
                               : "Fit Poland  ·  Home",
               [this] { country(); });
    darkButton(y + 102, IPlus, "Zoom in", [this] { zoom(anchor(), .58); });
    darkButton(y + 153, IMinus, "Zoom out", [this] { zoom(anchor(), 1 / .58); });
    darkButton(
        y + 204, ITilt, "Tilt at street scale",
        [this] {
            tilted = !tilted;
            invalidate();
        },
        tilted && mpp < 8);
    if (!setup)
        darkButton(
            y + 255, IEye, "Toggle district panel  ·  Tab",
            [this] {
                compact = !compact;
                invalidate();
            },
            compact);
    if (showMenu) {
        R r(x - 224, y, 213, 437);
        card(p, r, paper);
        hit(r);
        tag(p, r.adjusted(16, 12, -10, -325), "MAP LAYERS");
        for (int i = 0; i < 4; i++)
            btn(
                p, {r.x() + 13, y + 43 + i * 37, 187, 32},
                QStringList{"Landscape", "Elevation", "Crops & forest", "Network load"}[i],
                [this, i] {
                    layer = i;
                    invalidate();
                },
                i == layer);
        bool *opts[] = {&showRegions, &showRoutes, &showNames, &low, &showFleet, &showWater};
        for (int i = 0; i < 6; i++)
            btn(
                p, {r.x() + 13, y + 201 + i * 37, 187, 32},
                QStringList{"Regions", "Starter routes", "Place names", "Low detail", "Moving services",
                            "Rivers & lakes"}[i],
                [this, v = opts[i]] {
                    *v = !*v;
                    invalidate();
                },
                *opts[i], *opts[i] ? ICheck : -1);
    }
    if (setup && showRoutes && (!w.continental || (geo::polishGrid(centre) && mpp < 1500))) {
        R legendBox(W / 2 - 59, H - 77, 414, 43);
        box(p, legendBox, ink, 11);
        hit(legendBox);
        legend(p, legendBox.x() + 19, H - 56, road, "A4  ·  S7 / DK7", false);
        legend(p, legendBox.x() + 212, H - 56, rail, "E30  ·  EIP 3504", true);
    }
    double v = std::pow(10., std::floor(std::log10(mpp * 95.)));
    for (double factor : {5., 2.})
        if (v * factor / mpp < 120) {
            v *= factor;
            break;
        }
    double sy = setup ? H - 53 : tool == Inspect ? H - 147 : H - 348, sw = v / mpp;
    R scaleR(W - 184, sy - 19, 160, 40);
    box(p, scaleR, Color(10, 30, 40, 208), 8);
    p.setPen(QPen(white, 1.8));
    p.drawPolyline(Line{{W - 171, sy}, {W - 171, sy + 5}, {W - 171 + sw, sy + 5}, {W - 171 + sw, sy}});
    text(p, {W - 128, sy - 16, 95, 18}, km(v), 11, white, 650, right, true);
    box(p, {W - 561, H - 22, 543, 21}, Color(11, 28, 40, 218), 5);
    hit(
        {W - 561, H - 22, 543, 21},
        [] { QDesktopServices::openUrl(QUrl("https://www.openstreetmap.org/copyright")); },
        "OpenStreetMap attribution and licence");
    text(
        p, {W - 551, H - 21, 529, 18},
        "© OpenStreetMap contributors   ·   GUGiK   ·   GUS   ·   COP30   ·   ESA   ·   GEBCO   ·   GeoNames",
        10, white, 600, right);
}
void Game::popup(QPainter &p) {
    if (ledger) {
        housingLedger(p);
        return;
    }
    if (accounts) {
        budgetWindow(p);
        return;
    }
    if (stats) {
        national(p);
        return;
    }
    if (installPrompt) {
        p.fillRect(R(0, 0, W, H), Color(3, 17, 26, 135));
        hit({0, 0, W, H});
        R r(W / 2 - 250, H / 2 - 138, 500, 276);
        card(p, r, paper);
        tag(p, r.adjusted(24, 16, -24, -230), "GUGiK   /   BDOT10k", teal);
        text(p, r.adjusted(24, 48, -24, -186), "Add county " + w.towns[selected].code.left(4) + " detail", 22,
             ink, 740);
        p.setPen(ink);
        p.setFont(paint::font(14));
        p.drawText(r.adjusted(24, 99, -24, -87), Qt::TextWordWrap,
                   "Download this county’s buildings and streets from Poland’s official Geoportal. Up to 350 "
                   "MB to download, plus local storage for the expanded files. You can play during import.");
        btn(p, {r.x() + 24, r.y() + 205, 160, 43}, "Cancel", [this] { installPrompt = false; });
        btn(p, {r.x() + 198, r.y() + 205, 276, 43}, "Download county", [this] { importCounty(); }, true);
    } else if (search || confirm || help) {
        R screenRect(0, 0, W, H);
        p.fillRect(screenRect, Color(3, 17, 26, 135));
        hit(screenRect, [this] { search = help = confirm = false; });
        double x = W / 2 - 278, y = H / 2 - (confirm ? 113 : 260);
        R r(x, y, 556, confirm ? 226 : 520);
        card(p, r, paper);
        hit(r);
        btn(p, {x + 502, y + 19, 34, 34}, "", [this] { search = help = confirm = false; }, false, IClose);
        if (search) {
            text(p, {x + 24, y + 17, 462, 42}, "Find a place", 22, ink, 740);
            R input(x + 24, y + 70, 508, 47);
            box(p, input, white, 8, teal);
            icon(p, ISearch, {x + 47, y + 94}, 18, teal);
            text(p, input.adjusted(42, 0, -12, 0),
                 query.isEmpty() ? "Type a city or municipality…" : query + "|", 15,
                 query.isEmpty() ? muted : ink);
            int k = 0;
            firstMatch = -1;
            auto plain = [](QString s) {
                s = s.toLower().replace("ł", "l").normalized(QString::NormalizationForm_D);
                s.remove(QRegularExpression("\\p{Mn}"));
                return s;
            };
            const QString needle = plain(query);
            for (int i = 0; i < int(w.towns.size()) && k < 8; i++) {
                auto &t = w.towns[i];
                if (!needle.isEmpty() && !plain(t.name).contains(needle))
                    continue;
                if (!k)
                    firstMatch = i;
                R b(x + 24, y + 132 + k * 46, 508, 43);
                if (b.contains(pointer))
                    box(p, b, Color("#deeee4"));
                text(p, b.adjusted(8, 0, -231, 0), t.name, 15, ink, 670);
                text(p, b.adjusted(211, 0, -85, 0), t.province, 12, muted, 500, right);
                text(p, b.adjusted(398, 0, -8, 0), compactNum(t.pop), 13, teal, 650, right);
                hit(b, [this, i] {
                    focus(i, local);
                    if (!local) {
                        centre = w.towns[i].pos;
                        mpp = std::min(mpp, 180.);
                        invalidate();
                    }
                });
                k++;
            }
            if (!k)
                text(p, {x + 20, y + 190, 516, 50}, "No matching place", 15, muted, 500, mid);
        } else if (confirm) {
            text(p, {x + 24, y + 16, 438, 43}, "Simulation paused", 22, ink, 740);
            text(p, {x + 24, y + 71, 505, 29}, "One local save slot. Closing the window also saves.", 14,
                 muted);
            btn(
                p, {x + 24, y + 143, 157, 48}, "Save & menu",
                [this] {
                    QDir().mkpath(QFileInfo(savePath).path());
                    if (!w.save(savePath)) {
                        inform("Save failed");
                        return;
                    }
                    w.reset(true, false, false, w.continental);
                    site = -1;
                    selected = 0;
                    setup = true;
                    customSite = compact = confirm = local = agents = false;
                    chooseTool(Inspect);
                    country();
                },
                false, ISave);
            btn(p, {x + 194, y + 143, 157, 48}, "Reload", [this] { resume(); }, false, IBack);
            btn(p, {x + 365, y + 143, 166, 48}, "Resume", [this] { confirm = false; }, true, IPlay);
        } else {
            text(p, {x + 24, y + 17, 476, 42}, "Field guide", 23, ink, 740);
            auto copy = [&](int dy, QString title, QString body) {
                tag(p, {x + 25, y + dy, 500, 19}, title, teal);
                p.setPen(ink);
                p.setFont(paint::font(13, 500));
                p.drawText(R(x + 25, y + dy + 23, 504, 69), Qt::TextWordWrap, body);
            };
            copy(70, "01   /   COUNTRY",
                 "F finds a place. F4 opens the atlas. Home fits the map. Space runs time. F2 opens budgets, "
                 "F3 multiplayer, F5 saves, F6 trade and F9 offline map packs.");
            copy(155, "02   /   BUILD",
                 "Draw roads (R) or rail (G) between town markers. Enter finishes a chain. Right-click "
                 "cancels. Select a route and press F8 for stops, departure times and utilities.");
            copy(240, "03   /   LOCAL",
                 "L enters the selected place. Set home moves the active area. T toggles traffic samples. F7 "
                 "opens the 3D view. Tab hides the district panel. F11 toggles fullscreen.");
            copy(325, "04   /   BUILDING & STREET COVERAGE",
                 QString("Poland has %1 / 380 counties installed. Press F9 to add mapped buildings and "
                         "streets across the atlas. Roofs and missing heights are illustrative.")
                     .arg(10 + packPath.size()));
            copy(414, "05   /   SOURCES",
                 "GUS, GUGiK, © OpenStreetMap contributors (ODbL), Copernicus WorldDEM-30, ESA WorldCover "
                 "2021, GEBCO, Natural Earth, GeoNames and World Bank. See NOTICE.md.");
        }
    } else if (auto h = hovered(); h && !h->tip.isEmpty()) {
        double width = QFontMetricsF(paint::font(12, 600)).horizontalAdvance(h->tip) + 30;
        R b(clamp(pointer.x() - width / 2, 8., W - width - 8),
            pointer.y() > 100 ? pointer.y() - 46 : pointer.y() + 29, width, 33);
        box(p, b, deep, 8);
        text(p, b, h->tip, 12, white, 600, mid);
    }
}
void Game::hud(QPainter &p) {
    R top(0, 0, W, 68);
    hit(top);
    p.fillRect(top, deep);
    p.setPen(QPen(mint, 3.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPolyline(Line{{24, 22}, {32, 46}, {41, 29}, {50, 46}, {58, 22}});
    p.setPen(QPen(gold, 2.4, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(P(35, 21), P(48, 21));
    text(p, {71, 9, 112, 50}, "WISŁA", 23, white, 800);
    auto divider = [&](double x) { p.fillRect(R(x, 17, 1, 34), Color("#31434a")); };
    divider(174);
    auto stat = [&](double x, double width, QString title, QString value, Color color) {
        tag(p, {x, 10, width, 18}, title, dim);
        text(p, {x, 27, width, 31}, value, 17, color, 650);
    };
    auto dark = [&](R b, int id, QString s, Action action, bool on = false) {
        box(p, b, on ? mint : b.contains(pointer) ? Color("#395361") : Color("#203641"), 8);
        icon(p, id, b.center(), 18, on ? ink : white);
        hit(b, action, s);
    };
    if (setup) {
        stat(200, 165, w.continental ? "CONTINENTAL" : "NATIONAL", w.continental ? "World atlas" : "Poland",
             white);
        stat(W - 585, 163, w.continental ? "TERRITORIES" : "MAP AREA",
             w.continental ? num(w.atlas->nations.size()) : "313 731 km²", white);
        stat(W - 407, 160, "POPULATION",
             w.continental ? QString::number(w.pop / 1e9, 'f', 3) + " bn" : num(w.pop), white);
        intro(p);
    } else {
        stat(194, 157, "POPULATION",
             w.pop > 1e9 ? QString::number(w.pop / 1e9, 'f', 3) + " bn" : compactNum(w.pop), white);
        const auto &active = w.budgets[accountId()];
        stat(345, 166, QString(tierName[fiscalTier]).toUpper() + " TREASURY", cashText(active.cash),
             active.cash < 0 ? gold : mint);
        stat(513, 130, "TRIPS / DAY", compactNum(w.passengers), white);
        stat(644, 122, "FREIGHT / DAY", compactNum(w.cargo) + " t", gold);
        hit({184, 0, 569, 67}, [this] { stats = true; }, "Country statistics  ·  N");
        hit({336, 0, 168, 67}, [this] { showBudget(fiscalTier); }, active.name + "  ·  Budget  F2");
        divider(W - 469);
        auto date = QDate(2026, 6, 1).addMonths(w.month);
        stat(W - 452, 104, speed == 0 ? "PAUSED" : "RUNNING", date.toString("MMM yyyy"), white);
        for (int i = 0; i < 4; i++) {
            int v = std::array{0, 1, 3, 8}[i];
            R b(W - 347 + 39 * i, 16, 35, 36);
            if (i < 2)
                dark(
                    b, i == 0 ? IPause : IPlay, i == 0 ? "Pause" : "Run", [this, v] { chooseSpeed(v); },
                    speed == v);
            else {
                box(p, b, speed == v ? mint : Color("#203641"), 7);
                text(p, b, num(v) + "×", 13, speed == v ? ink : white, 700, mid);
                hit(b, [this, v] { chooseSpeed(v); });
            }
        }
        if (room.guest()) {
            R clockLock(W - 347, 16, 205, 36);
            box(p, clockLock, Color("#203641"), 8);
            text(p, clockLock, "Host clock    /    " + (speed ? num(speed) + "×" : QString("Paused")), 13,
                 mint, 650, mid);
            hit(clockLock, {}, "The host runs the shared simulation");
        } else
            dark({W - 179, 16, 36, 36}, ISave, "Save game  ·  F5", [this] { save(); });
        dark({W - 137, 16, 36, 36}, ISliders, "Menu  ·  Esc", [this] {
            if (room.active())
                roomPanel();
            else
                confirm = true;
        });
        panel(p);
        if (!compact && tool == Inspect) {
            btn(p, {22, 585, 326, 41}, "Country statistics   ·   N", [this] { stats = true; }, false, IChart);
        }
        if (local) {
            R b(369, 90, 183, 43);
            box(p, b, ink, 10);
            hit(b, [this] { toggleLocal(); });
            icon(p, IBack, b.topLeft() + P(21, 21), 17, mint);
            text(p, b.adjusted(39, 0, -9, 0), "Country view   L", 13, white, 630);
            R info(564, 90, 321, 43);
            box(p, info, ink, 10);
            hit(info);
            text(p, info.adjusted(12, 0, -8, 0),
                 QString("%1 footprints    /    %2")
                     .arg(num(visibleCount))
                     .arg(agents ? num(vehicleCount) + " samples" : "Agents off"),
                 13, mint, 600);
        }
#ifdef WISLA_COUNTY_IMPORT
        if (!room.active() && local && w.settled && QFile::exists("settlements/expand.py")) {
            const auto &t = w.towns[selected];
            QString county = t.code.left(4);
            if (!importing.isEmpty()) {
                R info(368, 146, 521, 38);
                box(p, info, ink, 9);
                hit(info);
                text(p, info.adjusted(15, 0, -12, 0), importing + "   /   " + progress, 13, mint, 620);
            } else if (!county.isEmpty() && !t.structures && !packPath.contains(county) && t.nation == "PL") {
                btn(
                    p, {369, 145, 250, 39}, "Add county detail · " + county, [this] { installPrompt = true; },
                    true, IPlus);
            }
        }
#endif
        toolbox(p);
        if (room.active())
            roomBar(p);
    }
    dark({W - 61, 16, 37, 36}, IHelp, "Field guide  ·  F1", [this] { help = true; });
    geographicTools(p);
    viewTools(p);
    if (!setup && !hovered() && pointer.x() > 0 && pointer.y() > 0) {
        auto a = world(pointer);
        auto sample = terrain.land(a);
        QString label =
            QString("E %1   N %2    %3 m ASL").arg(qRound(a.x())).arg(qRound(a.y())).arg(sample.z);
        if (w.continental) {
            auto ll = geo::degrees(a);
            label = QString("%1°, %2°    %3 m ASL")
                        .arg(ll.y(), 0, 'f', 4)
                        .arg(ll.x() > 180 ? ll.x() - 360 : ll.x(), 0, 'f', 4)
                        .arg(sample.z);
        }
        R pos(18, H - 21, 290, 19);
        box(p, pos, Color(10, 30, 40, 205), 5);
        text(p, pos, label, 11, white, 550, mid, true);
    }
    if (!notice.isEmpty()) {
        double width = std::min(W - 460., QFontMetricsF(paint::font(14, 650)).horizontalAdvance(notice) + 48);
        R msg(anchor().x() - width / 2, local ? 146 : 89, width, 42);
        box(p, msg, deep, 11);
        text(p, msg, notice, 14, mint, 650, mid);
    }
    popup(p);
}
void Game::national(QPainter &p) {
    R all(0, 0, W, H);
    p.fillRect(all, Color(4, 17, 26, 150));
    hit(all, [this] { stats = false; });
    double x = W / 2 - 369, y = H / 2 - 300;
    R r(x, y, 738, 600);
    card(p, r, paper);
    hit(r);
    btn(p, {x + 680, y + 20, 37, 37}, "", [this] { stats = false; }, false, IClose);
    tag(p, {x + 25, y + 15, 560, 26},
        w.continental   ? "CONTINENTAL ACCOUNTS"
        : room.active() ? "SHARED NETWORK    /    ALL PLAYABLE AREAS"
                        : "NATIONAL ACCOUNTS    /    POLAND",
        teal);
    text(p, {x + 24, y + 43, 290, 45}, num(w.pop), 30, ink, 730);
    text(p, {x + 328, y + 48, 349, 32}, signedNum(w.change) + " residents this month", 14,
         w.change < 0 ? Color("#b75039") : teal, 650, right);
    R plot(x + 24, y + 98, 690, 112);
    box(p, plot, ink, 12);
    if (w.history.size() > 1) {
        auto [lo, hi] = std::minmax_element(w.history.begin(), w.history.end());
        Line l;
        for (size_t i = 0; i < w.history.size(); i++)
            l << P(plot.left() + 16 + (plot.width() - 32) * i / (w.history.size() - 1),
                   plot.bottom() - 17 - 55 * (w.history[i] - *lo) / std::max(1., *hi - *lo));
        p.setPen(QPen(mint, 2.5));
        p.setBrush(Qt::NoBrush);
        p.drawPolyline(l);
        tag(p, plot.adjusted(15, 9, -14, -77),
            QString("RESIDENTS   /   %1 MONTHS   /   %2 – %3")
                .arg(w.history.size() - 1)
                .arg(num(*lo))
                .arg(num(*hi)),
            mint);
    } else
        text(p, plot, "Run the simulation to see population history.", 14, white, 600, mid);
    double beds = 0, jobs = 0, access = 0, power = 0;
    for (auto &t : w.towns) {
        beds += t.homes;
        jobs += t.jobs;
        access += t.access * t.pop;
        power += t.services[0] * t.pop;
    }
    QStringList names = {"HOME CAPACITY", "JOBS", "NETWORK ACCESS", "POWER COVERAGE"};
    QStringList values = {compactNum(beds), compactNum(jobs), percent(access / std::max(1., w.pop)),
                          percent(power / std::max(1., w.pop))};
    for (int i = 0; i < 4; i++) {
        tag(p, {x + 25 + i * 173, y + 221, 167, 22}, names[i]);
        text(p, {x + 25 + i * 173, y + 244, 169, 30}, values[i], 19, ink, 680);
    }
    rule(p, x + 24, y + 289, 689);
    tag(p, {x + 24, y + 304, 218, 23}, "BUSIEST ROUTES");
    tag(p, {x + 271, y + 304, 118, 23}, "TRIPS / DAY");
    tag(p, {x + 419, y + 304, 108, 23}, "T / DAY");
    tag(p, {x + 538, y + 304, 153, 23}, "PEAK LOAD");
    vector<int> network;
    for (int i = 0; i < int(w.projects.size()); i++)
        if (route(w.projects[i].kind))
            network.push_back(i);
    std::stable_sort(network.begin(), network.end(), [&](int a, int b) {
        auto &lhs = w.projects[a];
        auto &rhs = w.projects[b];
        return lhs.people + 2 * lhs.freight > rhs.people + 2 * rhs.freight;
    });
    for (int k = 0; k < std::min(5, int(network.size())); k++) {
        int id = network[k];
        auto &link = w.projects[id];
        R b(x + 24, y + 332 + k * 40, 689, 38);
        box(p, b, b.contains(pointer) ? mint : Color("#e7ece5"), 7);
        icon(p, link.kind, b.topLeft() + P(21, 19), 18, teal);
        text(p, b.adjusted(42, 0, -453, 0), link.ref, 14, ink, 680);
        text(p, b.adjusted(247, 0, -328, 0), num(link.people), 13, ink);
        text(p, b.adjusted(395, 0, -198, 0), num(link.freight), 13, ink);
        double load = link.peak;
        meter(p, {x + 538, b.y() + 16, 95, 6}, load, load > 1 ? Color("#bd583a") : teal);
        text(p, b.adjusted(611, 0, -12, 0), percent(load), 12, ink, 650, right);
        hit(b, [this, id] {
            stats = false;
            compact = false;
            selectedProject = id;
            inspected.reset();
            invalidate();
        });
    }
    text(p, {x + 26, y + 550, 452, 28}, "Routes show peak demand. The top bar shows trips served.", 12, muted,
         580);
    btn(p, {x + 505, y + 544, 207, 40}, "Housing ledger", [this] { showHomes(true); }, true, Housing);
}

void Game::showBudget(int tier) {
    fiscalTier = tier;
    accounts = true;
    grantNotice.clear();
    invalidate();
}
void Game::viewJurisdiction() {
    accounts = false;
    tab = 2;
    selectedProject = -1;
    inspected.reset();
    compact = false;
    if (fiscalTier == State) {
        local = agents = false;
        if (w.continental)
            fitNation(w.towns[selected].nation);
        else
            country();
        return;
    }
    const auto &budget = w.budgets[accountId()];
    R extent;
    for (auto it = w.districts.areas.cbegin(); it != w.districts.areas.cend(); ++it)
        if (it.key().startsWith(budget.code))
            extent = extent.united(it->bounds);
    if (fiscalTier != Local)
        local = agents = false;
    if (room.active())
        for (auto it = w.foreign.cbegin(); it != w.foreign.cend(); ++it)
            if (w.jurisdiction(it.key())[fiscalTier] == accountId())
                extent = extent.united(it->bounds);
    if (w.continental && w.towns[selected].nation != "PL") {
        for (auto &town : w.towns)
            if (town.gov[fiscalTier] == accountId())
                extent = extent.united(R(town.pos - P(10000, 10000), QSizeF(20000, 20000)));
    }
    if (extent.isEmpty()) {
        pickSector(w.towns[selected].pos);
        return;
    }
    centre = extent.center();
    mpp = std::max({8., extent.width() / (W - 493), extent.height() / (H - 256)});
    invalidate();
}
void Game::budgetWindow(QPainter &p) {
    const R all(0, 0, W, H);
    p.fillRect(all, Color(4, 17, 26, 164));
    hit(all, [this] { accounts = false; });
    const double x = W / 2 - 419, y = H / 2 - 315;
    R r(x, y, 838, 630);
    card(p, r, paper);
    hit(r);
    const auto &town = w.towns[selected];
    const int id = accountId();
    auto &budget = w.budgets[id];
    tag(p, {x + 25, y + 15, 560, 21}, "PUBLIC FINANCE    /    " + town.name.toUpper(), teal);
    text(p, {x + 24, y + 36, 564, 39}, "Government budgets", 25, ink, 740);
    btn(p, {x + 614, y + 24, 148, 38}, "Show area", [this] { viewJurisdiction(); }, false, IMap);
    btn(p, {x + 775, y + 24, 38, 38}, "", [this] { accounts = false; }, false, IClose);
    for (int k = 0; k < 4; k++) {
        int tier = Local - k;
        const auto &b = w.budgets[town.gov[tier]];
        bool on = tier == fiscalTier;
        R cardBox(x + 24 + k * 199, y + 88, 192, 97);
        box(p, cardBox, on ? ink : cardBox.contains(pointer) ? Color("#dcece3") : Color("#e6ebe4"), 10);
        tag(p, cardBox.adjusted(12, 7, -8, -68), QString(tierName[tier]).toUpper(), on ? mint : muted);
        text(p, cardBox.adjusted(12, 29, -9, -41), b.name, 14, on ? white : ink, 650);
        text(p, cardBox.adjusted(12, 55, -9, -7), cashText(b.cash), 18,
             on ? (b.cash < 0 ? gold : mint) : (b.cash < 0 ? debt : ink), 720);
        hit(cardBox, [this, tier] { showBudget(tier); }, b.name);
    }
    const double l = x + 26, c = x + 439;
    tag(p, {l, y + 200, 376, 25}, "LAST MONTH   /   " + budget.name.toUpper(), teal);
    tag(p, {c, y + 200, 368, 25}, "POLICY    /    " + num(budget.residents) + " RESIDENTS", teal);
    auto row = [&](double yy, QString title, double amount) {
        text(p, {l, y + yy, 201, 27}, title, 14, muted, 530);
        text(p, {l + 191, y + yy, 180, 27}, cashText(amount, true), 14, amount < 0 ? debt : ink, 640, right);
    };
    row(235, "Recurring revenue", budget.revenue);
    row(267, "Public services", -budget.services);
    row(299, "Project upkeep", -budget.maintenance);
    row(331, "Construction & refunds", budget.lastCapital);
    row(363, "Net grants", budget.lastTransfers);
    rule(p, l, y + 398, 372);
    row(405, "Net balance change", budget.result());
    tag(p, {l, y + 449, 372, 20}, "THIS MONTH   /   ALREADY SETTLED");
    row(476, "Construction & refunds", budget.capital);
    row(506, "Net grants", budget.transfers);
    p.fillRect(R(x + 417, y + 205, 1, 331), line);
    auto adjust = [&](double yy, QString title, int value, Action minus, Action plus) {
        text(p, {c, y + yy, 185, 34}, title, 14, ink, 630);
        btn(p, {c + 197, y + yy, 37, 34}, "", minus, false, IMinus);
        text(p, {c + 235, y + yy, 97, 34}, num(value) + "%", 16, ink, 710, mid);
        btn(p, {c + 333, y + yy, 37, 34}, "", plus, false, IPlus);
    };
    auto levy = [this, id](int by) {
        auto &b = w.budgets[id];
        if (room.active()) {
            setPolicy("rate", id, clamp(b.rate + by, 0, maxRate[b.tier]));
            return;
        }
        b.rate = clamp(b.rate + by, 0, maxRate[b.tier]);
        w.assess();
        invalidate();
    };
    adjust(232, "Tax rate", budget.rate, [levy] { levy(-1); }, [levy] { levy(1); });
    text(p, {c, y + 269, 370, 26},
         QString("Combined rate in %1   ·   %2%").arg(town.name).arg(w.taxRate(town)), 13, muted, 520);
    text(p, {c, y + 305, 367, 24},
         QString("Service spending    ·    %1% of baseline").arg(std::array{80, 100, 125}[budget.spending]),
         14, ink, 660);
    for (int k = 0; k < 3; k++) {
        btn(
            p, {c + k * 125, y + 335, 120, 33}, QStringList{"Lean", "Standard", "Enhanced"}[k],
            [this, id, k] {
                if (room.active()) {
                    setPolicy("spend", id, k);
                    return;
                }
                w.budgets[id].spending = k;
                w.assess();
                invalidate();
            },
            k == budget.spending);
    }
    text(p, {c, y + 375, 374, 25},
         QStringList{"National services and quality of life", "Electricity and telecom coverage",
                     "County services and quality of life", "Water, sewage and heating coverage"}[fiscalTier],
         13, muted);
    rule(p, c, y + 411, 371);
    if (fiscalTier == State) {
        const int share = w.allocation(budget.code);
        auto set = [this, id, share](int direction) {
            int next = clamp(share + direction, 0, 100);
            if (room.active())
                setPolicy("plan", id, next);
            else
                w.setAllocation(w.budgets[id].code, next);
        };
        adjust(428, "Public allocation", share, [set] { set(-10); }, [set] { set(10); });
        text(p, {c, y + 471, 371, 25},
             QString("Market %1%    ·    Inputs %2    ·    %3 kt")
                 .arg(100 - share)
                 .arg(percent(w.costIndex))
                 .arg(num(w.materials)),
             13, muted, 620);
        double moved = w.netAbroad;
        if (w.continental) {
            moved = 0;
            for (auto &t : w.towns)
                if (t.gov[State] == id)
                    moved += t.crossMoves;
        }
        text(p, {c, y + 504, 371, 25},
             (w.continental ? QString("Net moves on routes   ") : QString("Net international migration   ")) +
                 signedNum(moved),
             13, muted);
    } else {
        const auto &parent = w.budgets[budget.parent];
        text(p, {c, y + 422, 372, 28}, "Grant from " + parent.name, 14, ink, 650);
        for (int k = 0; k < 4; k++) {
            int a = std::array{5, 25, 100, 500}[k];
            btn(p, {c + 94 * k, y + 457, 88, 34}, "zł " + num(a) + " m", [this, id, a] {
                if (room.active()) {
                    if (setPolicy("grant", id, a))
                        grantNotice = "Grant transferred";
                    return;
                }
                grantNotice =
                    w.grant(id, a) ? "Received zł " + num(a) + " m" : "Parent has insufficient funds";
                invalidate();
            });
        }
        text(p, {c, y + 501, 371, 28},
             grantNotice.isEmpty() ? "Available   " + cashText(parent.cash) : grantNotice, 13, teal, 610);
    }
    if (room.active() && !room.controls(id)) {
        R lock(c - 4, y + 223, 380, 315);
        box(p, lock, Color(245, 246, 239, 155));
        hit(lock);
        box(p, {c + 16, y + 332, 335, 50}, ink, 10);
        text(p, {c + 16, y + 332, 335, 50}, "Read only   /   Managed by another player", 13, mint, 650, mid);
    }
    if (room.guest() && room.controls(id)) {
        R lock(c, y + 418, 371, 117);
        box(p, lock, paper);
        hit(lock);
        text(p, lock, "The host allocates grants.", 14, muted, 620, mid);
    }
    box(p, {x + 24, y + 553, 790, 56}, Color("#e3ebe3"), 9);
    text(p, {l + 11, y + 557, 754, 24},
         room.active()
             ? QStringList{"Host · Motorways, international links and shared materials",
                           "Host · Regional rail, ferries and cross-county roads",
                           "Host · Roads linking municipalities within one county",
                           "City player · All local buildings, utilities and municipal streets"}[fiscalTier]
             : QStringList{"State · Motorways, starter corridors and routes crossing voivodeships",
                           "Region · Rail, ferries, power, telecom and roads across counties",
                           "County · Terminals and roads between municipalities in the same county",
                           "Local · Local streets, housing, business, parks, water, treatment and heat"}
                   [fiscalTier],
         13, ink, 660);
    const double predicted = w.forecast(id);
    text(p, {l + 11, y + 581, 397, 22}, "Next month’s operating balance    " + cashText(predicted, true), 13,
         predicted < 0 ? debt : teal, 690);
    text(p, {l + 410, y + 581, 357, 22},
         room.active()     ? "Shared clock   /   Controlled by host"
         : budget.cash < 0 ? "Deficit · service effectiveness reduced by 15%"
                           : "Time paused    /    Grants move existing funds",
         12, budget.cash < 0 ? debt : muted, 540, right);
}
