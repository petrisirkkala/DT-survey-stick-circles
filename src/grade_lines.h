#pragma once
#include "survey_data.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <numbers>
#include <span>
#include <string>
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
inline Colour ringColour(size_t ring) {
    return ring==0 ? Colour{1.f,.46f,.10f,1.f} : Colour{1.f,.83f,.18f,1.f};
}

inline void addArc(std::vector<Line>& out,const Row& center,double start,double span,const Radii& radii) {
    if(std::abs(span)<1e-8) return;
    const int steps=int(std::ceil(std::abs(span)*circleSteps/turn));
    for(size_t ring=0;ring<radii.size();++ring) {
        const double radius=radii[ring]/100.0;
        const Colour color=ringColour(ring);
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

inline void addPlacementGuides(std::vector<Line>& out,const Group& group,unsigned id,int radiusCm,
                               unsigned previousId,double lengthOverride=0) {
    if(!id) return;
    const auto* end=group.rows+group.count;
    const auto* center=std::find_if(group.rows,end,[id](const Row& row){return row.id==id;});
    if(center==end) return;
    const auto* previous=previousId && previousId!=id
        ? std::find_if(group.rows,end,[previousId](const Row& row){return row.id==previousId;})
        : end;
    // The first stick has no previous direction, so align its 0° ray with
    // world north (negative Z). This also gives its other rays E, S, and W.
    double dx=0, dz=-1;
    if(previous!=end){
        dx=double(center->x)-previous->x;
        dz=double(center->z)-previous->z;
    }
    const double distance=std::hypot(dx,dz);
    if(distance<=1e-8) return;
    double x=dx/distance, z=dz/distance;
    const double length=lengthOverride>0?lengthOverride:radiusCm*.015;
    const Point start{center->x,center->mark,center->z,center->z};
    constexpr Colour colour{.35f,.86f,1.f,1.f};
    constexpr double tickSpacing=.25;
    for(int direction=0;direction<4;++direction) {
        const double endZ=center->z+z*length;
        out.push_back({start,{center->x+x*length,center->mark,endZ,endZ},colour,colour});
        // Quarter-metre cross ticks make the placement ray a rough tape
        // measure. Every whole metre gets a longer mark for quick reading.
        const double tickCount=std::floor(length/tickSpacing+1e-8);
        const double tickX=-z, tickZ=x;
        for(int tick=1;tick<=int(tickCount);++tick) {
            const double along=tick*tickSpacing;
            const double halfWidth=(tick%4==0)?.10:.045;
            const double px=center->x+x*along;
            const double pz=center->z+z*along;
            const Point a{px-tickX*halfWidth,center->mark,pz-tickZ*halfWidth,pz-tickZ*halfWidth};
            const Point b{px+tickX*halfWidth,center->mark,pz+tickZ*halfWidth,pz+tickZ*halfWidth};
            out.push_back({a,b,colour,colour});
        }
        const double oldX=x;
        x=-z;
        z=oldX;
    }
}

inline void addDistanceNumber(std::vector<Line>& out,const Row& center,double tickX,double tickZ,
                              double playerX,double playerZ,int metres) {
    // Lay a rounded vector font flat beside the guide ray. Its baseline is
    // perpendicular to the ray, and the glyphs rise away from the measurement
    // origin so their lower edge always faces back toward it.
    constexpr double width=.119, height=.168, gap=.0315, space=.063;
    constexpr double heightOffset=.025, sideOffset=.38;
    const std::string text=std::to_string(metres)+" m";
    double total=0;
    for(size_t i=0;i<text.size();++i) total+=text[i]==' '?space:width;
    total+=gap*(text.size()-1);
    double axisX=tickX-center.x, axisZ=tickZ-center.z;
    const double axisLength=std::hypot(axisX,axisZ);
    if(axisLength>1e-8){ axisX/=axisLength; axisZ/=axisLength; }
    else { axisX=1; axisZ=0; }
    const double sideX=-axisZ, sideZ=axisX;
    const double playerSide=(playerX-center.x)*sideX+(playerZ-center.z)*sideZ;
    const double labelSide=playerSide>1e-4 ? -1.0 : 1.0;
    const double originX=tickX+sideX*sideOffset*labelSide;
    const double originZ=tickZ+sideZ*sideOffset*labelSide;
    const Colour colour{.35f,.86f,1.f,1.f};
    auto point=[&](double u,double v){
        const double across=u-total*.5;
        const double px=originX+sideX*across+axisX*v*height;
        const double pz=originZ+sideZ*across+axisZ*v*height;
        const double py=center.mark+heightOffset;
        return Point{px,py,pz,pz};
    };
    double cursor=0;
    for(size_t digit=0;digit<text.size();++digit){
        if(text[digit]==' '){ cursor+=space+gap; continue; }
        const double start=cursor;
        auto stroke=[&](double x1,double y1,double x2,double y2){
            const Point a=point(start+x1*width,y1);
            const Point b=point(start+x2*width,y2);
            out.push_back({a,b,colour,colour});
        };
        auto curve=[&](double cx,double cy,double rx,double ry,double first,double last){
            constexpr int steps=12;
            double px=cx+rx*std::cos(first), py=cy+ry*std::sin(first);
            for(int i=1;i<=steps;++i){
                const double angle=first+(last-first)*i/steps;
                const double nx=cx+rx*std::cos(angle), ny=cy+ry*std::sin(angle);
                stroke(px,py,nx,ny);
                px=nx; py=ny;
            }
        };
        switch(text[digit]){
        case '1':
            stroke(.24,.76,.5,1); stroke(.5,1,.5,0); stroke(.18,0,.82,0);
            break;
        case '2':
            // Continuous rounded bowl, diagonal, and lower sweep.
            curve(.5,.75,.38,.23,3*std::numbers::pi/4,-std::numbers::pi/4);
            stroke(.77,.59,.16,.13);
            curve(.5,.13,.34,.12,std::numbers::pi,2*std::numbers::pi);
            break;
        case '3':
            curve(.29,.75,.58,.25,std::numbers::pi/2,-std::numbers::pi/2);
            curve(.29,.25,.58,.25,std::numbers::pi/2,-std::numbers::pi/2);
            break;
        case '0':
            curve(.5,.5,.46,.5,std::numbers::pi/2,std::numbers::pi/2+2*std::numbers::pi);
            break;
        case '4':
            stroke(.78,0,.78,1); stroke(.78,.48,.08,.48); stroke(.08,.48,.62,1);
            break;
        case '5':
            stroke(.88,1,.12,1); stroke(.12,1,.12,.55); stroke(.12,.55,.68,.55);
            curve(.56,.29,.34,.29,std::numbers::pi/2,-std::numbers::pi/2);
            stroke(.22,0,.78,0);
            break;
        case '6':
            curve(.5,.28,.4,.28,0,2*std::numbers::pi);
            stroke(.86,.95,.47,.95); stroke(.47,.95,.18,.63);
            break;
        case '7':
            stroke(.08,1,.92,1); stroke(.92,1,.32,0);
            break;
        case '8':
            curve(.5,.75,.38,.25,0,2*std::numbers::pi);
            curve(.5,.25,.38,.25,0,2*std::numbers::pi);
            break;
        case '9':
            curve(.5,.72,.4,.28,0,2*std::numbers::pi);
            stroke(.88,.7,.88,0); stroke(.88,0,.3,0);
            break;
        case 'm':
            stroke(.08,0,.08,1);
            curve(.33,.79,.25,.21,std::numbers::pi,0);
            stroke(.58,.79,.58,0);
            curve(.83,.79,.25,.21,std::numbers::pi,0);
            stroke(1.08,.79,1.08,0);
            break;
        default: break;
        }
        cursor+=width+gap;
    }
}

inline void addPlacementCircle(std::vector<Line>& out,const Row& base,double radius,size_t ring) {
    if(radius<=0) return;
    constexpr int steps=64;
    const double centerX=base.x;
    const double centerZ=base.z;
    const double y=base.mark+.02;
    const Colour color=ringColour(ring);
    auto point=[&](int i){
        const double angle=turn*i/steps;
        const double px=centerX+radius*std::cos(angle);
        const double pz=centerZ+radius*std::sin(angle);
        return Point{px,y,pz,pz};
    };
    auto previous=point(0);
    for(int i=1;i<=steps;++i){
        const auto next=i==steps?point(0):point(i);
        out.push_back({previous,next,color,color});
        previous=next;
    }
}

inline void addDynamicPlacementGuides(std::vector<Line>& out,const Group& group,unsigned id,
                                      int radiusCm,const Radii& patternRadii,unsigned previousId,
                                      double playerX,double playerZ,
                                      double lengthOverride=0) {
    if(!id) return;
    const auto* end=group.rows+group.count;
    const auto* center=std::find_if(group.rows,end,[id](const Row& row){return row.id==id;});
    if(center==end) return;
    const auto* previous=previousId && previousId!=id
        ? std::find_if(group.rows,end,[previousId](const Row& row){return row.id==previousId;})
        : end;
    double dx=0, dz=-1;
    if(previous!=end){
        dx=double(center->x)-previous->x;
        dz=double(center->z)-previous->z;
    }
    const double distance=std::hypot(dx,dz);
    if(distance<=1e-8) return;
    double x=dx/distance, z=dz/distance;
    const double length=lengthOverride>0?lengthOverride:radiusCm*.015;
    constexpr double spacing=.25, nearPlayer=6.0, passPlayer=4.0;
    const double fromX=playerX-center->x, fromZ=playerZ-center->z;
    double bestSide=std::numeric_limits<double>::infinity();
    bool found=false;
    double chosenX=0,chosenZ=0,chosenAlong=0;
    for(int direction=0;direction<4;++direction){
        const double along=fromX*x+fromZ*z;
        const double side=std::abs(fromX*(-z)+fromZ*x);
        if(along>0 && side<bestSide){
            found=true;
            bestSide=side;
            chosenX=x;
            chosenZ=z;
            chosenAlong=along;
        }
        const double oldX=x;
        x=-z;
        z=oldX;
    }
    if(!found) return;
    const double extended=std::clamp(std::hypot(fromX,fromZ)+passPlayer,length,100.0);
    const Point atBase{center->x+chosenX*length,center->mark,
                       center->z+chosenZ*length,center->z+chosenZ*length};
    const Point atEnd{center->x+chosenX*extended,center->mark,
                      center->z+chosenZ*extended,center->z+chosenZ*extended};
    constexpr Colour colour{.35f,.86f,1.f,1.f};
    if(extended>length+1e-8) out.push_back({atBase,atEnd,colour,colour});

    const int firstExtra=int(std::floor(length/spacing+1e-8))+1;
    const int lastTick=int(std::floor(extended/spacing+1e-8));
    for(int tick=firstExtra;tick<=lastTick;++tick){
        const double along=tick*spacing;
        const double px=center->x+chosenX*along;
        const double pz=center->z+chosenZ*along;
        const double sideX=-chosenZ, sideZ=chosenX;
        const double halfWidth=(tick%4==0)?.10:.045;
        const Point a{px-sideX*halfWidth,center->mark,pz-sideZ*halfWidth,pz-sideZ*halfWidth};
        const Point b{px+sideX*halfWidth,center->mark,pz+sideZ*halfWidth,pz+sideZ*halfWidth};
        out.push_back({a,b,colour,colour});
    }

    x=chosenX;
    z=chosenZ;
    const int count=int(std::floor(length/spacing+1e-8));
    for(int tick=1;tick<=std::max(count,lastTick);++tick){
        const double along=tick*spacing;
        const double px=center->x+x*along;
        const double pz=center->z+z*along;
        if(tick%4==0 && std::hypot(px-playerX,pz-playerZ)<=nearPlayer)
            addDistanceNumber(out,*center,px,pz,playerX,playerZ,tick/4);
    }

    const double first=patternRadii[0]/100.0;
    const double second=patternRadii[1]/100.0;
    if(first<=0 || second<=0) return;
    double circleAt=first;
    if(circleAt<=extended)
        addPlacementCircle(out,*center,circleAt,0);
    if(std::abs(second-first)>1e-6){
        if(second<=extended)
            addPlacementCircle(out,*center,second,1);
    }
    circleAt=std::max(first,second);
    std::array<double,2> delta{first,std::abs(second-first)};
    if(delta[1]<=1e-6) delta[1]=first;
    size_t nextRing=0;
    while(circleAt<extended){
        const double next=circleAt+delta[nextRing];
        if(next<=circleAt+1e-6 || next>extended) break;
        circleAt=next;
        addPlacementCircle(out,*center,circleAt,nextRing);
        nextRing=1-nextRing;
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
