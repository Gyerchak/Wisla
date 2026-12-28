#pragma once
#include "world.hpp"

// This instance belongs to a player. It consumes read-only municipal snapshots.
struct CitySimulation {
    int month = -1;
    double workforce = 1, delivery = 1, commuteMinutes = 0, backlog = 0;
    QString area;
    void reset();
    bool advance(const World &world, int localBudgetId);
    QJsonObject state() const;
    bool restore(const QJsonObject &data);

  private:
    QJsonArray history;
};
