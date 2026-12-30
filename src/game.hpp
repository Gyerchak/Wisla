#pragma once
#include "neighbourhood/store.hpp"
#include "session.hpp"
#include "territory/library.hpp"
#include "vectorcity/store.hpp"
#include "world.hpp"
#include <QtGui/QPainter>
#include <QtWidgets/QWidget>
#include <functional>
#include <map>
using R = QRectF;
using Color = QColor;
using Action = std::function<void()>;
struct Feature {
    Line foot;
    vector<Line> holes;
    int floors = 0, use = 0;
    QString osm;
    double width = 0;
    QString name;
    R bounds;
    int levels() const { return floors ? clamp(floors, 1, 80) : 2; }
    int style() const {
        int seed = int(bounds.x() + bounds.y());
        if (use == 105 && levels() >= 7)
            return 4;
        if (use == 101)
            return 2;
        if (levels() < 4 && seed % 3 == 0)
            return 0;
        return levels() >= 9 ? 3 : seed % 2 ? 1 : 5;
    }
};
struct CellStore {
    using Key = std::pair<int, int>;
    QFile source;
    std::map<Key, std::pair<qint64, qint64>> index;
    std::map<Key, vector<Feature>> cache;
    CellStore(QString path);
    vector<const Feature *> nearby(R box);
};
struct Structure {
    double begin, end;
    int kind;
};
struct TrafficPath {
    Line line;
    double length;
    int kind;
    double factor;
};
struct Traveller {
    int path;
    double travelled, speed;
    bool reverse, foot, truck;
    unsigned seed;
};
struct Hit {
    R rect;
    Action click;
    QString tip;
};
struct Game : QWidget {
    Terrain terrain;
    World w{terrain};
    Session room{w};
    qint64 seenRevision = 0;
    void initRoom();
    void lobby();
    void roomPanel();
    void backToMenu();
    void showMyCity();
    void roomBar(QPainter &);
    bool setPolicy(QString action, int id, int value);
    QString post(QJsonObject action);
    NeighbourhoodStore neighbourhood;
    VectorCity liveCity;
    territory::Library offline;
    void offlineAtlas();
    void toggleStreaming();
    void drawWater(QPainter &, const QTransform &);
    bool showWater = true;
    vector<Feature> streetCells, buildingCells;
    QHash<QString, QString> packPath;
    QHash<QString, R> countyBounds;
    void loadVisible(R box);
    void importNeighbourhood();
    void fetchProvince(bool fromAtlas = false);
    void switchMap(bool extended);
    void showAtlas();
    void showTrade();
    void showRoute();
    void showServices();
    void showCity3D();
    std::pair<vector<const Feature *>, vector<const Feature *>> loadGeometry(R, double);
    void routeTools(QPainter &, P origin);
    void drawOrders(QPainter &);
    int pattern = 0;
    double spacing = 32, serviceClock = 0;
    bool showFleet = true;
    void fitNation(QString code);
    void pickSector(P where);
    void showSector();
    void drawBorders(QPainter &, const QTransform &);
    void atlasLabels(QPainter &, vector<R> &);
    void geographicTools(QPainter &);
    void chooseSite(int);
    int sectorKm = 500;
    int site = -1;
    bool showSectorFrame = false;
    vector<std::pair<R, int>> siteLabels;
    double eastScale() const;
    mutable double lastMpp = -1, lastScale = 1;
    mutable P scaleAt{};
    CellStore buildings{"buildings"}, streets{"streets"};
    QHash<QString, vector<Structure>> structures;
    std::map<QString, std::unique_ptr<CellStore>> extraBuildings, extraStreets;
#if defined(WISLA_TESTS) && defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID) && QT_CONFIG(process)
#define WISLA_COUNTY_IMPORT
    QProcess importer;
#endif
    void openSearch();
    QString importing, progress;
    bool installPrompt = false, stats = false, rows = false;
    vector<std::pair<Line, const Feature *>> lots;
    std::optional<Feature> inspected;
    int firstMatch = -1;
    Line rowSites(P end) const;
    void national(QPainter &);
    bool ledger = false, ledgerNational = false;
    int ledgerBin = 0, ledgerUnit = 0, floors = 0;
    void housingLedger(QPainter &);
    void showHomes(bool country = false) {
        ledger = true;
        ledgerNational = country;
        ledgerBin = ledgerUnit = 0;
        update();
    }
    bool accounts = false;
    int fiscalTier = State;
    QString grantNotice;
    void budgetWindow(QPainter &);
    void showBudget(int tier);
    void viewJurisdiction();
    int accountId() const { return w.towns[selected].gov[fiscalTier]; }
    void readExtras();
    void importCounty();
    void localRoute(QPainter &, const Project &, const Line &, double, bool);
    QElapsedTimer clock;
    QTimer pulse;
    QImage background;
    bool dirty = true, setup = true, local = false, agents = false, showRoutes = true, showNames = true,
         showRegions = false;
    bool tilted = true, pan = false, drag = false, pressed = false, search = false, compact = false,
         confirm = false;
    bool snap = true, curve = false, chain = false, low = false, help = false;
    int selected = 0, selectedProject = -1, tool = Inspect, category = 0, tab = 0, scale = 1, style = 0;
    int layer = 0, speed = 0, carry = 0, moving = -1, visibleCount = 0, vehicleCount = 0;
    int priorSpeed = 1;
    qint64 last = 0, until = 0;
    double mpp = 1050, ui = 1, W = 1280, H = 780, simTime = 0;
    P centre = {516000, 454000}, pointer = {-200, -200}, pressAt, prior, custom;
    bool customSite = false;
    QString notice, query;
    Line draft;
    vector<Hit> hits;
    vector<TrafficPath> paths;
    vector<Traveller> travellers;
    using Junction = std::tuple<int, int, int>;
    std::map<Junction, vector<std::pair<int, bool>>> junctions;
    Junction junction(P at, int mode) const;
    double trafficClock = 0;
    void createTraffic();
    vector<std::pair<R, int>> labels;
    QString savePath = "saves/poland.json";
    Game();
    void dimensions();
    void country();
    void focus(int i, bool close);
    void start(bool existing);
    void resume();
    void save();
    void toggleLocal();
    void chooseTool(int k);
    void chooseSpeed(int s);
    void zoom(P mouse, double factor);
    void inform(QString s);
    void invalidate() {
        dirty = true;
        update();
    }
    double tilt() const { return tilted ? 1. - .39 * clamp((8. - mpp) / 6., 0., 1.) : 1.; }
    P anchor() const { return {W * .5 + (compact ? 0 : 161), H * .5 + (setup ? 25 : 0)}; }
    P screen(P p) const {
        return anchor() + P((p.x() - centre.x()) * eastScale(), (centre.y() - p.y()) * tilt()) / mpp;
    }
    P world(P p) const {
        return centre + P((p.x() - anchor().x()) / eastScale(), (anchor().y() - p.y()) / tilt()) * mpp;
    }
    R bounds() const { return R(world({0, H}), world({W, 0})).normalized(); }
    P snapped(P p) const;
    int pick(P p, bool ownedOnly = false) const;
    void mapClick(P p);
    void finish();
    Project preview(bool ghost) const;
    void tick();
    void runTest();
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    void closeEvent(QCloseEvent *) override;
    void drawMap(QPainter &);
    void drawStructures(QPainter &);
    void drawTraffic(QPainter &);
    void drawLabels(QPainter &);
    void overlay(QPainter &);
    void hud(QPainter &);
    void intro(QPainter &);
    void panel(QPainter &);
    void toolbox(QPainter &);
    void viewTools(QPainter &);
    void popup(QPainter &);
    void hit(R r, Action a = {}, QString tip = {}) { hits.push_back({r, a, tip}); }
    Hit *hovered();
    void btn(QPainter &, R, QString, Action, bool active = false, int icon = -1, QString tip = {});
};
enum Icon {
    IHome = Count,
    IMap,
    IPlus,
    IMinus,
    ITarget,
    ISearch,
    IPlay,
    IPause,
    ILayers,
    ISave,
    IEye,
    IPeople,
    IChart,
    IHelp,
    IClose,
    ICheck,
    IBank,
    IMarker,
    IBack,
    ISun,
    ITilt,
    IFast,
    IReturn,
    INext,
    IEmpty,
    ISliders
};
namespace paint {
inline const Color ink("#122733"), deep("#0b1c28"), paper("#f5f6ef"), muted("#62737a"), gold("#ffce69"),
    mint("#a3e6ca"), teal("#147564"), white("#ffffff"), dim("#a2b8bf"), line("#dce3db"), road("#ffba50"),
    rail("#78e9f1");
QFont font(int size, int weight = 500, bool mono = false);
void text(QPainter &, R, QString, int, Color, int weight = 500, int align = Qt::AlignLeft | Qt::AlignVCenter,
          bool mono = false);
void box(QPainter &, R, Color, double r = 8, Color stroke = Qt::transparent);
void card(QPainter &, R, Color);
void icon(QPainter &, int, P, double, Color);
QString num(double n);
QString compactNum(double n);
QString signedNum(double n);
QString km(double m);
} // namespace paint
