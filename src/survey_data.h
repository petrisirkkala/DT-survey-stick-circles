#pragma once
#include "grade_height.h"
#include "topology.h"
#include <array>
#include <cstdint>
#include <numeric>

namespace grade {
struct Row {float x,z,mark,base; int steps; unsigned id;};
struct Candidate {
    Edge pair;
    float x,z,ground;
    Placement placement;
    const char* error;
};
struct Group {
    unsigned count, length, next;
    bool road;
    Row rows[limit];
    Edge edges[limit];
    Triangle mesh[2*limit];
};
struct Survey {
    uintptr_t site;
    int revision;
    float spacing,step;
    std::array<char,4096> savePath;
    Group groups[8];
};

inline bool validRow(const Row& r,float step) {
    return r.id && std::abs(r.x)<100000 && std::abs(r.z)<100000 &&
        std::abs(r.base)<100000 && std::abs(r.mark)<100000 &&
        std::abs(double(r.base)+double(r.steps)*step-r.mark)<.0001;
}

}
