#pragma once
#include "world.hpp"
namespace engineering {
enum Layout { Single, Parallel, Grid, Survey };
struct Plan {
    vector<Line> lines;
    QString error;
};
Plan layout(const World &world, const Project &base, int layout, double spacing);
QString construct(World &world, const Project &base, int layout, double spacing, int municipalOwner = -1);
struct Profile {
    double metres = 0, ascent = 0, water = 0, steepest = 0;
    int low = 0, high = 0;
    vector<P> samples;
};
Profile profile(const Terrain &map, const Line &line);
} // namespace engineering
