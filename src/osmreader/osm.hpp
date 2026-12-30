#pragma once

#include <QIODevice>
#include <QString>
#include <functional>
#include <vector>

namespace osm {

struct Node {
    qint64 id;
    qint32 lon, lat; // WGS84, units of 1e-7 degrees
};
struct Way {
    qint64 id;
    std::vector<qint64> nodes;
    QString building, highway, railway, name, ref;
    int floors = 0;
    double width = 0;
    bool area = false;
};
struct Member {
    qint64 way;
    bool inner;
};
struct Relation {
    qint64 id;
    std::vector<Member> members;
    QString building, name;
    int floors = 0;
    bool plain = false;
};
struct Callbacks {
    std::function<void(Node)> node;
    std::function<void(const Way &)> way;
    std::function<void(const Relation &)> relation;
    std::function<void(qint64)> progress;      // bytes consumed after each block
    std::function<void(qint64)> relationBlock; // start offset of each block containing relations
    std::function<void(qint64)> wayBlock;      // start offset of each block containing ways
};

// Reads from the current position. Throws std::runtime_error for invalid input.
void read(QIODevice &input, const Callbacks &callbacks);
// Revisit only recorded OSMData blocks on the same seekable file.
void readBlocks(QIODevice &input, const std::vector<qint64> &offsets, const Callbacks &callbacks);

} // namespace osm
