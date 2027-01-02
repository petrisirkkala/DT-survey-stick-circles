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
enum class PlacementPreviewMode {off,crosshair,segment,reverse};
constexpr PlacementPreviewMode nextPreviewMode(PlacementPreviewMode mode){
    return mode==PlacementPreviewMode::off ? PlacementPreviewMode::crosshair :
           mode==PlacementPreviewMode::crosshair ? PlacementPreviewMode::segment :
           mode==PlacementPreviewMode::segment ? PlacementPreviewMode::reverse : PlacementPreviewMode::off;
}
using Radii=std::array<int,2>;  // centimetres
constexpr Radii defaultRadii{150,300};
inline Colour ringColour(size_t ring) {
    return ring==0 ? Colour{1.f,.46f,.10f,1.f} : Colour{1.f,.83f,.18f,1.f};
}

// Bound polygon sagitta in screen pixels, with quantised detail and hysteresis.
inline int savedCircleDetail(int radiusCm,double distance,double viewportHeight,double verticalFov,int previous=0){
    if(radiusCm<=0) return 0;
    if(!std::isfinite(distance) || !(viewportHeight>0) || !(verticalFov>10 && verticalFov<150)) return circleSteps;
    const double r=radiusCm*.01;
    const double f=viewportHeight/(2*std::tan(verticalFov*std::numbers::pi/360));
    const double pixels=r*f/std::max(.05,distance-r);
    constexpr int levels[]{12,24,48,96};
    int desired=circleSteps;
    for(int n:levels){
        const double error=pixels*(1-std::cos(std::numbers::pi/n));
        if(error<=.75){desired=n;break;}
    }
    if(previous>desired && previous<=circleSteps &&
       pixels*(1-std::cos(std::numbers::pi/desired))>.60) return previous;
    return desired;
}
inline void addArc(std::vector<Line>& out,const Row& center,double start,double span,const Radii& radii,
                   std::array<int,2> lod={circleSteps,circleSteps}) {
    if(std::abs(span)<1e-8) return;
    for(size_t ring=0;ring<radii.size();++ring) {
        const double radius=radii[ring]/100.0;
        if(radius<=0 || (ring==1 && radii[0]==radii[1])) continue;
        const int steps=std::max(1,int(std::ceil(std::abs(span)*std::clamp(lod[ring],1,circleSteps)/turn)));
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
    // The first stick has no previous direction, so align its 0Â° ray with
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

// Frame-rate independent smoothing of the sampled terrain steps, not the
// actual grade values or measurement distances. Reset on site changes.
struct PlacementPlaneFilter {
    double height=0;
    uint64_t time=0;
    uintptr_t site=0;
    bool valid=false;
    void reset(){valid=false;}
    double sample(uintptr_t currentSite,uint64_t now,double target){
        if(!valid || site!=currentSite || now-time>500 || std::abs(target-height)>5){
            height=target;
            valid=true;
        } else {
            const double alpha=-std::expm1(-double(now-time)/100.0);
            height+=(target-height)*alpha;
            if(std::abs(target-height)<.001) height=target;
        }
        site=currentSite;
        time=now;
        return height;
    }
};

// Experimental visual plane: do not change X/Z measurement geometry,
// saved circle elevations, or the stick's actual grade mark.
inline void movePlacementPlane(std::vector<Line>& lines,const Group& group,unsigned id,double groundY){
    if(!std::isfinite(groundY)) return;
    const auto* end=group.rows+group.count;
    const auto* center=std::find_if(group.rows,end,[id](const Row& row){return row.id==id;});
    if(center==end) return;
    const double offset=groundY+.02-center->mark;
    for(auto& line:lines){
        line.start.y+=offset;
        line.end.y+=offset;
    }
}

struct GuideView {
    double x=0,z=0;
    bool valid() const {return std::isfinite(x) && std::isfinite(z) && std::hypot(x,z)>.001;}
};
inline double labelFacingSign(GuideView view,double upX,double upZ,double rightX,double rightZ){
    const double up=view.x*upX+view.z*upZ;
    if(std::abs(up)>std::hypot(view.x,view.z)*.015) return up>0?1.:-1.;
    return -view.z*rightX+view.x*rightZ>=0?1.:-1.;
}

// Temporary style tag in the mod-only source colour, consumed before rendering.
constexpr float smallGlyphStrokeTag=.5f;
inline void addDistanceText(std::vector<Line>& out,const Row& center,double tickX,double tickZ,
                            double playerX,double playerZ,const std::string& text,double slope=0,
                            double scale=1.,bool longitudinal=false,bool facePlayer=false,GuideView view={},bool centered=false) {
    // Lay a rounded vector font flat beside the guide ray. Its baseline is
    // perpendicular to the ray, and the glyphs rise away from the measurement
    // origin so their lower edge always faces back toward it.
    const double width=.119*scale,height=.168*scale,gap=.0315*scale,space=.063*scale;
    const double sideOffset=centered?0.:(longitudinal?.16+height*.5:.38*scale);
    constexpr double heightOffset=.025;
    double total=0;
    for(size_t i=0;i<text.size();++i) total+=text[i]==' '?space:width;
    total+=gap*(text.size()-1);
    double axisX=tickX-center.x, axisZ=tickZ-center.z;
    const double axisLength=std::hypot(axisX,axisZ);
    if(axisLength>1e-8){ axisX/=axisLength; axisZ/=axisLength; }
    else { axisX=1; axisZ=0; }
    const double sideX=-axisZ, sideZ=axisX;
    const double playerSide=(playerX-center.x)*sideX+(playerZ-center.z)*sideZ;
    const double upX=longitudinal?-sideX:axisX,upZ=longitudinal?-sideZ:axisZ;
    const double rightX=longitudinal?axisX:sideX,rightZ=longitudinal?axisZ:sideZ;
    const double cameraSide=view.x*sideX+view.z*sideZ;
    const double labelSide=longitudinal && view.valid()?(cameraSide>=0?1.:-1.):
                          longitudinal?1.0:(playerSide>1e-4 ? -1.0 : 1.0);
    const double originX=tickX+sideX*sideOffset*labelSide;
    const double originZ=tickZ+sideZ*sideOffset*labelSide;
    const Colour colour{.35f,.86f,1.f,scale<.7?smallGlyphStrokeTag:1.f};
    const double orientation=view.valid()?labelFacingSign(view,upX,upZ,rightX,rightZ):
              facePlayer && (playerX-originX)*upX+(playerZ-originZ)*upZ>0 ? -1. : 1.;
    auto point=[&](double u,double v){
        const double across=(u-total*.5)*orientation;
        const double rise=((v-.5)*orientation+(longitudinal?0.:.5))*height;
        const double along=(longitudinal?across:rise)/std::hypot(1.,slope);
        // Keep the original basis handedness when rotating by 90 degrees.
        const double side=longitudinal?-rise:across;
        const double px=originX+sideX*side+axisX*along;
        const double pz=originZ+sideZ*side+axisZ*along;
        const double py=center.mark+heightOffset+slope*((px-center.x)*axisX+(pz-center.z)*axisZ);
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
        case '.':
            stroke(.44,0,.56,0); stroke(.50,0,.50,.07);
            break;
        case 'f': // phi
            curve(.5,.46,.39,.33,0,2*std::numbers::pi);
            stroke(.5,-.05,.5,1.); break;
        case 't': // theta
            curve(.5,.5,.38,.5,0,2*std::numbers::pi);
            stroke(.15,.5,.85,.5); break;
        case '+':
            stroke(.2,.48,.8,.48); stroke(.5,.22,.5,.74); break;
        case '-':
            stroke(.2,.48,.8,.48); break;
        case 'd':
            curve(.48,.82,.22,.17,0,2*std::numbers::pi);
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

inline void addDistanceNumber(std::vector<Line>& out,const Row& center,double tickX,double tickZ,
                              double playerX,double playerZ,int metres,double slope=0,double scale=1.){
    addDistanceText(out,center,tickX,tickZ,playerX,playerZ,std::to_string(metres)+" m",slope,scale);
}

inline std::string formatSegmentLength(double metres){
    const auto cm=std::llround(metres*100.);
    const auto decimals=cm%100;
    return std::to_string(cm/100)+"."+(decimals<10?"0":"")+std::to_string(decimals)+" m";
}

struct SegmentLabel {
    Row anchor;
    double x,z,playerX,playerZ,slope,scale;
    std::string text;
    bool total;
    bool angle=false;
    std::string secondary{};
};
struct LabelBounds {double minX,maxX,minZ,maxZ;};
inline bool labelOverlaps(const LabelBounds& a,const LabelBounds& b){
    constexpr double gap=.035;
    return a.minX<b.maxX+gap && a.maxX+gap>b.minX &&
           a.minZ<b.maxZ+gap && a.maxZ+gap>b.minZ;
}
inline void renderSegmentLabels(std::vector<Line>& out,const std::vector<SegmentLabel>& requests,GuideView view={}){
    std::vector<LabelBounds> occupied;
    std::vector<Line> glyphs;
    // Keep angle pairs first, then endpoint totals and ordinary metre labels.
    for(int priority:{0,1,2}){
        for(const auto& label:requests){
            if((label.angle?0:label.total?1:2)!=priority) continue;
            glyphs.clear();
            addDistanceText(glyphs,label.anchor,label.x,label.z,label.playerX,label.playerZ,
                            label.text,label.slope,label.scale,label.total||label.angle,true,view,label.angle);
            if(label.angle && !label.secondary.empty()){
                const double n=view.valid()?std::hypot(view.x,view.z):1.;
                const double dx=view.valid()?view.x/n:0., dz=view.valid()?view.z/n:1.;
                Row second=label.anchor;
                second.x-=float(dx*.1725); second.z-=float(dz*.1725);
                addDistanceText(glyphs,second,label.x-dx*.1725,label.z-dz*.1725,label.playerX,label.playerZ,
                                label.secondary,0,label.scale,true,true,view,true);
            }
            if(glyphs.empty()) continue;
            LabelBounds bounds{glyphs[0].start.x,glyphs[0].start.x,glyphs[0].start.z,glyphs[0].start.z};
            for(const auto& line:glyphs) for(const auto& p:{line.start,line.end}){
                bounds.minX=std::min(bounds.minX,p.x); bounds.maxX=std::max(bounds.maxX,p.x);
                bounds.minZ=std::min(bounds.minZ,p.z); bounds.maxZ=std::max(bounds.maxZ,p.z);
            }
            if(std::any_of(occupied.begin(),occupied.end(),[&](const LabelBounds& other){
                return labelOverlaps(bounds,other);
            })) continue;
            occupied.push_back(bounds);
            out.insert(out.end(),glyphs.begin(),glyphs.end());
        }
    }
}

// True 3D distance between two grade marks.
// Tick spacing is measured along the inclined line rather than in X/Z.
inline void addSegmentBetweenRows(std::vector<Line>& out,const Row* a,const Row* b,
                                  double playerX,double playerZ,int tickBudget=40000,
                                  std::vector<SegmentLabel>* labels=nullptr){
    const double dx=double(b->x)-a->x, dy=double(b->mark)-a->mark, dz=double(b->z)-a->z;
    const double horizontal=std::hypot(dx,dz), length=std::hypot(horizontal,dy);
    if(length<=1e-8 || !std::isfinite(length)) return;
    constexpr double lift=.02, spacing=.25;
    constexpr Colour colour{.35f,.86f,1.f,1.f};
    constexpr double labelRange=6.;
    const double sx=horizontal>1e-8?-dz/horizontal:1., sz=horizontal>1e-8?dx/horizontal:0.;
    auto at=[&](double distance,double side=0.){
        const double t=distance/length;
        const double x=a->x+dx*t+sx*side, z=a->z+dz*t+sz*side;
        return Point{x,a->mark+dy*t+lift,z,z};
    };
    out.push_back({at(0),at(length),colour,colour});
    // A very long segment still shows the full baseline; bound ticks.
    const int count=int(std::min(double(tickBudget),std::floor(length/spacing+1e-8)));
    const bool showTotal=labels && horizontal>1e-8 && std::hypot(b->x-playerX,b->z-playerZ)<=labelRange;
    for(int tick=1;tick<=count;++tick){
        const double d=tick*spacing;
        const double half=tick%4==0?.10:.045;
        out.push_back({at(d,-half),at(d,half),colour,colour});
        const Point p=at(d);
        const bool nearEnd=showTotal && std::hypot(p.x-b->x,p.z-b->z)<1.9;
        if(tick%4==0 && !nearEnd && horizontal>1e-8 && std::hypot(p.x-playerX,p.z-playerZ)<=labelRange){
            if(labels) labels->push_back({*a,p.x,p.z,playerX,playerZ,dy/horizontal,.75,
                                         std::to_string(tick/4)+" m",false});
            else addDistanceNumber(out,*a,p.x,p.z,playerX,playerZ,tick/4,dy/horizontal,.75);
        }
    }
    // The total always belongs to the measuring direction's destination.
    if(showTotal){
        const double fraction=std::min(.55,1.4/horizontal);
        const double x=b->x+(a->x-b->x)*fraction;
        const double z=b->z+(a->z-b->z)*fraction;
        labels->push_back({*b,x,z,playerX,playerZ,-dy/horizontal,.6375,formatSegmentLength(length),true});
    }
}

inline void addSegmentGuide(std::vector<Line>& out,const Group& group,unsigned previousId,unsigned currentId,
                            double playerX,double playerZ,int tickBudget=40000){
    if(!previousId || !currentId || previousId==currentId) return;
    const auto* end=group.rows+group.count;
    const auto* a=std::find_if(group.rows,end,[previousId](const Row& row){return row.id==previousId;});
    const auto* b=std::find_if(group.rows,end,[currentId](const Row& row){return row.id==currentId;});
    if(a!=end && b!=end) addSegmentBetweenRows(out,a,b,playerX,playerZ,tickBudget);
}

struct AngleVector {
    double x,y,z;
    AngleVector operator+(AngleVector b) const {return {x+b.x,y+b.y,z+b.z};}
    AngleVector operator-(AngleVector b) const {return {x-b.x,y-b.y,z-b.z};}
    AngleVector operator*(double s) const {return {x*s,y*s,z*s};}
    double dot(AngleVector b) const {return x*b.x+y*b.y+z*b.z;}
    double length() const {return std::hypot(std::hypot(x,y),z);}
};
inline double angleDegrees(AngleVector a,AngleVector b){
    const double lengths=a.length()*b.length();
    if(!(lengths>1e-12) || !std::isfinite(lengths)) return -1;
    return std::acos(std::clamp(a.dot(b)/lengths,-1.,1.))*180./std::numbers::pi;
}
inline double gradeChangeDegrees(AngleVector a,AngleVector b){
    // Outward ray inclinations add: positive is a valley, negative a crest,
    // zero is a constant longitudinal grade even when the path turns.
    return (std::atan2(a.y,std::hypot(a.x,a.z))+std::atan2(b.y,std::hypot(b.x,b.z)))
           *180./std::numbers::pi;
}
inline std::string formatAngle(double deg){
    return std::to_string(std::llround(std::abs(deg)))+"d";
}
inline void addAngleGuide(std::vector<Line>& out,const Row& center,const Row& a,const Row& b,
                          double playerX,double playerZ,GuideView view,std::vector<SegmentLabel>& labels){
    const AngleVector av{double(a.x)-center.x,double(a.mark)-center.mark,double(a.z)-center.z};
    const AngleVector bv{double(b.x)-center.x,double(b.mark)-center.mark,double(b.z)-center.z};
    const AngleVector ah{av.x,0,av.z}, bh{bv.x,0,bv.z};
    const double deg=angleDegrees(ah,bh);
    const double grade=gradeChangeDegrees(av,bv);
    if(deg<1. || std::hypot(center.x-playerX,center.z-playerZ)>6.) return;
    const auto u=ah*(1./ah.length()), v=bh*(1./bh.length());
    const double r=std::min(.55,.35*std::min(ah.length(),bh.length()));
    if(r<.06) return;
    const AngleVector origin{center.x,center.mark+.02,center.z};
    constexpr Colour colour{.35f,.86f,1.f,1.f};
    auto p=[](AngleVector v){return Point{v.x,v.y,v.z,v.z};};
    auto stroke=[&](AngleVector a,AngleVector b){out.push_back({p(origin+a),p(origin+b),colour,colour});};
    auto perp=v-u*u.dot(v);
    const bool straight=deg>=179.;
    if(straight || perp.length()<1e-8){
        // A straight line has no unique arc plane. Use a horizontal normal
        // facing the camera, with a deterministic fallback.
        perp={-u.z,0,u.x};
        if(perp.length()<1e-8) perp={1,0,0};
        if(view.valid() && perp.x*view.x+perp.z*view.z<0) perp=perp*(-1.);
    }
    perp=perp*(1./perp.length());
    // The azimuth determines the symbol, but interpolate its height between
    // the actual ruler endpoints. This is a visual connector, not a 3D protractor.
    const double heightA=r*av.y/ah.length(), heightB=r*bv.y/bh.length();
    auto drape=[&](AngleVector point,double t){
        point.y=heightA+(heightB-heightA)*t;
        return point;
    };
    AngleVector mid;
    if(straight){
        stroke(drape(u*r,0),drape((u+perp)*r,.25));
        stroke(drape((u+perp)*r,.25),drape(perp*r,.5));
        stroke(drape(perp*r,.5),drape((v+perp)*r,.75));
        stroke(drape((v+perp)*r,.75),drape(v*r,1));
        mid=perp;
    } else if(std::abs(deg-90.)<=1.){
        stroke(drape(u*r,0),drape((u+v)*r,.5));
        stroke(drape((u+v)*r,.5),drape(v*r,1));
        mid=(u+v)*(1./(u+v).length());
    } else {
        const double theta=deg*std::numbers::pi/180.;
        const int steps=std::max(3,int(std::ceil(deg/7.5-1e-10)));
        auto at=[&](double t){return drape((u*std::cos(t)+perp*std::sin(t))*r,t/theta);};
        for(int i=1;i<=steps;++i) stroke(at(theta*(i-1)/steps),at(theta*i/steps));
        mid=u*std::cos(theta*.5)+perp*std::sin(theta*.5);
    }
    const auto textPos=origin+mid*(r*(straight?1.45:std::abs(deg-90.)<=1.?1.8:1.55)+.27);
    // Labels remain horizontal for readability. The second value
    // is the signed change of longitudinal inclination, not another azimuth.
    const double ax=view.valid()?-view.z:1., az=view.valid()?view.x:0.;
    const Row labelOrigin{float(textPos.x-ax),float(textPos.z-az),float(textPos.y-.025),0,0,0};
    const std::string text="f "+formatAngle(deg);
    const std::string slope="t "+std::string(grade<=-.5?"-":grade>=.5?"+":"")+formatAngle(grade);
    labels.push_back({labelOrigin,textPos.x,textPos.z,playerX,playerZ,0,.6,text,false,true,slope});
}

inline void addDirectionalGuides(std::vector<Line>& out,const Group& group,const Row* center,
                                 const std::array<bool,limit>& adjacent,double playerX,double playerZ,
                                 bool reverse,size_t maxRays=limit,GuideView view={}){
    struct Ray {unsigned index; double x,z,length;};
    std::array<Ray,limit> rays{},accepted{};
    size_t count=0,shown=0;
    for(unsigned i=0;i<group.count;++i){
        if(!adjacent[i]) continue;
        const double dx=double(group.rows[i].x)-center->x;
        const double dz=double(group.rows[i].z)-center->z;
        const double horizontal=std::hypot(dx,dz);
        const double length=std::hypot(horizontal,double(group.rows[i].mark)-center->mark);
        if(horizontal>1e-8) rays[count++]={i,dx/horizontal,dz/horizontal,length};
    }
    std::sort(rays.begin(),rays.begin()+count,[](const Ray& a,const Ray& b){
        return a.length==b.length?a.index<b.index:a.length<b.length;
    });
    const double cosMinAngle=std::cos(std::numbers::pi/12);
    for(size_t i=0;i<count && shown<maxRays;++i){
        const auto& ray=rays[i];
        if(std::any_of(accepted.begin(),accepted.begin()+shown,[&](const Ray& other){
            return ray.x*other.x+ray.z*other.z>cosMinAngle;
        })) continue;
        accepted[shown++]=ray;
    }
    const int tickBudget=12000/int(std::max<size_t>(1,shown));
    std::vector<SegmentLabel> labels;
    for(size_t i=0;i<shown;++i){
        const Row* neighbour=&group.rows[accepted[i].index];
        addSegmentBetweenRows(out,reverse?neighbour:center,reverse?center:neighbour,playerX,playerZ,tickBudget,&labels);
    }
    // Only neighbouring azimuth sectors, not every pair of rays. Two
    // rays have one minor angle; for a fan skip the outside reflex sector.
    if(shown>=2 && std::hypot(center->x-playerX,center->z-playerZ)<=6.){
        std::sort(accepted.begin(),accepted.begin()+shown,[](const Ray& a,const Ray& b){
            return std::atan2(a.z,a.x)<std::atan2(b.z,b.x);
        });
        const size_t sectors=shown==2?1:shown;
        for(size_t i=0;i<sectors;++i){
            const auto& a=accepted[i]; const auto& b=accepted[(i+1)%shown];
            double gap=std::atan2(b.z,b.x)-std::atan2(a.z,a.x);
            if(gap<0) gap+=2*std::numbers::pi;
            if(shown>2 && gap>std::numbers::pi+1e-8) continue;
            addAngleGuide(out,*center,group.rows[a.index],group.rows[b.index],playerX,playerZ,view,labels);
        }
    }
    renderSegmentLabels(out,labels,view);
}

// Measure actual connected edges from the selected stick. For pads the
// triangles include interior neighbours; deduplicate shared triangle sides.
inline void addNeighbourGuides(std::vector<Line>& out,const Group& group,unsigned id,
                               double playerX,double playerZ,bool reverse=false,GuideView view={}){
    if(!id || group.count<2 || group.count>limit) return;
    const auto* end=group.rows+group.count;
    const auto* center=std::find_if(group.rows,end,[id](const Row& row){return row.id==id;});
    if(center==end) return;
    const unsigned selected=unsigned(center-group.rows);
    std::array<bool,limit> adjacent{};
    auto mark=[&](unsigned a,unsigned b){
        if(a>=group.count || b>=group.count || a==b) return;
        if(a==selected) adjacent[b]=true;
        if(b==selected) adjacent[a]=true;
    };
    if(group.count==2) mark(0,1);
    else if(group.road){
        for(unsigned i=0;i<std::min(group.length,limit);++i)
            mark(group.edges[i].a,group.edges[i].b);
    } else {
        for(unsigned i=0;i<std::min(group.length,2*limit);++i){
            const auto& v=group.mesh[i].vertex;
            for(unsigned j=0;j<3;++j) mark(v[j],v[(j+1)%3]);
        }
    }
    addDirectionalGuides(out,group,center,adjacent,playerX,playerZ,reverse,limit,view);
}

// Candidate positions have no committed topology. For a pad preview, use
// up to six nearest separated directions. On roads, use the endpoints of
// the nearest existing edge (or the sole stick); distances are exact,
// but these preview neighbours are not a claim about future topology.
inline void addGhostGuides(std::vector<Line>& out,const Group& group,const Row& ghost,
                           double playerX,double playerZ,bool reverse,GuideView view={}){
    if(!group.count || group.count>limit) return;
    std::array<bool,limit> adjacent{};
    if(group.road && group.count>=2 && group.length){
        double best=std::numeric_limits<double>::infinity();
        Edge edge{limit,limit};
        for(unsigned i=0;i<std::min(group.length,limit);++i){
            const auto e=group.edges[i];
            if(e.a>=group.count || e.b>=group.count || e.a==e.b) continue;
            const auto& a=group.rows[e.a];
            const auto& b=group.rows[e.b];
            const double dx=double(b.x)-a.x,dz=double(b.z)-a.z;
            const double length2=dx*dx+dz*dz;
            if(length2<=1e-12) continue;
            const double t=std::clamp(((ghost.x-a.x)*dx+(ghost.z-a.z)*dz)/length2,0.,1.);
            const double d=std::hypot(ghost.x-a.x-t*dx,ghost.z-a.z-t*dz);
            if(d<best){best=d; edge=e;}
        }
        if(edge.a<limit){adjacent[edge.a]=true; adjacent[edge.b]=true;}
        else for(unsigned i=0;i<group.count;++i) adjacent[i]=true;
    } else for(unsigned i=0;i<group.count;++i) adjacent[i]=true;
    addDirectionalGuides(out,group,&ghost,adjacent,playerX,playerZ,reverse,group.road?2:6,view);
}

// World-space dash length; distribute the small remainder across gaps
// so each circle closes seamlessly without changing the dash length.
constexpr double placementDashLength=.20;
inline size_t placementDashCount(double radius){
    if(!std::isfinite(radius) || radius<=0) return 0;
    return std::max<size_t>(1,size_t(std::round(turn*radius/(2*placementDashLength))));
}
inline void addPlacementCircle(std::vector<Line>& out,const Row& base,double radius,size_t ring) {
    const size_t count=placementDashCount(radius);
    if(!count) return;
    const double pitch=turn/count;
    const double width=std::min(placementDashLength/radius,pitch*.75);
    const double centerX=base.x;
    const double centerZ=base.z;
    const double y=base.mark+.02;
    const Colour color=ringColour(ring);
    auto point=[&](double angle){
        const double px=centerX+radius*std::cos(angle);
        const double pz=centerZ+radius*std::sin(angle);
        return Point{px,y,pz,pz};
    };
    for(size_t i=0;i<count;++i){
        const double start=pitch*i;
        // Very small rings still need curved rather than straight diameters.
        const int steps=std::max(1,int(std::ceil(width/(turn/24))));
        for(int j=0;j<steps;++j)
            out.push_back({point(start+width*j/steps),point(start+width*(j+1)/steps),color,color});
    }
}

// Repeat complete patterns in integer centimetres, preserving each ring's
// original colour even when the radii are reversed. Coincident rings share
// one stroke (ring 1); a zero radius contributes nothing.
template<class Emit>
void repeatPlacementRings(const Radii& pattern,double maxDistance,Emit emit){
    if(!std::isfinite(maxDistance) || maxDistance<=0) return;
    const unsigned outer=pattern[1]>pattern[0]?1u:0u;
    const unsigned inner=1u-outer;
    const int period=pattern[outer];
    if(period<=0) return;
    const int end=int(std::floor(std::min(maxDistance,100.0)*100+1e-8));
    for(int base=0;base<end;base+=period){
        if(pattern[inner]>0 && pattern[inner]<period && base+pattern[inner]<=end)
            emit(base+pattern[inner],inner);
        if(base+period<=end) emit(base+period,outer);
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

    // Bound uncommon combinations of a very small repeat interval and a
    // distant player; keep complete nearer rings rather than overloading the
    // engine line buffer. Do not change their dash spacing.
    constexpr size_t previewRingBudget=1u<<16;
    const size_t ringStart=out.size();
    bool budgetExhausted=false;
    repeatPlacementRings(patternRadii,extended,[&](int radius,unsigned ring){
        if(budgetExhausted) return;
        const double metres=radius/100.0;
        const size_t count=placementDashCount(metres);
        const double width=std::min(placementDashLength/metres,(turn/count)*.75);
        const size_t segments=count*std::max(1,int(std::ceil(width/(turn/24))));
        if(segments>previewRingBudget-(out.size()-ringStart)){
            budgetExhausted=true;
            return;
        }
        addPlacementCircle(out,*center,metres,ring);
    });
}

// A saved stick's distance guides are complete circles, regardless of
// the grading mesh or whether the stick is a Road/Pad boundary vertex.
template<class RadiiForStick>
void addGroup(std::vector<Line>& out,const Group& group,RadiiForStick radiiForStick) {
    for(unsigned i=0;i<group.count;i++)
        if(const auto radii=radiiForStick(group.rows[i].id))
            addArc(out,group.rows[i],0,turn,*radii);
}
}
