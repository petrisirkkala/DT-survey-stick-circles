#pragma once
#include "survey_data.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <numbers>
#include <span>
#include <vector>

namespace grade {
// 8bc760ee0dcf stores the two positions first, then the two endpoint
// colours. The game's packed double4 repeats z in the unused fourth lane.
struct Point { double x, y, z, pad; };
struct Colour { float r, g, b, a; };
struct alignas(32) Line { Point start, end; Colour from, to; };
static_assert(sizeof(Line)==0x60 && offsetof(Line,from)==0x40);
struct LineBuffer { Line* data; size_t size, capacity; };
static_assert(sizeof(LineBuffer)==0x18);

// Keep engine-owned storage valid when the site is destroyed or rebuilt.
// The caller runs right after the game's sole grade line producer returns.
struct Storage {
    void* (*allocate)(size_t bytes, size_t alignment);
    void (*release)(void*, size_t alignment);
};
inline bool append(LineBuffer& dst, std::span<const Line> extra, Storage storage) {
    if(extra.empty()) return true;
    constexpr size_t maxLines=1u<<20;
    if(dst.size>dst.capacity || dst.capacity>maxLines || extra.size()>maxLines-dst.size ||
       (dst.data==nullptr)!=(dst.capacity==0) ||
       uintptr_t(dst.data)%alignof(Line)!=0) return false;
    const size_t total=dst.size+extra.size();
    if(total>dst.capacity) {
        size_t capacity=std::max<size_t>(1,dst.capacity);
        while(capacity<total) capacity=std::min(maxLines,capacity*2);
        auto* replacement=static_cast<Line*>(storage.allocate(capacity*sizeof(Line),alignof(Line)));
        if(!replacement) return false;
        if(dst.size) std::memcpy(replacement,dst.data,dst.size*sizeof(Line));
        auto* old=dst.data;
        dst.data=replacement;
        dst.capacity=capacity;
        if(old) storage.release(old,alignof(Line));
    }
    std::memcpy(dst.data+dst.size,extra.data(),extra.size_bytes());
    dst.size=total;
    return true;
}

constexpr double turn=2*std::numbers::pi;
constexpr int circleSteps=96;
using Radii=std::array<int,2>;  // centimetres
constexpr Radii defaultRadii{150,300};
inline void addArc(std::vector<Line>& out,const Row& center,double start,double span,const Radii& radii) {
    if(std::abs(span)<1e-8) return;
    const int steps=int(std::ceil(std::abs(span)*circleSteps/turn));
    for(size_t ring=0;ring<radii.size();++ring) {
        const double radius=radii[ring]/100.0;
        const Colour color=ring==0 ? Colour{1.f,.46f,.10f,1.f} : Colour{1.f,.83f,.18f,1.f};
        auto point=[&](double angle){
            double z=center.z+radius*std::sin(angle);
            return Point{center.x+radius*std::cos(angle),center.mark,z,z};
        };
        auto first=point(start), prev=first;
        for(int i=1;i<=steps;i++) {
            auto next=(i==steps && span==turn) ? first : point(start+span*i/steps);
            out.push_back({prev,next,color,color});
            prev=next;
        }
    }
}

// Use the two rays of each incident triangle. Their short arcs tile the
// interior angle even at a concave boundary or an interior pad vertex.
template<class RadiiForStick>
void addGroup(std::vector<Line>& out,const Group& group,RadiiForStick radiiForStick) {
    std::optional<Radii> radii[limit]{};
    for(unsigned i=0;i<group.count;i++) {
        radii[i]=radiiForStick(group.rows[i].id);
        if(radii[i] && (group.road || group.count<=2))
            addArc(out,group.rows[i],0,turn,*radii[i]);
    }
    if(group.road || group.count<=2) return;
    for(unsigned i=0;i<group.length;i++) {
        const auto& v=group.mesh[i].vertex;
        for(unsigned j=0;j<3;j++) {
            if(!radii[v[j]]) continue;
            const auto& a=group.rows[v[j]];
            const auto& b=group.rows[v[(j+1)%3]];
            const auto& c=group.rows[v[(j+2)%3]];
            double start=std::atan2(double(b.z)-a.z,double(b.x)-a.x);
            double end=std::atan2(double(c.z)-a.z,double(c.x)-a.x);
            addArc(out,a,start,std::remainder(end-start,turn),*radii[v[j]]);
        }
    }
}
}
