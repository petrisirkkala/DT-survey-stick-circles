// Standalone x64 test. Exercise the real submission path with an isolated
// site and a mock line producer. No game instance or installed mod needed.
#include <cassert>
#include <cstdio>
#include <malloc.h>
#include "../src/survey.cpp"

namespace {
alignas(32) unsigned char storage[0x17000]{};
alignas(32) unsigned char gradeStorage[0x1000]{};
const uintptr_t testSite=reinterpret_cast<uintptr_t>(storage);
const uintptr_t testGrade=reinterpret_cast<uintptr_t>(gradeStorage);
unsigned calls=0, allocations=0, releases=0;
int multiplayer=0;
const Line green{{98,8,154,154},{99,8,153,153},{.3f,.7f,.32f,1},{.3f,.7f,.32f,1}};
LineBuffer& buffer=*new (gradeStorage+bufferOffset) LineBuffer{};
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
template<typename T> void setField(size_t offset,T value){
    std::memcpy(storage+offset,&value,sizeof value);
}
template<typename T> void setGradeField(size_t offset,T value){
    std::memcpy(gradeStorage+offset,&value,sizeof value);
}
void validatePoint(Point p,const Row& row,double radius){
    assert(std::abs(std::hypot(p.x-row.x,p.z-row.z)-radius)<1e-10);
    assert(p.y==row.mark && p.pad==p.z);
}
bool deleteTestSave(const void* path,void*){
    std::array<wchar_t,4096> name{};
    assert(copyRemovedPath(path,name));
    return DeleteFileW(name.data())!=0;
}

void checkRadiiPersistence(const Group& sticks){
    Survey view{};
    view.groups[0]=sticks;
    view.groups[1]=sticks;  // IDs collide across groups.
    StickRadii source;
    StickRadii modal;
    modal.lastApplied=Radii{170,340};
    modal.initializePlacement(0,40);
    assert(!modal.visible(0,40) && modal.get(0,40)==Radii({170,340}));
    assert(modal.toggle(0,20));
    modal.lastApplied=Radii{200,400};
    modal.initializePlacement(1,33);
    assert(modal.visible(1,33) && modal.get(1,33)==Radii({200,400}));
    assert(!modal.toggle(0,20));
    modal.initializePlacement(1,40);
    assert(!modal.visible(1,40));
    assert(modal.toggle(0,20) && modal.get(0,20)==Radii({170,340}));
    assert(modal.toggle(0,33) && modal.get(0,33)==Radii({200,400}));
    source.hiddenGroups=0b101;
    source.set(0,40,{125,250});
    source.set(1,40,{175,275});
    source.setGroup(0,sticks,{110,210});
    source.set(0,40,{125,250});
    source.setVisible(0,40,true);
    source.setVisible(1,20,true);
    auto save=std::filesystem::absolute("build")/
        (L"test-radii-"+std::to_wstring(GetCurrentProcessId())+L"-\u00e4.save");
    const auto path=radiiFileFor(reinterpret_cast<const char*>(save.u8string().c_str()));
    assert(path==std::filesystem::path(save.wstring()+L".stick-circles.tsv"));
    std::ofstream testSave(save,std::ios::binary);
    testSave<<"test fixture";
    testSave.close();
    assert(writeRadiiFile(path,source,view));
    StickRadii loaded;
    assert(readRadiiFile(path,loaded,view));
    assert(loaded.hiddenGroups==0b101);
    assert(loaded.get(0,40)==Radii({125,250}) && loaded.get(0,20)==Radii({110,210}));
    assert(loaded.get(1,40)==Radii({175,275}) && loaded.get(1,20)==defaultRadii);
    assert(loaded.visible(0,40) && loaded.visible(1,20));
    assert(!loaded.visible(0,20) && !loaded.visible(1,40));
    // Existing saves can contain a hidden bit for a group with no sticks.
    view.site=testSite;
    selectVisibilitySite(testSite);
    hiddenGroupMask=loaded.hiddenGroups;
    clearEmptyHiddenGroups(testSite,view);
    assert(visibilityDirty && hiddenGroupMask==0b001);
    loaded.hiddenGroups=hiddenGroupMask;
    assert(writeRadiiFile(path,loaded,view));
    StickRadii repaired;
    assert(readRadiiFile(path,repaired,view) && repaired.hiddenGroups==0b001);
    assert(repaired.visible(0,40) && repaired.visible(1,20));
    selectVisibilitySite(0);
    view.groups[0].rows[0].mark+=1.f;
    assert(readRadiiFile(path,loaded,view) && loaded.get(0,40)==Radii({125,250}));
    view.groups[0].rows[0].x+=1.f;
    assert(readRadiiFile(path,loaded,view) && loaded.get(0,40)==defaultRadii);
    assert(!loaded.visible(0,40) && loaded.visible(1,20));
    source.setVisible(1,20,false);
    assert(writeRadiiFile(path,source,view));
    assert(readRadiiFile(path,loaded,view) && !loaded.visible(1,20));
    assert(loaded.get(1,40)==Radii({175,275}));

    // Generate the old row with the same float precision as the writer.
    std::ostringstream oldFile;
    oldFile.imbue(std::locale::classic());
    oldFile<<"survey-stick-circles 1\r\n1\t40\t"
           <<std::setprecision(std::numeric_limits<float>::max_digits10)
           <<sticks.rows[0].x<<'\t'<<sticks.rows[0].z<<"\t175\t275\r\n";
    std::istringstream legacy(oldFile.str());
    assert(decodeRadii(legacy,loaded,view));
    assert(loaded.get(1,40)==Radii({175,275}) && !loaded.visible(1,40));
    assert(loaded.hiddenGroups==0);
    std::istringstream malformed("survey-stick-circles 1\n0 40 100 150 1 8000\n");
    assert(!decodeRadii(malformed,loaded,view));
    assert(loaded.get(1,40)==Radii({175,275}));
    std::istringstream version2("survey-stick-circles 2\n");
    assert(decodeRadii(version2,loaded,view) && loaded.hiddenGroups==0);

    struct PathView {const wchar_t* name; size_t length;};
    const auto full=save.wstring();
    PathView input{full.c_str(),full.size()};
    originalRemoveSave=reinterpret_cast<void*>(+[](const void*,void*){return false;});
    assert(!removeSaveAndRadii(&input,nullptr) && std::filesystem::exists(path));
    originalRemoveSave=reinterpret_cast<void*>(&deleteTestSave);
    assert(removeSaveAndRadii(&input,nullptr));
    assert(!std::filesystem::exists(save) && !std::filesystem::exists(path));
}
}

int main(){
    const PauseMap pauseMap{{10,20},{200,100},.5f,-20,40,400,400};
    NativePoint marker{};
    assert(pauseMap.project(30,60,3,marker) && marker.x==30 && marker.y==40);
    assert(!pauseMap.project(-10,20,3,marker));  // The marker would cross the map edge.
    assert(!pauseMap.project(40,222,3,marker));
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
    visibilityHooks=true;
    selectVisibilitySite(testSite);
    visibilityReady=true;
    hiddenGroupMask=0b100;
    assert(!groupHidden(testSite,0) && groupHidden(testSite,2) && !groupHidden(testSite+1,2));
    setField(gradeStateOffset,testGrade);
    setGradeField(0x460,2);
    setGradeField(0x464,20);
    setGradeField(editedGroupOffset,1);
    setGradeField(editedIdOffset,40);
    clearHiddenTargets(testSite);
    assert(field<int>(testGrade,0x460)==-1 && field<unsigned>(testGrade,0x464)==0);
    assert(field<int>(testGrade,editedGroupOffset)==1 && field<unsigned>(testGrade,editedIdOffset)==40);
    alignas(32) unsigned char items[2*0x120]{};
    unsigned kind=6;
    std::memcpy(items+0x120+0x70,&kind,sizeof kind);
    auto* queued=new (storage+0x124a0) StickDrawItems{items,2,2};
    assert(!omitShaft(testSite,queued,testSite+groupColourOffset) && queued->count==2);
    assert(omitShaft(testSite,queued,testSite+groupColourOffset+2*12) && queued->count==1);
    assert(!omitShaft(testSite,queued,testSite+groupColourOffset+2*12) && queued->count==1);
    // Removing a hidden group releases its placement lock and schedules a save.
    hiddenGroupMask=0b110;
    visibilityDirty=false;
    assert(!clearGroupHidden(testSite+1,2) && !visibilityDirty);
    assert(clearGroupHidden(testSite,2) && visibilityDirty);
    assert(!groupHidden(testSite,2) && groupHidden(testSite,1));
    placementOriginals[0]=reinterpret_cast<void*>(+[](uintptr_t,void*){return true;});
    setGradeField(selectedGroupOffset,2u);
    assert(canPlaceVisibleStick<0>(testSite,nullptr));
    visibilityDirty=false;
    assert(!clearGroupHidden(testSite,2) && !visibilityDirty);
    // A loaded orphan bit for an empty group must self-heal without unhiding
    // another nonempty group, and an unrelated site's snapshot is ignored.
    Survey visibilityView{};
    visibilityView.site=testSite+1;
    visibilityView.groups[1].count=1;
    hiddenGroupMask=0b110;
    clearEmptyHiddenGroups(testSite,visibilityView);
    assert(hiddenGroupMask==0b110 && !visibilityDirty);
    visibilityView.site=testSite;
    clearEmptyHiddenGroups(testSite,visibilityView);
    assert(hiddenGroupMask==0b010 && visibilityDirty);
    selectVisibilitySite(0);
    engineStorage={reserveLines,freeLines};
    originalBuild=reinterpret_cast<void*>(&original);
    setField(gradeToolOffset,1);
    setGradeField(revisionOffset,8);
    setGradeField(selectedGroupOffset,0u);
    Group g{};
    g.road=true;
    g.count=3;
    g.rows[0]={99.453f,153.942f,8.32f,8.32f,0,40};
    g.rows[1]={100.453f,153.942f,8.30f,8.30f,0,20};
    g.rows[2]={99.453f,154.942f,8.27f,8.27f,0,33};
    checkRadiiPersistence(g);
    ready.site=testSite;
    ready.revision=8;
    ready.group=0;
    auto select=[](unsigned id)->std::optional<Radii>{
        if(id==40) return defaultRadii;
        return {};
    };
    addGroup(ready.lines,g,select);
    assert(ready.lines.size()==2*circleSteps);
    for(int ring=0;ring<2;ring++){
        auto* l=ready.lines.data()+circleSteps*ring;
        for(int i=0;i<circleSteps;i++){
            validatePoint(l[i].start,g.rows[0],defaultRadii[ring]/100.0);
            assert(!std::memcmp(&l[i].end,&l[(i+1)%circleSteps].start,sizeof(Point)));
        }
    }
    g.length=2;
    g.edges[0]={2,0};
    g.edges[1]={0,1};
    const auto& center=g.rows[0];
    for(bool road : {true,false}){
        Group guideGroup=g;
        guideGroup.road=road;
        constexpr size_t stride=1+18; // One 4.5 m ray and its quarter-metre ticks.
        for(unsigned prior : {0u,999u,40u,guideGroup.rows[2].id}){
            std::vector<Line> angleGuides;
            addPlacementGuides(angleGuides,guideGroup,40,300,prior);
            assert(angleGuides.size()==4*stride);
            assert(std::abs(angleGuides[0].end.x-center.x)<1e-10);
            assert(std::abs(angleGuides[0].end.z-center.z+4.5)<1e-10);
            assert(std::abs(angleGuides[stride].end.x-center.x-4.5)<1e-10);
            assert(std::abs(angleGuides[2*stride].end.z-center.z-4.5)<1e-10);
            assert(std::abs(angleGuides[3*stride].end.x-center.x+4.5)<1e-10);
        }
    }
    Group previous=g;
    previous.count=2;
    previous.next=41;
    g.rows[2].id=41;
    assert(changedStick(previous,g)==41);
    g.rows[2].id=33;
    previous=g;
    previous.next=g.next=41;
    g.rows[1].mark+=.02f;
    assert(changedStick(previous,g)==20);
    g=previous;
    assert(changedStick(previous,g)==0);
    g.length=0;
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
    setGradeField(selectedGroupOffset,1u);
    drawGrade(testSite);
    assert(buffer.size==29);
    setGradeField(selectedGroupOffset,0u);
    drawGrade(testSite);
    assert(buffer.size==29+ready.lines.size());
    multiplayer=1;
    drawGrade(testSite);
    assert(buffer.size==29);
    multiplayer=0;
    setGradeField(revisionOffset,9);
    drawGrade(testSite);
    assert(buffer.size==29);
    setGradeField(revisionOffset,8);
    setField(gradeToolOffset,0);
    drawGrade(testSite);
    assert(buffer.size==29);
    setField(gradeToolOffset,1);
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
