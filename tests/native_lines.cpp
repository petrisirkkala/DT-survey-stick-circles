// Standalone x64 test. Exercise the real submission path with an isolated
// site and a mock line producer. No game instance or installed mod needed.
#include <cassert>
#include <cstdio>
#include <malloc.h>
#include "../src/survey.cpp"

namespace {
alignas(32) unsigned char storage[0x17000]{};
const uintptr_t testSite=reinterpret_cast<uintptr_t>(storage);
unsigned calls=0, allocations=0, releases=0;
int multiplayer=0;
const Line green{{98,8,154,154},{99,8,153,153},{.3f,.7f,.32f,1},{.3f,.7f,.32f,1}};
LineBuffer& buffer=*new (storage+bufferOffset) LineBuffer{};
void* reserveLines(size_t bytes,size_t alignment){
    assert(alignment==32);
    ++allocations;
    return _aligned_malloc(bytes,alignment);
}
void freeLines(void* block,size_t alignment){
    assert(alignment==32);
    ++releases;
    _aligned_free(block);
}
void original(uintptr_t site){
    assert(site==testSite);
    ++calls;
    buffer.size=29;
    std::fill_n(buffer.data,buffer.size,green);
}
void setField(size_t offset,int value){std::memcpy(storage+offset,&value,sizeof value);}
void validatePoint(Point p,const Row& row,int radius){
    assert(std::abs(std::hypot(p.x-row.x,p.z-row.z)-radius)<1e-10);
    assert(p.y==row.mark && p.pad==p.z);
}
}

int main(){
    assert(trackToRadius(-.1f)==minRadius && trackToRadius(1.1f)==maxRadius);
    assert(trackToRadius(trackMid)==trackMidRadius);
    for(int cm=minRadius;cm<=maxRadius;cm+=adjustment)
        assert(trackToRadius(radiusToTrack(cm))==cm);
    assert(radiusToTrack(125)>radiusToTrack(100));
    auto focus=PanelItem::orange;
    focus=movePanelFocus(focus,1,0,false);
    assert(focus==PanelItem::yellow);
    focus=movePanelFocus(focus,1,0,false);
    assert(focus==PanelItem::group);
    assert(movePanelFocus(focus,0,1,false)==PanelItem::group);
    focus=movePanelFocus(focus,1,0,false);
    assert(focus==PanelItem::cancel);
    assert(movePanelFocus(focus,0,1,false)==PanelItem::apply);
    assert(movePanelFocus(PanelItem::apply,1,0,true)==PanelItem::orange);
    assert(movePanelFocus(PanelItem::orange,-1,0,true)==PanelItem::apply);
    Press press;
    assert(press.update(true,true,testSite,0,40,100)==Gesture::none);
    assert(press.update(false,true,testSite,0,40,249)==Gesture::tap);
    assert(press.update(true,true,testSite,0,40,300)==Gesture::none);
    assert(press.update(true,true,testSite,0,40,800)==Gesture::hold);
    assert(press.update(false,true,testSite,0,40,850)==Gesture::none);
    assert(press.update(true,true,testSite,0,40,900)==Gesture::none);
    assert(press.update(false,true,testSite,0,41,990)==Gesture::none);
    assert(press.update(true,false,testSite,0,40,1000)==Gesture::none);
    assert(press.update(false,true,testSite,0,40,1100)==Gesture::none);
    int cm=0;
    assert(parseRadius("1,25",cm) && cm==125);
    assert(parseRadius("2.50",cm) && cm==250);
    assert(!parseRadius("nan",cm) && !parseRadius("51",cm));
    assert(!parseRadius("0",cm) && !parseRadius("1,2.3",cm));
    MLApi fake{};
    fake.Session=[](int*){return multiplayer;};
    fake.Log=[](const char*,const char*,...){};
    api=&fake;
    engineStorage={reserveLines,freeLines};
    originalBuild=reinterpret_cast<void*>(&original);
    setField(0xa88,1);
    setField(0x1a50,8);
    Group g{};
    g.road=true;
    g.count=3;
    g.rows[0]={99.453f,153.942f,8.32f,8.32f,0,40};
    g.rows[1]={100.453f,153.942f,8.30f,8.30f,0,20};
    g.rows[2]={99.453f,154.942f,8.27f,8.27f,0,33};
    ready.site=testSite;
    ready.revision=8;
    auto select=[](unsigned id)->std::optional<Radii>{
        if(id==40) return defaultRadii;
        return {};
    };
    addGroup(ready.lines,g,select);
    assert(ready.lines.size()==2*circleSteps);
    for(int ring=0;ring<2;ring++){
        auto* l=ready.lines.data()+circleSteps*ring;
        for(int i=0;i<circleSteps;i++){
            validatePoint(l[i].start,g.rows[0],ring+1);
            assert(!std::memcmp(&l[i].end,&l[(i+1)%circleSteps].start,sizeof(Point)));
        }
    }
    std::vector<Line> adjusted;
    StickRadii radii;
    RadiusPanel panel;
    const Radii custom{125,250};
    const Radii groupValues{170,290};
    radii.set(0,40,custom);
    assert(radii.get(0,20)==defaultRadii && radii.get(1,40)==defaultRadii);
    panel.open=true;
    panel.group=0;
    panel.id=40;
    panel.draft=groupValues;
    assert(displayedRadii(radii,panel,0,40,false)==groupValues);
    assert(displayedRadii(radii,panel,0,20,true)==defaultRadii);
    panel.applyToGroup=true;
    assert(displayedRadii(radii,panel,0,20,true)==groupValues);
    assert(!displayedRadii(radii,panel,0,20,false));
    assert(displayedRadii(radii,panel,1,40,true)==defaultRadii);
    panel.open=false;
    assert(displayedRadii(radii,panel,0,40,true)==custom);
    radii.setGroup(0,g,groupValues);
    assert(radii.get(0,20)==groupValues && radii.get(0,40)==groupValues);
    assert(radii.get(1,40)==defaultRadii);
    radii.set(0,40,custom);
    addGroup(adjusted,g,[&](unsigned id){return displayedRadii(radii,panel,0,id,id==40);});
    assert(adjusted.size()==ready.lines.size());
    assert(std::abs(adjusted[0].start.x-g.rows[0].x-1.25)<1e-10);
    assert(std::abs(adjusted[circleSteps].start.x-g.rows[0].x-2.50)<1e-10);
    adjusted.clear();
    addGroup(adjusted,g,[&](unsigned id){return displayedRadii(radii,panel,0,id,id!=33);});
    assert(adjusted.size()==4*circleSteps);
    assert(std::abs(adjusted[2*circleSteps].start.x-g.rows[1].x-1.70)<1e-10);
    buffer={static_cast<Line*>(reserveLines(32*sizeof(Line),32)),0,32};
    for(unsigned frameNo=1;frameNo<=2000;frameNo++){
        drawGrade(testSite);
        assert(!fault && calls==frameNo && allocations==2 && releases==1);
        assert(buffer.size==29+ready.lines.size() && buffer.capacity==256);
        for(int i=0;i<29;i++) assert(!std::memcmp(&buffer.data[i],&green,sizeof(Line)));
        assert(!std::memcmp(buffer.data+29,ready.lines.data(),ready.lines.size()*sizeof(Line)));
    }
    multiplayer=1;
    drawGrade(testSite);
    assert(buffer.size==29);
    multiplayer=0;
    setField(0x1a50,9);
    drawGrade(testSite);
    assert(buffer.size==29);
    setField(0x1a50,8);
    setField(0xa88,0);
    drawGrade(testSite);
    assert(buffer.size==29);
    setField(0xa88,1);
    ready.lines.clear();
    drawGrade(testSite);
    assert(buffer.size==29);
    g.road=false;
    g.length=1;
    g.mesh[0]={{0,1,2}};
    addGroup(ready.lines,g,select);
    assert(ready.lines.size()==circleSteps/2);
    for(auto& line:ready.lines){
        assert(line.start.x>=g.rows[0].x && line.start.z>=g.rows[0].z);
    }
    drawGrade(testSite);
    assert(buffer.size==29+circleSteps/2);
    freeLines(buffer.data,32);
    buffer={};
    Storage fail{[](size_t,size_t)->void*{return nullptr;},freeLines};
    assert(!append(buffer,ready.lines,fail) && !buffer.data && !buffer.size);
    assert(append(buffer,ready.lines,engineStorage));
    freeLines(buffer.data,32);
    assert(allocations==releases);
    std::puts("OK: Road, Pad, 2000 rebuilds, growth, original lines, visibility and allocation failure");
}
