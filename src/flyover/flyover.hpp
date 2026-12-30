#pragma once
#include <QDialog>
#include <QImage>
#include <QPolygonF>
#include <QTimer>
#include <functional>
#include <memory>
#include <vector>

namespace flyover {
struct Ground {
    double height = 0;
    int cover = 30;
};
struct Building {
    QPolygonF foot;
    std::vector<QPolygonF> holes;
    int levels = 2, style = 0;
};
struct Road {
    QPolygonF line;
    double width = 6;
    bool rail = false;
};
struct Vehicle {
    QPointF centre, direction;
    int kind = 0;
};
struct Scene {
    QString name;
    double radius = 1200;
    std::function<Ground(QPointF)> sample;
    std::vector<Building> buildings;
    std::vector<Road> roads;
    std::vector<Vehicle> vehicles;
};
struct Camera {
    QPointF target;
    double yaw = 24, pitch = 33, distance = 315, height = 13;
};
class Renderer {
  public:
    explicit Renderer(Scene scene);
    ~Renderer();
    QImage render(QSize size, Camera camera) const;
    double elevation(QPointF p) const;
    double eyeHeight(Camera) const;
    double radius() const;
    qsizetype triangles() const;

  private:
    struct Impl;
    std::unique_ptr<Impl> data;
};
class Flyover final : public QDialog {
  public:
    explicit Flyover(Scene scene, QWidget *parent = nullptr);
    Camera camera() const { return view; }

  protected:
    void paintEvent(QPaintEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;
    void wheelEvent(QWheelEvent *) override;

  private:
    QString name;
    Renderer renderer;
    Camera view;
    QPointF last;
    bool dragging = false, pan = false, panMode = false, showHelp = false;
    QImage frame;
    QTimer settle;
    void redraw();
    void moveTarget(double right, double forward);
    void action(int id);
};
} // namespace flyover
