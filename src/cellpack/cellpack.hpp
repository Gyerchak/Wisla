#pragma once

#include "../neighbourhood/store.hpp"

#include <memory>

namespace cellpack {

struct Record {
    quint64 id;
    bool building;
    GeoFeature feature;
};

class Writer {
  public:
    explicit Writer(QString path);
    ~Writer();
    void add(const Record &record);
    void finish(std::function<void(int)> report = {});

  private:
    struct State;
    std::unique_ptr<State> state;
};

class Reader {
  public:
    explicit Reader(QString path);
    ~Reader();
    std::vector<Record> query(QRectF window, bool buildings);
    qint64 count(bool buildings) const;

  private:
    struct State;
    std::unique_ptr<State> state;
};

} // namespace cellpack
