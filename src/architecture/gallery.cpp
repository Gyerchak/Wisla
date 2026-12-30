#include "buildings.hpp"
#include <QDir>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QImage>
#include <algorithm>
#include <cmath>
#include <iostream>

using P = QPointF;
using Line = QPolygonF;
Line rectangle(P center, double w, double h, double angle, double scale, double tilt = .61) {
    Line poly;
    for (auto v : Line{{-.5, -.5}, {.5, -.5}, {.5, .5}, {-.5, .5}, {-.5, -.5}})
        poly << center + P(v.x() * w * std::cos(angle) - v.y() * h * std::sin(angle),
                           tilt * (v.x() * w * std::sin(angle) + v.y() * h * std::cos(angle))) /
                             scale;
    return poly;
}

int main(int argc, char **argv) {
    QGuiApplication app(argc, argv);
    if (!QDir().mkpath("checks"))
        return 5;
    QImage image(1380, 900, QImage::Format_RGB32);
    image.fill(QColor("#c4c9b0"));
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    const char *names[] = {"Old town", "Modernist", "Brutalist", "Panel", "Glass", "New build"};
    for (int i = 0; i < 6; i++) {
        double scale = .13;
        int floors[] = {4, 6, 6, 9, 12, 6};
        int n = floors[i];
        P center(i % 3 * 460 + 208, i / 3 * 450 + 268);
        auto foot = rectangle(center, 30, 17, -.41, scale);
        double lift = n * 3.15 * .39 * 1.6 / scale;
        p.fillRect(QRectF(460 * (i % 3) + 4, 450 * (i / 3) + 4, 452, 442), QColor("#ccd2bd"));
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#dfdfce"));
        p.drawPolygon(rectangle(center, 35, 22, -.41, scale));
        architecture::shadow(p, foot, {}, lift);
        architecture::structure(p, foot, {}, n, i, lift, scale, false, i + 5);
        p.setPen(QColor("#213b44"));
        p.setFont(QFont("DejaVu Sans", 15, QFont::DemiBold));
        p.drawText(center + P(-145, 131), QString::fromLatin1(names[i]));
    }
    if (!image.save("checks/styles.png"))
        return 1;
    p.fillRect(image.rect(), Qt::white);
    auto foot = rectangle({560, 490}, 105, 85, .48, .2);
    auto hole = rectangle({560, 490}, 48, 43, .48, .2);
    architecture::shadow(p, foot, {hole}, 31);
    architecture::structure(p, foot, {hole}, 3, 5, 31, .2, false, 173);
    if (!image.save("checks/court.png"))
        return 1;
    if (image.pixelColor(560, 490) != Qt::white)
        return 2;
    auto before = image;
    p.fillRect(image.rect(), Qt::white);
    std::reverse(foot.begin(), foot.end());
    std::reverse(hole.begin(), hole.end());
    architecture::shadow(p, foot, {hole}, 31);
    architecture::structure(p, foot, {hole}, 3, 5, 31, .2, false, 173);
    if (image.pixelColor(560, 490) != Qt::white)
        return 3;
    int diff = 0;
    for (int y = 0; y < 900; y++)
        for (int x = 0; x < 1380; x++) {
            if (std::abs(qGreen(image.pixel(x, y)) - qGreen(before.pixel(x, y))) > 6)
                diff++;
        }
    if (diff > 1000)
        return 4;
    std::cout << "Different green pixels under reversed rings: " << diff << '\n';
    for (double scale : {.13, .39, 1.15, 3.8}) {
        p.fillRect(image.rect(), QColor("#ccd2bd"));
        for (int i = 0; i < 6; i++)
            for (int j = 0; j < 4; j++) {
                double zoom = std::max(.23, scale);
                auto ring = rectangle(P(130 + i * 220, 175 + j * 220), 28, 18, -.25 + j * .28, zoom);
                int n = 7 + j;
                double lift = n * 3.15 * .39 * 1.6 / zoom;
                architecture::shadow(p, ring, {}, lift, zoom > 1.6);
                architecture::structure(p, ring, {}, n, i, lift, zoom, zoom > 1.6, i * 8 + j);
            }
        if (!image.save("checks/zoom-" + QString::number(std::max(.23, scale)) + ".png"))
            return 6;
        QElapsedTimer clock;
        clock.start();
        int count = scale < .2 ? 18 : scale < .5 ? 356 : scale < 2 ? 1600 : 10000;
        for (int repeat = 0; repeat < 4; repeat++) {
            for (int i = 0; i < count; i++) {
                auto ring =
                    rectangle(P(130 + (i * 431) % 1120, 220 + (i * 317) % 620), 24, 14, i * .25, scale);
                int n = (i * 17) % 10 + 1;
                double lift = n * 3.15 * .39 * 1.6 / scale;
                architecture::shadow(p, ring, {}, lift, scale > 1.6);
                architecture::structure(p, ring, {}, n, i % 6, lift, scale, scale > 1.6, i);
            }
        }
        std::cout << "m/px " << scale << ": " << count << " structures and shadows in "
                  << clock.nsecsElapsed() / 4e6 << " ms\n";
    }
}
