#include "flyover.hpp"
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>
#include <array>
#include <cmath>
#include <iostream>

using namespace flyover;
using P = QPointF;
using Line = QPolygonF;
Line rectangle(P p, double w, double h) {
    return {p + P(-w, -h), p + P(w, -h), p + P(w, h), p + P(-w, h), p + P(-w, -h)};
}
Scene district() {
    Scene scene;
    scene.name = "Rzeczne · design study";
    scene.radius = 980;
    scene.sample = [](P p) {
        double x = p.x(), y = p.y(), r = x - 250 - std::sin(y / 165) * 50;
        int code = std::abs(r) < 39                              ? 80
                   : std::abs(r) < 76                            ? 10
                   : (y > 590 || y < -385 || x < -420)           ? 10
                   : (x < -110 && x > -197 && y > 95 && y < 350) ? 10
                                                                 : 50;
        double height = std::abs(r) < 39 ? 104.
                                         : 107.5 + std::sin(x * .01) * 1.5 + std::cos(y * .015) * 1.2 +
                                               std::max(0., y - 380) * .13;
        return Ground{height, code};
    };
    for (int y = -400; y < 830; y += 86)
        scene.roads.push_back({{{-720., double(y)}, {930., double(y)}}, y == 30 ? 14. : 6., false});
    for (int x = -625; x < 780; x += 100)
        scene.roads.push_back({{{double(x), -600.}, {double(x), 900.}}, x == -25 ? 13. : 7., false});
    for (int x = -625; x < 780; x += 100)
        for (int y = -400; y < 750; y += 86) {
            if (std::abs(x - 200 - 50 * std::sin(y / 165.)) < 95)
                continue;
            if (x == -225 && y > 45 && y < 360)
                continue;
            if (x == -125 && y == -56) {
                scene.buildings.push_back(
                    {rectangle({x + 50., y + 43.}, 35, 30), {rectangle({x + 50., y + 43.}, 22, 16)}, 6, 5});
                continue;
            }
            for (int i = 0; i < 2; i++)
                for (int j = 0; j < 2; j++) {
                    P p(x + 30. + i * 41, y + 24. + j * 38);
                    int hash = std::abs(x / 100 * 239 + y / 86 * 179 + j * 11 + i * 23);
                    int style = hash % 6;
                    int levels = style == 4 ? 11 + hash % 12 : style == 0 ? 3 + hash % 2 : 4 + hash % 5;
                    if (y < -30 && y >= -230) {
                        style = 0;
                        levels = 3;
                    }
                    scene.buildings.push_back({rectangle(p, 13 + hash % 4, 9 + hash % 5), {}, levels, style});
                }
        }
    scene.roads.push_back({{{-650., -630.}, {280., -250.}, {400., 370.}, {520., 860.}}, 4, true});
    // Explicit traffic fixtures. The game passes only traffic from the session.
    scene.vehicles = {{{-22, 53}, {0, 1}, 1},
                      {{-22, 82}, {0, 1}, 0},
                      {{-16, 104}, {0, 1}, 3},
                      {{-650, -630}, {930, 380}, 2}};
    return scene;
}
int main(int argc, char **argv) {
    QApplication app(argc, argv);
    QDir().mkpath("checks");
    QElapsedTimer clock;
    clock.start();
    Renderer render(district());
    std::cout << "Triangles " << render.triangles() << ", mesh " << clock.restart() << "ms\n";
    Camera c;
    for (int i = 0; i < 5; i++) {
        c.yaw = 24. + i * 62;
        c.pitch = std::array{33., 13., 50., 78., 8.}[i];
        c.distance = std::array{315., 360., 134., 770., 100.}[i];
        c.height = i == 4 ? 28 : 13;
        clock.restart();
        auto image = render.render({1260, 790}, c);
        std::cout << "Frame " << i << " " << clock.elapsed() << " ms\n";
        if (!image.save("checks/view" + QString::number(i) + ".png"))
            return 1;
    }
    clock.restart();
    for (int i = 0; i < 10; i++) {
        c.yaw = i * 18;
        c.pitch = 31;
        c.distance = 315;
        render.render({680, 418}, c);
    }
    std::cout << "Mean moving-frame ms " << clock.elapsed() / 10. << '\n';
    // A vertical inspection isolates roof coverage and a courtyard. A shorter
    // building must disappear beneath a taller one even in reverse input order.
    {
        Scene test;
        test.radius = 180;
        test.sample = [](P) { return Ground{160, 50}; };
        Building tall{rectangle({0, 0}, 30, 20), {rectangle({0, 0}, 7, 7)}, 4, 4};
        Building shortFront{rectangle({16, 0}, 9, 10), {}, 2, 0};
        test.buildings = {tall, shortFront};
        Camera overhead{{}, 0, 90, 90, 10};
        auto left = Renderer(test).render({800, 700}, overhead);
        std::reverse(test.buildings.begin(), test.buildings.end());
        auto right = Renderer(test).render({800, 700}, overhead);
        if (left.pixel(542, 350) != right.pixel(542, 350))
            return 6;
        test.buildings.back().holes.clear();
        auto filled = Renderer(test).render({800, 700}, overhead);
        if (left.pixel(400, 350) == filled.pixel(400, 350))
            return 7;
        test.buildings.clear();
        test.vehicles.push_back({{0, 0}, {1, 0}, 1});
        auto withTruck = Renderer(test).render({800, 700}, overhead);
        test.vehicles.clear();
        auto empty = Renderer(test).render({800, 700}, overhead);
        if (withTruck.pixel(400, 350) == empty.pixel(400, 350))
            return 8;
        test.roads.push_back({{{-100000, 0}, {100000, 0}}, 7., false});
        auto crossing = Renderer(test).render({800, 700}, overhead);
        if (crossing.pixel(400, 355) == empty.pixel(400, 355))
            return 12;
    }
    Flyover view(district());
    view.resize(1240, 780);
    auto press = [&](int k) {
        QKeyEvent event(QEvent::KeyPress, k, {});
        QApplication::sendEvent(&view, &event);
    };
    press(Qt::Key_Plus);
    press(Qt::Key_Up);
    press(Qt::Key_Left);
    press(Qt::Key_E);
    press(Qt::Key_W);
    auto state = view.camera();
    if (state.pitch != 37 || state.distance >= 315 || state.yaw != 19 || state.height != 18 ||
        state.target.isNull())
        return 2;
    press(Qt::Key_Home);
    if (!view.camera().target.isNull())
        return 3;
    auto mouse = [&](QEvent::Type type, QPointF pt, Qt::MouseButton button) {
        QMouseEvent e(type, pt, pt, pt, button, Qt::MouseButtons(button), Qt::NoModifier);
        QApplication::sendEvent(&view, &e);
    };
    mouse(QEvent::MouseButtonPress, {530, 340}, Qt::LeftButton);
    mouse(QEvent::MouseMove, {600, 370}, Qt::LeftButton);
    mouse(QEvent::MouseButtonRelease, {600, 370}, Qt::LeftButton);
    if (view.camera().yaw == 24 || view.camera().pitch == 33)
        return 9;
    mouse(QEvent::MouseButtonPress, {500, 330}, Qt::RightButton);
    mouse(QEvent::MouseMove, {530, 355}, Qt::RightButton);
    mouse(QEvent::MouseButtonRelease, {530, 355}, Qt::RightButton);
    if (view.camera().target.isNull())
        return 10;
    QWheelEvent wheel({500, 330}, {500, 330}, {}, {0, 120}, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase,
                      false);
    QApplication::sendEvent(&view, &wheel);
    if (view.camera().distance >= 315)
        return 11;
    press(Qt::Key_Home);
    QEventLoop settled;
    QTimer::singleShot(190, &settled, &QEventLoop::quit);
    settled.exec();
    if (!view.grab().save("checks/default.png"))
        return 4;
    press(Qt::Key_Escape);
    if (view.result() != QDialog::Accepted)
        return 5;
    std::cout << "Camera tests passed.\n";
}
