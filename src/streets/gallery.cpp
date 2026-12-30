#include "streets.hpp"
#include <QDir>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <algorithm>
#include <iostream>
using P = QPointF;
using S = streets::Segment;
using std::vector;
namespace {
const QColor grass("#8caa7c");
vector<S> district(double mpp) {
    vector<S> roads = {{{{-210, 0}, {-58, 0}, {0, 0}, {59, 0}, {178, 0}}, 13.8, "Aleje Jerozolimskie", 1},
                       {{{0, -65}, {0, 0}, {0, 72}}, 7, "Marszałkowska", 0},
                       {{{59, -76}, {59, 0}, {59, 35}, {59, 96}}, 12, "Królewska", 1},
                       {{{-58, 0}, {-48, -37}, {-52, -91}}, 6, "Miodowa", 0},
                       {{{-139, 35}, {0, 35}, {59, 35}, {250, 35}}, 10, "Świętokrzyska", 0},
                       {{{-109, -33}, {0, -33}, {41, -36}}, 2, "", 3},
                       {{{-52, 14}, {-33, 19}, {-14, 15}}, 2, "", 3}};
    for (auto &r : roads)
        for (auto &pt : r.screen)
            pt = P(690, 420) + pt / mpp;
    return roads;
}
void base(QPainter &p, const vector<S> &roads, double mpp) {
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(p.viewport(), grass);
    for (int pass = 0; pass < 2; pass++)
        for (auto &seg : roads) {
            p.setPen(QPen(QColor(pass ? "#747b78" : "#c9c7b5"), (seg.width + (pass ? 0 : 2)) / mpp,
                          Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawPolyline(seg.screen);
            if (pass && seg.type != 3 && seg.width / mpp > 6) {
                p.setPen(QPen(QColor(235, 232, 205, 158), .65, Qt::DashLine));
                p.drawPolyline(seg.screen);
            }
        }
}
} // namespace
int main(int argc, char **argv) {
    QGuiApplication app(argc, argv);
    if (!QDir().mkpath("checks"))
        return 1;
    for (double mpp : {.13, .30, .68, 1.3}) {
        auto roads = district(mpp);
        QImage plain(1380, 840, QImage::Format_RGB32);
        {
            QPainter p(&plain);
            base(p, roads, mpp);
        }
        auto render = [&](QString cc, bool light = false) {
            QImage image = plain.copy();
            QPainter p(&image);
            p.setRenderHint(QPainter::Antialiasing);
            streets::detail(p, roads, mpp, light, cc);
            p.end();
            return image;
        };
        auto image = render("PL");
        if (image == plain || image != render("PL") || plain != render("PL", true))
            return 2;
        if (mpp < .32 && image == render("GB"))
            return 3;
        int changed = 0, spill = 0;
        for (int y = 0; y < plain.height(); ++y)
            for (int x = 0; x < plain.width(); ++x)
                if (image.pixel(x, y) != plain.pixel(x, y)) {
                    ++changed;
                    if (plain.pixel(x, y) == grass.rgb())
                        ++spill;
                }
        std::cout << mpp << " m/px: " << changed << " updated pixels, " << spill << " grass pixels\n";
        if (spill > 0)
            return 4;
        // Whole-pixel pan should preserve inferred junctions, signs and parking.
        auto shifted = roads;
        for (auto &seg : shifted)
            seg.screen.translate(37, 21);
        auto layer = [&](const auto &links) {
            QImage target(plain.size(), QImage::Format_RGB32);
            target.fill(QColor("#747b78"));
            QPainter p(&target);
            p.setRenderHint(QPainter::Antialiasing);
            streets::detail(p, links, mpp, false, "PL");
            p.end();
            return target;
        };
        auto original = layer(roads), moved = layer(shifted);
        int differences = 0;
        for (int y = 75; y < 740; ++y)
            for (int x = 100; x < 1270; ++x) {
                auto a = original.pixel(x, y), b = moved.pixel(x + 37, y + 21);
                if (std::abs(qGreen(a) - qGreen(b)) > 5 || std::abs(qRed(a) - qRed(b)) > 5)
                    ++differences;
            }
        std::cout << "Different pan pixels: " << differences << '\n';
        if (differences > 32)
            return 8;
        if (mpp < .3) {
            QPainter p(&image);
            p.fillRect(QRect(715, 345, 87, 38), QColor("#d19972"));
            p.end();
            if (image.pixel(750, 367) != QColor("#d19972").rgb())
                return 5;
        }
        if (!image.save("checks/junction-" + QString::number(mpp) + ".png"))
            return 6;
    }
    // Overlapping bridge geometry without a shared node must not get zebras.
    vector<S> roads = {{{{0, 180}, {370, 180}}, 7, "", 0}, {{{180, 0}, {180, 365}}, 7, "", 0}};
    QImage plain(370, 365, QImage::Format_RGB32);
    {
        QPainter p(&plain);
        base(p, roads, .15);
    }
    QImage image = plain.copy();
    {
        QPainter p(&image);
        streets::detail(p, roads, .15, false, "PL");
    }
    for (int x = 215; x < 228; x++)
        for (int y = 164; y < 194; y++)
            if (image.pixel(x, y) != plain.pixel(x, y))
                return 7;
    for (double mpp : {.15, .38, 1.15}) {
        QImage screen(1380, 840, QImage::Format_RGB32);
        screen.fill(grass);
        QPainter p(&screen);
        p.setRenderHint(QPainter::Antialiasing);
        int sx = int((screen.width() + 60) * mpp / 52.), sy = int((screen.height() + 60) * mpp / 52.);
        vector<S> dense;
        for (int y = 0; y <= sy; ++y)
            for (int x = 0; x <= sx; ++x) {
                P start(x * 52. / mpp, y * 52. / mpp);
                dense.push_back({{start, start + P(52. / mpp, 0)}, 10, "", 1});
                dense.push_back({{start, start + P(0, 52. / mpp)}, 7, "", 0});
            }
        QElapsedTimer clock;
        clock.start();
        for (int i = 0; i < 8; i++)
            streets::detail(p, dense, mpp, false, "PL");
        std::cout << mpp << " m/px: " << dense.size() << " segments, mean " << clock.nsecsElapsed() / 8e6
                  << "ms\n";
    }
    return 0;
}
