#pragma once
#include <QJsonObject>
#include <QMap>
#include <QString>
#include <vector>

struct World;

class SupplyChain {
  public:
    enum Order { Balanced, FoodFirst, ConstructionFirst, ExportSurplus };
    struct Country {
        // Quantities in tonnes, construction output in kt, margins in millions of zł.
        int order = Balanced;
        double food = 0, timber = 0, goods = 0;
        double foodMade = 0, timberMade = 0, goodsMade = 0;
        double foodNeed = 0, goodsNeed = 0, foodFilled = 1, goodsFilled = 1;
        double imports = 0, exports = 0, rail = 0, road = 0, ship = 0;
        double margin = 0, materialsKt = 0, price = 1;
    };
    struct Depot {
        double food = 0, timber = 0, goods = 0, shortage = 0;
    };

    QMap<QString, Country> countries;
    double materialsKt = 0;
    void reset();
    void advance(const World &world);
    bool setOrder(const QString &country, int order);
    double dividend(const World &world, int budgetId) const;
    double penalty(const QString &country, int townIndex = -1) const;
    const Depot *depot(int townIndex) const;
    QJsonObject state() const;
    bool restore(const QJsonObject &data, int maxTowns = 100000);

  private:
    // The host never reorders or deletes towns. New settlements append an empty warehouse.
    std::vector<Depot> stores;
};
