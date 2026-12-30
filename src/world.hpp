#pragma once
#include "atlas.hpp"
#include "housing.hpp"
#include "supply/chain.hpp"
#include <QtCore>
#include <QtGui/QImage>
#include <QtGui/QPainterPath>
#include <QtGui/QPolygonF>
#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <vector>
using P = QPointF;
using Line = QPolygonF;
using std::clamp;
using std::vector;
inline double dist(P a, P b) {
    return std::hypot(a.x() - b.x(), a.y() - b.y());
}
inline double length(const Line &line) {
    double s = 0;
    for (int i = 1; i < line.size(); i++)
        s += dist(line[i - 1], line[i]);
    return s;
}
inline P project(P p, P a, P b) {
    P v = b - a;
    return a + v * clamp(P::dotProduct(p - a, v) / std::max(1e-10, P::dotProduct(v, v)), 0., 1.);
}
inline QJsonArray pairJson(P p) {
    return {p.x(), p.y()};
}
inline Line geometry(QJsonArray arr) {
    Line l;
    l.reserve(arr.size());
    for (auto v : arr) {
        auto a = v.toArray();
        l << P(a[0].toDouble(), a[1].toDouble());
    }
    return l;
}
QJsonDocument readJson(QString file);
struct Raster {
    QFile file;
    const uchar *ptr = nullptr;
    void open(QString path, qint64 bytes);
};
struct Land {
    int z = 0;
    int type = 0;
    double tree = 0, crop = 0, built = 0, water = 0, grass = 0, marsh = 0;
};
struct Terrain {
    Raster height, cover, overview[3], globalDEM, globalCover, cityDEM;
    vector<QRectF> reliefWindows;
    QHash<int, vector<int>> reliefCells;
    QByteArray cityCover;
    int cityHeight(P lonLat, int fallback, int *coverClass = nullptr) const;
    QPainterPath border, regions, outline;
    static constexpr int n = 25600;
    static constexpr double west = 90400, north = 909600;
    Terrain();
    Land land(P p, int step = 1) const;
    bool inside(P p) const;
    bool buildable(P p) const;
    QImage render(QSize size, P origin, double mpp, double tilt, int layer, bool settled,
                  bool continental = false, double eastScale = 1) const;
};
enum Kind {
    Inspect,
    Road,
    Rail,
    Ship,
    Housing,
    Office,
    Mill,
    Farm,
    Power,
    Pump,
    Sewage,
    Heat,
    Signal,
    Station,
    Park,
    Move,
    Erase,
    Count
};
struct Item {
    const char *name;
    double price;
    const char *help;
};
inline constexpr Item items[] = {{"Inspect", 0, "Select a place or a route"},
                                 {"Road", 8, "Draw roads with shared junctions"},
                                 {"Rail", 22, "Passenger and freight tracks"},
                                 {"Ferry", 1.2, "Water service between ports"},
                                 {"Homes", 3, "Housing capacity and rent relief"},
                                 {"Offices", 5, "Service jobs and revenue"},
                                 {"Industry", 9, "Jobs, freight and materials"},
                                 {"Farm", 2, "Harvest depends on mapped cropland"},
                                 {"Power", 36, "Generate electricity"},
                                 {"Water", 8, "Pump water from the local catchment"},
                                 {"Treatment", 12, "Treat sewage and protect water"},
                                 {"Heating", 14, "District heating plant"},
                                 {"Telecom", 6, "Broadband and radio coverage"},
                                 {"Terminal", 18, "Transfer passengers and freight"},
                                 {"Park", 1.6, "Recreation and cleaner air"},
                                 {"Move", 0, "Relocate your own buildings"},
                                 {"Remove", 0, "Remove a player project for a 25% refund"}};
inline bool route(int k) {
    return k >= Road && k <= Ship;
}
enum Tier { State, Region, County, Local };
using Jurisdiction = std::array<int, 4>;
inline constexpr int maxRate[] = {20, 6, 6, 8};
inline constexpr const char *tierName[] = {"State", "Region", "County", "Local"};
struct Budget {
    QString code, name;
    int tier = State, parent = -1, rate = 0, spending = 1;
    double cash = 0, revenue = 0, services = 0, maintenance = 0;
    // Signed one-off flows settle immediately. Separate them from the operating result.
    double capital = 0, transfers = 0, lastCapital = 0, lastTransfers = 0, residents = 0;
    double operating() const { return revenue - services - maintenance; }
    double result() const { return operating() + lastCapital + lastTransfers; }
    double effectiveness() const { return std::array{.82, 1., 1.12}[spending] * (cash < 0 ? .85 : 1.); }
};
struct Area {
    QString name, county;
    QPainterPath boundary;
    QRectF bounds;
};
struct DistrictMap {
    QMap<QString, Area> areas;
    QHash<int, QStringList> index;
    DistrictMap();
    QString codeAt(P p) const;
};
struct UtilityState {
    std::array<double, 5> demand{}, produced{}, sent{}, received{};
    std::array<double, 4> plants{};
    double generation = 0, temperature = 0, wind = 0, rain = 0, radiation = 0;
};
struct Conduit {
    int project, a, b;
    double km;
    std::array<double, 5> flows{};
};
double utilityInstall(int mask, double metres);
struct Town {
    UtilityState utility;
    Jurisdiction gov{};
    QString name, province, code;
    QString nation = "PL";
    double coreResidents = 0, crossMoves = 0, imports = 0, shipments = 0;
    P pos;
    bool rural = false;
    double workforce = 1, delivery = 1;
    double base = 0, natural = 0, inflow = 0, outflow = 0, foreign = 0;
    double pop = 0, privateHomes = 0, privateJobs = 0, stock = 1, quality = 1;
    double rent = 1, wage = 1;
    double residentialArea = 0, workArea = 0;
    int structures = 0;
    housing::Stock baseHomes, publicHomes, stockHomes;
    housing::Occupancy occupancy;
    double dwellingFactor = 1;
    bool surveyed = false, statistical = false;
    double homes = 0, jobs = 0, access = 0, activity = 0, appeal = 0, migration = 0, change = 0, exported = 0;
    double crop = 0, trees = 0, river = 0, grade = 0;
    int downstream = -1;
    std::array<double, Count> units{};
    std::array<double, 5> services{};
};
struct Project {
    int kind = Road, scale = 1, style = 0, owner = -1;
    double cost = 0, people = 0, freight = 0, capacity = 0;
    bool original = false, municipal = false;
    double served = 1, peak = 0;
    int service = 1, payer = 0;
    int utilities = 0;
    int departures = 0, priority = 0, speedLimit = 0, firstDeparture = 360;
    QSet<int> skip;
    int cruise() const;
    int frequency() const;
    double intensity() const;
    double income = 0, passengerKm = 0, tonneKm = 0;
    housing::Counts unitStart{};
    int floors = 0;
    int storeys() const { return floors ? floors : housing::defaultFloors(scale); }
    QString ref;
    Line line;
};
struct Edge {
    int a, b, project;
    double km, load = 0, tons = 0;
    int boarding = -1;
};
struct Movement {
    int from, to;
    double trips, goods;
    int mode = Road;
};
struct FlowGraph {
    vector<Movement> connections;
    static vector<std::pair<double, int>> stops(const vector<Town> &, const Project &);
    vector<P> nodes;
    vector<Edge> edges;
    vector<vector<int>> adj;
    void build(const vector<Town> &towns, const vector<Project> &list);
    void flow(vector<Town> &towns, vector<Project> &list);

    // Each origin retains a shortest-path tree, sharing common paths between
    // destinations. Cache only the geometry and travel times, never the loads.
    struct LinkTime {
        double ride, wait;
        int kind;
        bool operator==(const LinkTime &) const = default;
    };
    struct Step {
        int parent, edge;
    };
    struct Destination {
        int id, branch;
        double reach;
        int mode;
    };
    struct Routes {
        int origin;
        vector<Step> tree;
        vector<Destination> stops;
    };
    vector<Routes> routes;
    vector<LinkTime> schedule;
    vector<unsigned char> demandClass;
    void itineraries(const vector<Town> &towns, const vector<Project> &list);
};
struct World {
    const Terrain &map;
    vector<Town> towns;
    vector<Project> projects;
    FlowGraph graph;
    SupplyChain supply;
    vector<Conduit> distribution;
    void buildConduits();
    void utilities();
    bool settled = true, shared = false, replica = false, continental = false;
    const geo::Atlas *atlas = nullptr;
    QHash<QString, int> districtByCode;
    QHash<QString, int> capitals;
    QString countryCode(P p) const;
    QString countryName(QString code) const;
    int nearCity(P p) const;
    static constexpr int basePoland = 3203;
    int fixedTowns = 3203;
    QMap<QString, Area> foreign;
    QString municipalCode(P p) const;
    bool playable(P p) const;
    bool dryLand(P p) const;
    bool international(const Project &p) const;
    bool restore(const QJsonObject &data, bool fromNetwork = false);
    int districtFor(int localId) const;
    int home = 0, month = 0, plan = 50;
    QJsonObject nationalPlans;
    int allocation(const QString &cc) const {
        return continental ? nationalPlans.value(cc).toInt(plan) : plan;
    }
    int projectAllocation(const Project &p) const;
    bool setAllocation(const QString &cc, int percent);
    DistrictMap districts;
    vector<Budget> budgets;
    QHash<QString, int> budgetIndex;
    void initBudgets();
    void initHousing();
    Jurisdiction jurisdiction(QString code) const;
    Jurisdiction location(P p) const;
    int payerFor(const Project &p) const;
    int ownerAt(P p);
    int taxRate(const Town &t) const;
    void collect(const Town &t);
    double forecast(int id) const;
    void settleBudgets();
    bool grant(int recipient, double amount);
    QJsonObject finances() const;
    bool validFinances(const QJsonObject &data, int projectCount) const;
    void restoreFinances(const QJsonObject &data);
    double costIndex = 1;
    double materials = 500, pop = 0, change = 0, cargo = 0, passengers = 0, netAbroad = 0, invest = 0;
    vector<double> history;
    explicit World(const Terrain &m) : map(m) { reset(true); }
    void reset(bool existing, bool network = false, bool client = false, bool expanded = false);
    int nearest(P pos, double limit = 1e9) const;
    int found(P pos);
    int find(QString name) const;
    void rebuild(bool topology = true);
    void assess();
    void tick();
    double cost(const Project &p) const;
    QString build(Project p, bool batch = false);
    bool erase(int i);
    bool move(int i, P pos);
    QString configure(int index, const QJsonObject &changes);
    double upgradeCost(int index, int tier) const;
    QJsonObject state() const;
    bool save(QString path) const;
    bool load(QString path);
};
