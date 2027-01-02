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
    assert(focus==PanelItem::group);
    assert(movePanelFocus(focus,0,1,false)==PanelItem::group);
    assert(movePanelFocus(PanelItem::group,1,0,true)==PanelItem::tabs);
    assert(movePanelFocus(PanelItem::tabs,1,0,false)==PanelItem::orange);
    assert(movePanelFocus(PanelItem::orange,-1,0,false)==PanelItem::tabs);
    WORD previousDirection=0;
    ULONGLONG repeatAt=0;
    assert(padHorizontalStep(XINPUT_GAMEPAD_DPAD_RIGHT,1,100,previousDirection,repeatAt,true)==1);
    assert(padHorizontalStep(XINPUT_GAMEPAD_DPAD_RIGHT,1,499,previousDirection,repeatAt,true)==0);
    assert(padHorizontalStep(XINPUT_GAMEPAD_DPAD_RIGHT,1,500,previousDirection,repeatAt,true)==1);
    assert(padHorizontalStep(XINPUT_GAMEPAD_DPAD_RIGHT,1,550,previousDirection,repeatAt,true)==0);
    assert(padHorizontalStep(0,0,560,previousDirection,repeatAt,true)==0);
    assert(padHorizontalStep(XINPUT_GAMEPAD_DPAD_LEFT,-1,561,previousDirection,repeatAt,true)==-1);
    assert(stepOpacity(100,-1)==90 && stepOpacity(90,1)==100 && stepOpacity(10,-1)==10);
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
    assert(std::string(stickColourName(1.f,.1f,.1f))=="red");
    assert(std::string(stickColourName(.1f,1.f,.1f))=="green");
    assert(std::string(stickColourName(.1f,.1f,1.f))=="blue");
    assert(std::string(stickColourName(1.f,1.f,.1f))=="yellow");
    assert(std::string(stickColourName(1.f,.45f,.1f))=="orange");
    assert(std::string(stickColourName(.5f,.5f,.5f))=="grey");
    assert(!stickColourName(2.f,.1f,.1f));
    int cm=0;
    assert(parseRadius("1,25",cm) && cm==125);
    assert(parseRadius("2.50",cm) && cm==250);
    assert(!parseRadius("nan",cm) && !parseRadius("51",cm));
    assert(parseRadius("0",cm) && cm==0);
    assert(std::string(guideBindings[2].initial)=="R");
    assert(RadiusPanel::moveBindingFocus(8,0,1,true)==9);
    assert(RadiusPanel::moveBindingFocus(0,0,-1,true)==26);
    assert(RadiusPanel::moveBindingFocus(8,0,1,false)==0);
    assert(RadiusPanel::moveBindingFocus(2,1,0,false)==11);
    assert(parseEditPad("A")==XINPUT_GAMEPAD_A && parseEditPad("Back")==XINPUT_GAMEPAD_BACK);
    assert(parseEditPad("unknown")==XINPUT_GAMEPAD_A);
    std::istringstream roleSource("[[joystick]]\nmodel = \"VID_06A3&PID_0255\"\npath = \"ABC\"\nkind = \"right stick\"\n");
    gameJoyRoles=readJoyRoles(roleSource);
    assert(gameJoyRoles.size()==1 && gameJoyRoles[0].name=="right");
    JoyDevice roleDevice{}; roleDevice.path="abc";
    assert(roleForJoystick(roleDevice)=="right");
    gameJoyRoles.clear();
    std::string_view jid; unsigned jb=0;
    assert(decodeJoy("0123456789abcdef0123456789abcdef:23",jid,jb)&&jb==23);
    assert(!decodeJoy("0123456789abcdef0123456789abcdef:128",jid,jb));
    assert(parseEditPad("none")==0 && parseEditPad("Y")==XINPUT_GAMEPAD_Y);
    assert(!canRemoveBinding(2,false) && canRemoveBinding(2,true) && canRemoveBinding(1,false));
    assert(configuredEditPadDown(XINPUT_GAMEPAD_A,XINPUT_GAMEPAD_A));
    assert(!configuredEditPadDown(XINPUT_GAMEPAD_BACK,XINPUT_GAMEPAD_A));
    assert(configuredEditPadDown(XINPUT_GAMEPAD_BACK,XINPUT_GAMEPAD_BACK));
    assert(keyBindingFor(ImGuiKey_R,false,false,false).value=="R");
    assert(keyBindingFor(ImGuiKey_CapsLock,false,false,false).value=="CapsLock");
    assert(keyBindingFor(ImGuiKey_C,true,true,false).value=="Ctrl+Alt+C");
    assert(keyBindingFor(ImGuiKey_F12,false,false,true).chip=="Shift+F12");
    assert(keyBindingFor(ImGuiKey_Escape,false,false,false).value.empty());
    assert(sharedBindingWarning(0,{"R","R","Caps"}).find("Stick preview")!=std::string::npos);
    assert(sharedBindingWarning(1,{"Ctrl+Alt+C","R","R"}).find("different mode")!=std::string::npos);
    assert(sharedBindingWarning(0,{"","R","R"}).empty());
    assert(stagingDefaultUse("R") && std::string(stagingDefaultUse("R")).find("Switch attachment")!=std::string::npos);
    assert(!stagingDefaultUse("Ctrl+Alt+C"));

    assert(adjustment==5 && stepRadius(15,-1)==10 && stepRadius(0,1)==5);
    assert(stepRadius(5,-1)==0 && stepRadius(20,1)==25 && stepRadius(25,-1)==20);
    assert(stepRadius(23,1)==25 && stepRadius(23,-1)==20 && stepRadius(5000,1)==5000);
    assert(stepRadius(0,-1)==0 && stepRadius(23,0)==23);
    assert(parseRadius("0.05",cm) && cm==5);
    assert(!parseRadius("0.04",cm) && !parseRadius("1,2.3",cm));
    MLApi fake{};
    fake.Session=[](int*){return multiplayer;};
    fake.Log=[](const char*,const char*,...){};
    api=&fake;
    // Draw the real binding table for defaults and modified bindings.
    // The disabled/style stacks must balance, even when reset is hidden.
    fake.Setting=[](const char*,const char* name,char* out,int n){
        for(const auto& item:guideBindings) if(!std::strcmp(item.setting,name)){
            std::snprintf(out,size_t(n),"%s",item.initial); return 1;
        }
        return 0;
    };
    fake.KeyName=[](const char*,const char* name,char* out,int n){
        for(const auto& item:guideBindings) if(!std::strcmp(item.setting,name)){
            std::snprintf(out,size_t(n),"%s",item.initial); return 1;
        }
        return 0;
    };
    {
        auto* ctx=ImGui::CreateContext();
        auto& io=ImGui::GetIO(); io.IniFilename=nullptr; io.DisplaySize=ImVec2(1920,1080); io.DeltaTime=1.0f/60;
        unsigned char* pixels=nullptr; int width=0,height=0;
        io.Fonts->GetTexDataAsRGBA32(&pixels,&width,&height);
        io.Fonts->SetTexID(1);
        RadiusPanel menu; menu.openBindings();
        for(unsigned pass=0;pass<3;++pass){
            if(pass==1) editPadBinding=XINPUT_GAMEPAD_BACK;
            if(pass==2) joyBinding[0]="0123456789abcdef0123456789abcdef:23";
            ImGui::NewFrame();
            const auto disabled=ctx->DisabledStackSize;
            menu.drawBindings(0,0,0,false,false);
            assert(ctx->DisabledStackSize==disabled);
            ImGui::Render();
        }
        editPadBinding=defaultEditPad; joyBinding[0].clear();
        ImGui::DestroyContext(ctx);
    }

    nativeInputOriginals[0]=reinterpret_cast<void*>(+[](uintptr_t,uintptr_t,uint8_t,uint8_t,uintptr_t,int){return .75f;});
    nativeInputGateReady=true;
    panelSite=0; assert(modalInputValue<0>(0,0,0,0,0,0)==.75f);
    panelSite=testSite; assert(modalInputValue<0>(0,0,0,0,0,0)==0.f);
    panelSite=0; nativeInputGateReady=false;
    visibilityHooks=true;
    selectVisibilitySite(testSite);
    visibilityReady=true;
    hiddenGroupMask=0b100;
    assert(!groupHidden(testSite,0) && groupHidden(testSite,2) && !groupHidden(testSite+1,2));
    hideFeatureEnabled=false;
    assert(!groupHidden(testSite,2) && hiddenGroupMask==0b100);
    hideFeatureEnabled=true;
    assert(groupHidden(testSite,2));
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
    // Optional short Interact uses the native Done callback, not a direct state write.
    selectVisibilitySite(0);
    setField(gradeToolOffset,1);
    setGradeField(selectedGroupOffset,1u);
    setGradeField(editedGroupOffset,1u);
    setGradeField(editedIdOffset,40u);
    controllerReady=true;
    editToggleReady=true;
    editOriginals[1]=reinterpret_cast<void*>(+[](uintptr_t site){
        assert(site==testSite);
        setGradeField(editedGroupOffset,0xffffffffu);
        setGradeField(editedIdOffset,0u);
    });
    assert(!finishShortInteract(testSite,false));
    editToggleEnabled=true;
    assert(!finishShortInteract(testSite,true));
    panelSite=testSite;
    assert(!finishShortInteract(testSite,false));
    panelSite=0;
    multiplayer=1;
    assert(!finishShortInteract(testSite,false));
    multiplayer=0;
    assert(finishShortInteract(testSite,false));
    assert(!finishShortInteract(testSite,false));
    editToggleEnabled=false;
    editToggleReady=false;
    controllerReady=false;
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
    assert(savedCircleDetail(0,20,1440,60)==0);
    assert(savedCircleDetail(5,20,1440,60)==12);
    assert(savedCircleDetail(300,2,1440,60)==96);
    assert(savedCircleDetail(300,200,1440,60)==12);
    {
        std::vector<Line> lod;
        addArc(lod,g.rows[0],0,turn,Radii{150,300},{12,24});
        assert(lod.size()==36);
        assert(lod[11].end.x==lod[0].start.x && lod[11].end.z==lod[0].start.z);
        assert(lod[35].end.x==lod[12].start.x && lod[35].end.z==lod[12].start.z);
    }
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
    GuideSettings defaults, customSettings;
    assert(decodeGuideSettings(encodeGuideSettings(defaults),customSettings) && customSettings==defaults);
    assert(!decodeGuideSettings("1 2 0 0 150 300 0 1 2 100",customSettings));
    GuideSettings legacySettings;
    assert(decodeGuideSettings("1 1 1 1 150 300 0 1 2 100",legacySettings) && legacySettings==defaults);
    customSettings.outline=false;
    customSettings.editToggle=true;
    customSettings.ruler=false;
    customSettings.previewRings=false;
    customSettings.hiding=false;
    customSettings.defaults={120,400};
    customSettings.colours={3,4,5};
    customSettings.opacity=50;
    GuideSettings decoded;
    assert(decodeGuideSettings(encodeGuideSettings(customSettings),decoded) && decoded==customSettings);
    std::vector<Line> previewLines;
    addDynamicPlacementGuides(previewLines,g,40,300,defaultRadii,0,99.453,150.0,2.27);
    assert(!previewLines.empty());
    Press previewGesture{};
    assert(previewGesture.update(true,true,1,0,0,1000)==Gesture::none);
    assert(previewGesture.update(false,true,1,0,0,1100)==Gesture::tap);
    assert(previewGesture.update(true,true,1,0,0,1200)==Gesture::none);
    assert(previewGesture.update(true,true,1,0,0,1699)==Gesture::none);
    assert(previewGesture.update(true,true,1,0,0,1700)==Gesture::hold);
    assert(previewGesture.update(true,true,1,0,0,2200)==Gesture::none);
    assert(previewGesture.update(false,true,1,0,0,2300)==Gesture::none);
    assert(placementPreviewMode.load()==PlacementPreviewMode::reverse);
    assert(nextPreviewMode(PlacementPreviewMode::off)==PlacementPreviewMode::crosshair);
    assert(nextPreviewMode(PlacementPreviewMode::crosshair)==PlacementPreviewMode::segment);
    assert(nextPreviewMode(PlacementPreviewMode::segment)==PlacementPreviewMode::reverse);
    assert(nextPreviewMode(PlacementPreviewMode::reverse)==PlacementPreviewMode::off);
    Group segmentGroup{};
    segmentGroup.count=2;
    segmentGroup.rows[0]=Row{0,0,0,0,0,1};
    segmentGroup.rows[1]=Row{3,0,4,4,0,2};
    std::vector<Line> segmentLines;
    addSegmentGuide(segmentLines,segmentGroup,1,2,100,100);
    assert(segmentLines.size()==21);
    assert(std::abs(segmentLines[0].end.x-3)<1e-10 && std::abs(segmentLines[0].end.y-4.02)<1e-10);
    for(size_t i=1;i<segmentLines.size();++i){
        const auto& tick=segmentLines[i];
        assert(std::abs(std::hypot(tick.start.x,tick.start.y-.02)-i*.25)<1e-10);
        assert(std::abs(tick.start.x-tick.end.x)<1e-10);
    }
    segmentLines.clear();
    addSegmentGuide(segmentLines,segmentGroup,1,1,0,0);
    assert(segmentLines.empty());
    addSegmentGuide(segmentLines,segmentGroup,999,2,0,0);
    assert(segmentLines.empty());
    Group neighbourGroup{};
    neighbourGroup.count=4;
    neighbourGroup.rows[0]=Row{0,0,0,0,0,1};
    neighbourGroup.rows[1]=Row{1,0,0,0,0,2};
    neighbourGroup.rows[2]=Row{0,1,0,0,0,3};
    neighbourGroup.rows[3]=Row{1,1,0,0,0,4};
    neighbourGroup.road=true;
    neighbourGroup.length=3;
    neighbourGroup.edges[0]={0,1};
    neighbourGroup.edges[1]={1,2};
    neighbourGroup.edges[2]={2,3};
    std::vector<Line> neighbours;
    addNeighbourGuides(neighbours,neighbourGroup,2,100,100);
    assert(neighbours.size()==11);
    neighbourGroup.road=false;
    neighbourGroup.length=2;
    neighbourGroup.mesh[0]=Triangle{{0,1,2}};
    neighbourGroup.mesh[1]=Triangle{{1,3,2}};
    neighbours.clear();
    addNeighbourGuides(neighbours,neighbourGroup,2,100,100);
    assert(neighbours.size()==16);
    neighbours.clear();
    addNeighbourGuides(neighbours,neighbourGroup,1,100,100);
    assert(neighbours.size()==10);
    // Two connected rays separated by less than 15 degrees: nearest wins.
    neighbourGroup.rows[0]=Row{0,0,0,0,0,1};
    neighbourGroup.rows[1]=Row{1,0,0,0,0,2};
    neighbourGroup.rows[2]=Row{2,.1f,0,0,0,3};
    neighbourGroup.rows[3]=Row{0,1,0,0,0,4};
    neighbourGroup.mesh[0]=Triangle{{0,1,2}};
    neighbourGroup.mesh[1]=Triangle{{0,2,3}};
    neighbours.clear();
    addNeighbourGuides(neighbours,neighbourGroup,1,100,100);
    assert(neighbours.size()==10);
    assert(neighbours[0].end.x==1 && neighbours[0].end.z==0);
    assert(neighbours[5].end.x==0 && neighbours[5].end.z==1);
    neighbours.clear();
    addNeighbourGuides(neighbours,neighbourGroup,1,100,100,true);
    assert(neighbours.size()==10);
    assert(neighbours[0].start.x==1 && neighbours[0].end.x==0);
    assert(neighbours[5].start.z==1 && neighbours[5].end.z==0);
    assert(std::abs(neighbours[1].start.x-.75)<1e-10);
    Group ghostGroup{};
    ghostGroup.count=1;
    ghostGroup.rows[0]=Row{0,0,0,0,0,1};
    const Row ghost{3,0,4,4,0,0};
    std::vector<Line> ghostLines;
    addGhostGuides(ghostLines,ghostGroup,ghost,100,100,false);
    assert(ghostLines.size()==21 && ghostLines[0].start.x==3 && ghostLines[0].end.x==0);
    ghostLines.clear();
    addGhostGuides(ghostLines,ghostGroup,ghost,100,100,true);
    assert(ghostLines.size()==21 && ghostLines[0].start.x==0 && ghostLines[0].end.x==3);
    assert(std::abs(ghostLines[0].end.y-4.02)<1e-10);
    // No committed candidate ID or count changes.
    assert(ghostGroup.count==1 && ghost.id==0);
    assert(formatSegmentLength(5.)=="5.00 m");
    assert(formatSegmentLength(1.047)=="1.05 m");
    assert(labelFacingSign({0,-1},0,-1,1,0)==1);
    assert(labelFacingSign({0,-1},0,1,-1,0)==-1);
    assert(labelFacingSign({0,-1},1,0,0,1)==1);
    assert(labelOverlaps({0,1,0,1},{.8,1.8,.8,1.8}));
    assert(!labelOverlaps({0,1,0,1},{2,3,2,3}));
    std::vector<SegmentLabel> labelRequests{{ghost,2,0,3,0,-4./3,.85,"5.00 m",true}};
    std::vector<Line> singleLabel,duplicateLabels;
    renderSegmentLabels(singleLabel,labelRequests);
    labelRequests.push_back(labelRequests.front());
    renderSegmentLabels(duplicateLabels,labelRequests);
    assert(!singleLabel.empty() && duplicateLabels.size()==singleLabel.size());
    std::vector<SegmentLabel> forwardLabels,reverseLabels;
    std::vector<Line> measures;
    addSegmentBetweenRows(measures,&ghostGroup.rows[0],&ghost,1,0,40000,&forwardLabels);
    addSegmentBetweenRows(measures,&ghost,&ghostGroup.rows[0],1,0,40000,&reverseLabels);
    assert(forwardLabels.back().total && forwardLabels.back().anchor.x==3);
    assert(reverseLabels.back().total && reverseLabels.back().anchor.x==0);
    ghostLines.clear();
    addGhostGuides(ghostLines,ghostGroup,ghost,ghost.x,ghost.z,true);
    assert(ghostLines.size()>21);
    // Exact label is visible even on a segment shorter than one metre.
    const Row shortGhost{.5f,0,0,0,0,0};
    ghostLines.clear();
    addGhostGuides(ghostLines,ghostGroup,shortGhost,shortGhost.x,shortGhost.z,true);
    assert(ghostLines.size()>3);
    // Real 3D angle, not its horizontal projection.
    assert(std::abs(angleDegrees({1,1,0},{1,-1,0})-90)<1e-10);
    assert(std::abs(angleDegrees({1,2,3},{-1,-2,-3})-180)<1e-6);
    assert(angleDegrees({0,0,0},{1,0,0})<0);
    const Row angleCenter{0,0,0,0,0,1};
    const Row angleA{2,0,0,0,0,2}, angleB{0,2,0,0,0,3}, angleC{-2,0,0,0,0,4};
    std::vector<Line> angleLines;
    std::vector<SegmentLabel> angleLabels;
    addAngleGuide(angleLines,angleCenter,angleA,angleB,0,0,{0,1},angleLabels);
    assert(angleLines.size()==2 && angleLabels.size()==1 && angleLabels[0].text=="f 90d" && angleLabels[0].secondary=="t 0d");
    angleLines.clear(); angleLabels.clear();
    addAngleGuide(angleLines,angleCenter,angleA,angleC,0,0,{0,1},angleLabels);
    assert(angleLines.size()==4 && angleLabels[0].text=="f 180d");
    angleLines.clear(); angleLabels.clear();
    const Row angleD{2,2,0,0,0,5};
    addAngleGuide(angleLines,angleCenter,angleA,angleD,0,0,{0,1},angleLabels);
    assert(angleLines.size()==6 && angleLabels[0].text=="f 45d");
    assert(std::abs(gradeChangeDegrees({1,1,0},{-1,-1,0}))<1e-10);
    assert(std::abs(gradeChangeDegrees({1,1,0},{-1,1,0})-90)<1e-10);
    assert(std::abs(gradeChangeDegrees({1,-1,0},{-1,-1,0})+90)<1e-10);
    angleLines.clear(); angleLabels.clear();
    const Row uphillA{2,0,2,2,0,6}, uphillB{-2,0,2,2,0,7};
    addAngleGuide(angleLines,angleCenter,uphillA,uphillB,0,0,{0,1},angleLabels);
    assert(angleLines.size()==4 && angleLabels[0].text=="f 180d" && angleLabels[0].secondary=="t +90d");
    assert(std::abs(angleLines.front().start.y-.57)<1e-10);
    assert(std::abs(angleLines.back().end.y-.57)<1e-10 && std::abs(angleLines.back().end.x+.55)<1e-10);
    angleLines.clear(); angleLabels.clear();
    const Row downhillB{0,2,-1,-1,0,8};
    addAngleGuide(angleLines,angleCenter,uphillA,downhillB,0,0,{0,1},angleLabels);
    assert(angleLines.size()==2);
    assert(std::abs(angleLines.front().start.y-.57)<1e-10);
    assert(std::abs(angleLines.back().end.y-(-.255))<1e-10);
    assert(std::abs(angleLines.front().end.y-angleLines.back().start.y)<1e-10);
    PlacementPlaneFilter heightFilter;
    assert(heightFilter.sample(1,1000,10)==10);
    const double smoother=heightFilter.sample(1,1100,11);
    assert(smoother>10 && smoother<11);
    PlacementPlaneFilter fasterFilter;
    fasterFilter.sample(1,1000,10);
    fasterFilter.sample(1,1050,11);
    assert(std::abs(fasterFilter.sample(1,1100,11)-smoother)<1e-10);
    assert(heightFilter.sample(2,1150,5)==5);
    heightFilter.reset();
    assert(heightFilter.sample(2,1200,12)==12);
    auto shifted=previewLines;
    addPlacementGuides(shifted,g,40,300,0,2.27);
    const auto unshifted=shifted;
    const auto* stick=std::find_if(g.rows,g.rows+g.count,[](const Row& r){return r.id==40;});
    assert(stick!=g.rows+g.count);
    movePlacementPlane(shifted,g,40,stick->mark-3.0);
    for(size_t i=0;i<shifted.size();++i){
        for(const auto pair:{std::pair{shifted[i].start,unshifted[i].start},std::pair{shifted[i].end,unshifted[i].end}}){
            assert(pair.first.x==pair.second.x && pair.first.z==pair.second.z);
            assert(std::abs(pair.first.y-pair.second.y+2.98)<1e-10);
        }
    }
    std::vector<Line> dashes;
    addPlacementCircle(dashes,g.rows[0],1.5,0);
    assert(dashes.size()==placementDashCount(1.5));
    std::vector<Line> distantDashes;
    addPlacementCircle(distantDashes,g.rows[0],12.0,0);
    assert(distantDashes.size()==placementDashCount(12.0));
    assert(distantDashes.size()>dashes.size()*7);
    for(const auto* circle:{&dashes,&distantDashes}){
        for(const auto& line:*circle){
            const double length=std::hypot(line.end.x-line.start.x,line.end.z-line.start.z);
            assert(std::abs(length-placementDashLength)<.001);
        }
    }
    std::vector<Line> tinyDashes;
    addPlacementCircle(tinyDashes,g.rows[0],.05,0);
    assert(!tinyDashes.empty());
    addPlacementCircle(tinyDashes,g.rows[0],0,0);
    for(size_t i=0;i<dashes.size();++i){
        for(const auto& point:{dashes[i].start,dashes[i].end}){
            assert(std::abs(std::hypot(point.x-g.rows[0].x,point.z-g.rows[0].z)-1.5)<1e-10);
            assert(std::abs(point.y-(g.rows[0].mark+.02))<1e-10 && point.pad==point.z);
        }
        assert(std::memcmp(&dashes[i].end,&dashes[(i+1)%dashes.size()].start,sizeof(Point))!=0);
    }
    circleHint=circleHintState(1,40,true);
    assert(circlesShownFor(1,40) && !circlesShownFor(0,40) && !circlesShownFor(1,41));
    circleHint=circleHintState(1,40,false);
    assert(!circlesShownFor(1,40));
    circleHint=0;
    std::vector<Line> zeroInner,zeroOuter,zeroBoth;
    addArc(zeroInner,g.rows[0],0,turn,Radii{0,300});
    addArc(zeroOuter,g.rows[0],0,turn,Radii{150,0});
    addArc(zeroBoth,g.rows[0],0,turn,Radii{0,0});
    assert(zeroInner.size()==circleSteps && zeroOuter.size()==circleSteps && zeroBoth.empty());
    assert(sameColour(zeroInner[0].from,ringColour(1)) && sameColour(zeroOuter[0].from,ringColour(0)));
    std::vector<Line> onePattern;
    addDynamicPlacementGuides(onePattern,g,40,300,Radii{0,300},0,99.453,150.0,2.27);
    unsigned yellowCount=0;
    for(const auto& line:onePattern){
        assert(guideColourIndex(line.from)!=0);
        if(guideColourIndex(line.from)==1) ++yellowCount;
    }
    assert(yellowCount>0);
    auto pattern=[](Radii radii,double maxDistance){
        std::vector<std::pair<int,unsigned>> result;
        repeatPlacementRings(radii,maxDistance,[&](int cm,unsigned ring){result.emplace_back(cm,ring);});
        return result;
    };
    using Pattern=std::vector<std::pair<int,unsigned>>;
    assert(pattern({100,250},7.5)==Pattern({{100,0},{250,1},{350,0},{500,1},{600,0},{750,1}}));
    assert(pattern({250,100},7.5)==Pattern({{100,1},{250,0},{350,1},{500,0},{600,1},{750,0}}));
    assert(pattern({150,300},6)==Pattern({{150,0},{300,1},{450,0},{600,1}}));
    assert(pattern({300,150},6)==Pattern({{150,1},{300,0},{450,1},{600,0}}));
    assert(pattern({300,300},12)==Pattern({{300,0},{600,0},{900,0},{1200,0}}));
    assert(pattern({0,300},12)==Pattern({{300,1},{600,1},{900,1},{1200,1}}));
    assert(pattern({0,0},12).empty());
    std::vector<Line> equal;
    addArc(equal,g.rows[0],0,turn,Radii{300,300});
    assert(equal.size()==circleSteps);
    auto noPreview=previewLines;
    applyGuideSettings(noPreview,customSettings,true);
    assert(noPreview.empty());
    auto ringsOnly=previewLines;
    customSettings.previewRings=true;
    applyGuideSettings(ringsOnly,customSettings,true);
    assert(!ringsOnly.empty() && ringsOnly.size()<previewLines.size());
    for(const auto& line:ringsOnly)
        assert(line.from.a==.5f && (line.from.g==1.f));
    auto rulerOnly=previewLines;
    customSettings.ruler=true;
    customSettings.previewRings=false;
    applyGuideSettings(rulerOnly,customSettings,true);
    assert(!rulerOnly.empty() && rulerOnly.size()+ringsOnly.size()==previewLines.size());
    for(const auto& line:rulerOnly) assert(line.from.a==.5f && line.from.r==1.f && line.from.g==.30f);
    auto outlined=previewLines;
    customSettings.outline=true;
    applyGuideSettings(outlined,customSettings,true);
    assert(outlined.size()==3*rulerOnly.size());
    const size_t darkCount=outlined.size()-rulerOnly.size();
    for(size_t i=0;i<darkCount;++i){
        assert(outlined[i].from.r==.025f && outlined[i].from.a==.5f);
        assert(outlined[i].start.pad==outlined[i].start.z);
    }
    for(size_t i=0;i<rulerOnly.size();++i)
        assert(!std::memcmp(&outlined[darkCount+i],&rulerOnly[i],sizeof(Line)));
    std::vector<Line> fineGlyphs;
    addDistanceText(fineGlyphs,angleCenter,1,0,0,0,"4.00 m",0,.425,true,true);
    assert(!fineGlyphs.empty() && fineGlyphs.front().from.a==smallGlyphStrokeTag);
    const auto sourceGlyph=fineGlyphs.front();
    applyGuideSettings(fineGlyphs,defaults,true);
    assert(std::abs(std::hypot(fineGlyphs[0].start.x-sourceGlyph.start.x,
                               fineGlyphs[0].start.z-sourceGlyph.start.z)-.009)<1e-10);
    assert(std::abs(fineGlyphs[0].start.y-sourceGlyph.start.y+.004)<1e-10);
    assert(fineGlyphs.back().from.a==1.f);
    auto permanent=ready.lines;
    applyGuideSettings(permanent,customSettings,false);
    assert(permanent.size()==ready.lines.size());
    StickRadii liveRadii;
    liveRadii.lastApplied=Radii{240,350};
    assert(activateGuideSettings(customSettings,liveRadii));
    assert(!hideFeatureEnabled && editToggleEnabled && liveRadii.defaults==customSettings.defaults && !liveRadii.lastApplied);
    assert(!activateGuideSettings(customSettings,liveRadii));
    assert(activateGuideSettings(defaults,liveRadii) && hideFeatureEnabled && !editToggleEnabled);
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
    // Group preview never changes other sticks until the dialog is closed.
    assert(radii.get(0,20)==defaultRadii);
    panel.applyToGroup=false;
    assert(displayedRadii(radii,panel,0,20,true)==defaultRadii);
    assert(displayedRadii(radii,panel,0,40,true)==groupValues);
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
    assert(ready.lines.size()==2*circleSteps);
    bool outsideX=false,outsideZ=false;
    for(const auto& line:ready.lines){
        outsideX|=line.start.x<g.rows[0].x;
        outsideZ|=line.start.z<g.rows[0].z;
    }
    assert(outsideX && outsideZ);
    drawGrade(testSite);
    assert(buffer.size==29+2*circleSteps);
    freeLines(buffer.data,32);
    buffer={};
    Storage fail{[](size_t,size_t)->void*{return nullptr;},freeLines};
    assert(!append(buffer,ready.lines,fail) && !buffer.data && !buffer.size);
    assert(append(buffer,ready.lines,engineStorage));
    freeLines(buffer.data,32);
    assert(allocations==releases);
    std::puts("OK: Road, Pad, 2000 rebuilds, growth, original lines, visibility and allocation failure");
}
