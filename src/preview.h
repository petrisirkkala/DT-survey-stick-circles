#pragma once
#include "camera.h"
#include "grade_lines.h"

// Staging5's ground-height query, as mapped in Community Loader 4.1.7.
// Check the exact game ID and entry bytes before calling it.
bool placementGroundHeight(uintptr_t site,double x,double z,double& height){
    constexpr uint32_t groundRva=0xC39920;
    if(!site || !std::isfinite(x) || !std::isfinite(z) ||
       !api || !api->game || !api->game_id || std::strcmp(api->game_id,"d92831bb5c11")) return false;
    __try {
        const auto* code=api->game+groundRva;
        if(std::memcmp(code,"\xc5\xd8\x57\xe4\x44\x8b\x81\xf8\x10\x00\x00\xc5\xfa\x10\x99\x64",16)) return false;
        using GroundFn=float (*)(uintptr_t,float,float);
        const double sampled=reinterpret_cast<GroundFn>(api->game+groundRva)(site,float(x),float(z));
        if(!std::isfinite(sampled) || std::abs(sampled)>100000) return false;
        height=sampled;
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}

// Staging5: the ghost renderer and placement action both call 0x10af760
// to prepare a 28-byte candidate, then 0x10af140 to validate it. Observe
// only the renderer's validation call; never modify its result or the site.
struct GhostPlacementSample {
    uintptr_t site=0;
    ULONGLONG time=0;
    unsigned group=8;
    float x=0,z=0,mark=0;
};
SRWLOCK ghostSampleLock=SRWLOCK_INIT;
GhostPlacementSample latestGhost{};
void* originalGhostValidation=nullptr;
void* originalGhostPrepare=nullptr;
uint8_t observeGhostPrepare(uintptr_t site,void* candidate){
    const auto result=reinterpret_cast<uint8_t(*)(uintptr_t,void*)>(originalGhostPrepare)(site,candidate);
    if(!result){
        AcquireSRWLockExclusive(&ghostSampleLock);
        latestGhost={};
        ReleaseSRWLockExclusive(&ghostSampleLock);
    }
    return result;
}
bool readGhostSample(uintptr_t site,unsigned group,GhostPlacementSample& sample){
    AcquireSRWLockShared(&ghostSampleLock);
    sample=latestGhost;
    ReleaseSRWLockShared(&ghostSampleLock);
    return sample.site==site && sample.group==group && GetTickCount64()-sample.time<150;
}
uintptr_t observeGhostPlacement(uintptr_t site,const void* candidate){
    const auto result=reinterpret_cast<uintptr_t(*)(uintptr_t,const void*)>(originalGhostValidation)(site,candidate);
    GhostPlacementSample sample{};
    if(!result && site && candidate){
        __try {
            const auto p=reinterpret_cast<uintptr_t>(candidate);
            sample={site,GetTickCount64(),field<unsigned char>(p,0),
                    field<float>(p,0x10),field<float>(p,0x14),field<float>(p,0x18)};
            if(sample.group>=8 || !std::isfinite(sample.x) || !std::isfinite(sample.z) ||
               !std::isfinite(sample.mark) || std::abs(sample.x)>100000 ||
               std::abs(sample.z)>100000 || std::abs(sample.mark)>100000) sample={};
        } __except(EXCEPTION_EXECUTE_HANDLER){sample={};}
    }
    AcquireSRWLockExclusive(&ghostSampleLock);
    latestGhost=sample;
    ReleaseSRWLockExclusive(&ghostSampleLock);
    static GhostPlacementSample lastLogged{};
    if(sample.site && (sample.site!=lastLogged.site || sample.time-lastLogged.time>=1000) &&
       (sample.site!=lastLogged.site || sample.group!=lastLogged.group ||
        std::hypot(double(sample.x)-lastLogged.x,double(sample.z)-lastLogged.z)>.05 ||
        std::abs(sample.mark-lastLogged.mark)>.05)){
        api->Log(mod,"Ghost candidate group=%u x=%.3f z=%.3f mark=%.3f",sample.group,sample.x,sample.z,sample.mark);
        lastLogged=sample;
    }
    return result;
}
bool installGhostProbe(){
    const bool ready=api->HookCall(mod,0x10b5273,0x10af140,reinterpret_cast<void*>(&observeGhostPlacement),
                                   &originalGhostValidation)!=0;
    if(ready) api->HookCall(mod,0x10b520a,0x10af760,reinterpret_cast<void*>(&observeGhostPrepare),
                            &originalGhostPrepare);
    return ready;
}

// Staging5 camera/aim ray: the native game updates it together with the
// placement candidate (0xc44ec0). It is more reliable for on-screen text
// orientation than the walker's centre, which is not the camera position.
GuideView measureGuideView(uintptr_t site){
    __try {
        if(!site || !field<unsigned char>(site,0x132c0)) return {};
        const double x=field<float>(site,0x13300);
        const double y=field<float>(site,0x13304);
        const double z=field<float>(site,0x13308);
        if(!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) ||
           std::abs(x*x+y*y+z*z-1.)>.03) return {};
        return {x,z};
    } __except(EXCEPTION_EXECUTE_HANDLER){return {};}
}

// Read the same target as the game's grade-stick height editor.
bool editor(uintptr_t site,unsigned& group,unsigned& id){
    __try {
        const auto grade=gradeState(site);
        if(!grade) return false;
        group=field<unsigned>(grade,editedGroupOffset);
        id=field<unsigned>(grade,editedIdOffset);
        return group<8 && group==selectedStickGroup(site) && id!=0 && !groupHidden(site,group);
    } __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}

bool gradeStickToolActive(uintptr_t site){
    __try { return site && field<int>(site,gradeToolOffset)==1; }
    __except(EXCEPTION_EXECUTE_HANDLER){ return false; }
}
std::atomic<PlacementPreviewMode> placementPreviewMode{PlacementPreviewMode::reverse};
void cyclePlacementPreview(){
    const auto next=nextPreviewMode(placementPreviewMode.load());
    placementPreviewMode=next;
    const char* name=next==PlacementPreviewMode::off?"off":next==PlacementPreviewMode::crosshair?"crosshair":
                    next==PlacementPreviewMode::reverse?"reverse":"stick-to-stick";
    api->Log(mod,"placement preview %s",name);
}
void resolveDeferredGridAction(uintptr_t site,bool placementMode,bool backDown,
                               bool longHold,ULONGLONG now);
#include "radii_file.h"
#include "radius_panel.h"

void multiplayerVisibility(){
    constexpr char setting[]="multiplayer hidden groups";
    if(!visibilityReady){
        char text[16]{};
        unsigned value=0;
        if(api->Setting(mod,setting,text,sizeof text)){
            const char* end=text+std::strlen(text);
            const auto parsed=std::from_chars(text,end,value);
            if(parsed.ec!=std::errc{} || parsed.ptr!=end || value>255) value=0;
        }
        hiddenGroupMask=value;
        visibilityReady=true;
    }
    if(visibilityDirty.exchange(false)){
        char text[16]{};
        std::snprintf(text,sizeof text,"%u",hiddenGroupMask.load());
        if(!api->SetSetting(mod,setting,text))
            api->Toast("Could not save local stick visibility");
    }
}

std::optional<Radii> displayedRadii(const StickRadii& radii,const RadiusPanel& panel,
                                   unsigned group,unsigned id,bool enabled){
    if(panel.open && group==panel.group && (id==panel.id || (enabled && panel.applyToGroup)))
        return panel.draft;
    if(enabled) return radii.get(group,id);
    return {};
}

// ML_FRAME only handles input and rebuilds world-space geometry on changes.
// The native producer reads a completed batch, without retaining its address.
struct Batch {
    uintptr_t site{};
    int revision{};
    unsigned group{};
    std::vector<Line> lines;
};

// Use the newest added ID when several sticks arrive in the same snapshot.
// Track real changes in stick height or position, even after the editor closes.
unsigned changedStick(const Group& previous,const Group& current) {
    unsigned added=0, edited=0;
    for(unsigned i=0;i<current.count;++i) {
        const auto& row=current.rows[i];
        if(!previous.count || row.id>=previous.next) {
            added=std::max(added,row.id);
            continue;
        }
        const auto* old=std::find_if(previous.rows,previous.rows+previous.count,
                                     [&](const Row& item){return item.id==row.id;});
        if(old!=previous.rows+previous.count &&
           (old->x!=row.x || old->z!=row.z || old->mark!=row.mark))
            edited=row.id;
    }
    return added ? added : edited;
}
SRWLOCK batchLock=SRWLOCK_INIT;
Batch ready;
std::vector<Line> readyLabels;
void publish(Batch& next) {
    AcquireSRWLockExclusive(&batchLock);
    std::swap(ready,next);
    ReleaseSRWLockExclusive(&batchLock);
}
void publishLabels(std::vector<Line>& next) {
    AcquireSRWLockExclusive(&batchLock);
    const bool same=readyLabels.size()==next.size() &&
        (next.empty() || !std::memcmp(readyLabels.data(),next.data(),next.size()*sizeof(Line)));
    if(!same) readyLabels.swap(next);
    ReleaseSRWLockExclusive(&batchLock);
}

void frame(uintptr_t site){
    static uintptr_t lastSite=0;
    static int lastRevision=0;
    static unsigned lastGroup=8;
    static Survey view{};
    struct PlacementFocus {
        unsigned current=0, previous=0;
        void touch(unsigned id){
            if(current==id) return;
            previous=current;
            current=id;
        }
    };
    static std::array<PlacementFocus,8> placement{};
    static unsigned editingGroup=8, editingId=0;
    static Batch next{};
    static std::array<std::array<int,2>,limit> circleDetail{};
    static ULONGLONG detailAt=0;
    static float viewportHeight=1080;
    static std::vector<Line> nextLabels{};
    static RadiusPanel panel{};
    static StickRadii radii{};
    static RadiiFile radiiFile{};
    static bool radiiLoaded=false;
    static Press space{}, back{}, placementBack{}, placementKey{}, placementJoy{};
    static DWORD backSlot=XUSER_MAX_COUNT;
    static bool visible=true, active=false;
    static bool wasMultiplayer=false;
    panel.saveSettingsIfDue(GetTickCount64());
    int player=-1;
    const bool multiplayer=site && api->Session(&player);
    if(wasMultiplayer!=multiplayer) selectVisibilitySite(0);
    wasMultiplayer=multiplayer;
    selectVisibilitySite(site);
    if(!radiiLoaded){
        guideSettings.defaults=loadRadii();
        char setting[128]{};
        if(api->Setting(mod,"guide preferences",setting,sizeof setting))
            decodeGuideSettings(setting,guideSettings);
        hideFeatureEnabled=guideSettings.hiding;
        editToggleEnabled=guideSettings.editToggle;
        loadEditPad();
        loadJoy();
        radii.defaults=guideSettings.defaults;
        radiiLoaded=true;
    }
    if(multiplayer && visibilityHooks) multiplayerVisibility();
    if(!site || fault || multiplayer) {
        pollJoy(false,false);
        lastSite=0;
        lastRevision=0;
        placement.fill({});
        editingGroup=8;
        editingId=0;
        panel.finishBeforeTransition(radii,radiiFile,view);
        radii.clear();
        radiiFile={};
        panelSite=0;
        circleHint=0;
        space={};
        back={};
        placementBack={}; placementKey={}; placementJoy={};
        resolveDeferredGridAction(0,false,false,false,0);
        backSlot=XUSER_MAX_COUNT;
        if(active) {
            next.site=0;
            next.lines.clear();
            publish(next);
            active=false;
        }
        nextLabels.clear();
        publishLabels(nextLabels);
        return;
    }
    static bool togglePadWasDown=false;
    DWORD foregroundPid=0; GetWindowThreadProcessId(GetForegroundWindow(),&foregroundPid);
    if(panel.bindingsTab) refreshJoyRoles(view.savePath.data());
    const bool captureJoy=panel.bindingsTab && panel.captureBinding>=0 && panel.captureBinding%3==2;
    const bool playJoy=!panel.open && std::any_of(joyBinding.begin(),joyBinding.end(),[](const auto& x){return !x.empty();});
    pollJoy(foregroundPid==GetCurrentProcessId() && (captureJoy || playJoy),captureJoy);
    const WORD toggleButton=togglePadBinding.load();
    const bool togglePadDown=toggleButton && foregroundPid==GetCurrentProcessId() &&
        configuredEditPadDown(readPad(XUSER_MAX_COUNT,toggleButton).buttons,toggleButton);
    const bool globalPressed=api->KeyPressed(mod,guideBindings[0].setting)!=0 || (togglePadDown && !togglePadWasDown) || joyDown(0,true);
    togglePadWasDown=togglePadDown;
    bool changed=globalPressed && !panel.open;
    if(changed) visible=!visible;
    guidesEnabled=visible;
    bool savePathChanged=false;
    std::array<std::optional<unsigned>,8> newIdsFrom{};
    AcquireSRWLockShared(&guard);
    savePathChanged=view.savePath!=published.savePath;
    if(!active || view.site!=published.site || view.revision!=published.revision || savePathChanged){
        if(!active || view.site!=published.site || view.revision>published.revision)
            placement.fill({});
        else if(view.revision!=published.revision)
            for(unsigned group=0;group<placement.size();++group){
                if(const auto id=changedStick(view.groups[group],published.groups[group]))
                    placement[group].touch(id);
                if(!savePathChanged || !view.savePath[0]){
                    const auto& before=view.groups[group];
                    newIdsFrom[group]=before.count ? before.next : 0;
                }
            }
        if(panel.open && (view.site!=published.site || savePathChanged || view.revision>published.revision))
            panel.finishBeforeTransition(radii,radiiFile,view);
        view=published;
        changed=true;
    }
    ReleaseSRWLockShared(&guard);
    if(view.site!=site) {
        placementBack={}; placementKey={}; placementJoy={};
        resolveDeferredGridAction(0,false,false,false,0);
        editingGroup=8;
        editingId=0;
        panel.close();
        panelSite=0;
        nextLabels.clear();
        publishLabels(nextLabels);
        return;
    }
    const unsigned selectedGroup=selectedStickGroup(site);
    if(selectedGroup!=lastGroup){
        changed=true;
        lastGroup=selectedGroup;
    }
    const bool newSite=lastSite!=view.site || lastRevision>view.revision;
    if(newSite || savePathChanged){
        radiiFile.sync(view.savePath.data(),view,radii,newSite);
        hiddenGroupMask=radii.hiddenGroups;
    } else if(lastRevision!=view.revision) radii.prune(view);
    // A validated snapshot also repairs masks saved by older versions when the
    // hidden group no longer contains any sticks.
    if(visibilityHooks) clearEmptyHiddenGroups(site,view);
    for(unsigned group=0;group<newIdsFrom.size();++group){
        if(!newIdsFrom[group]) continue;
        const auto& sticks=view.groups[group];
        for(unsigned i=0;i<sticks.count;++i){
            const auto& stick=sticks.rows[i];
            if(stick.id<*newIdsFrom[group]) continue;
            double playerPosition[3]{};
            const bool hasPlayerPosition=api->PlayerPos(site,playerPosition)!=0;
            Camera camera{};
            const bool hasCamera=readCamera(site,camera);
            api->Log(mod,
                "placement sample group=%u id=%u player=%s(%.3f,%.3f,%.3f) camera=%s(%.3f,%.3f,%.3f) forward=(%.5f,%.5f,%.5f) fov=%.2f base=(%.3f,%.3f,%.3f) mark=%.3f",
                group,stick.id,hasPlayerPosition?"":"unavailable ",
                playerPosition[0],playerPosition[1],playerPosition[2],
                hasCamera?"":"unvalidated ",camera.x,camera.y,camera.z,
                camera.fx,camera.fy,camera.fz,camera.fov,
                double(stick.x),double(stick.base),double(stick.z),double(stick.mark));
        }
    }
    lastSite=view.site;
    lastRevision=view.revision;
    bool placed=false;
    for(unsigned group=0;group<newIdsFrom.size();++group){
        if(!newIdsFrom[group]) continue;
        const auto& sticks=view.groups[group];
        for(unsigned i=0;i<sticks.count;++i){
            const auto id=sticks.rows[i].id;
            if(id<*newIdsFrom[group]) continue;
            radii.initializePlacement(group,id);
            placed=true;
        }
    }
    if(placed && !radiiFile.save(radii,view))
        api->Log(mod,"Could not save guide settings for newly placed sticks");
    if(visibilityHooks){
        visibilityReady=true;
        if(visibilityDirty.exchange(false)){
            changed=true;
            radii.hiddenGroups=hiddenGroupMask;
            if(!radiiFile.save(radii,view)){
                api->Log(mod,"Could not save group visibility for this save slot");
                api->Toast("Group visibility was not saved");
            }
        }
    }
    MLImGui ui{};
    if(api->ImGui(&ui) && ui.context) {
        paper::Begin(ui);
        viewportHeight=ImGui::GetIO().DisplaySize.y;
        DWORD foreground=0;
        GetWindowThreadProcessId(GetForegroundWindow(),&foreground);
        unsigned group=0,id=0;
        const bool gradeTool=foreground==GetCurrentProcessId() &&
            gradeStickToolActive(site);
        bool editing=gradeTool && editor(site,group,id);
        if(editing){
            const auto& sticks=view.groups[group];
            editing=std::any_of(sticks.rows,sticks.rows+sticks.count,[&](const Row& row){
                return row.id==id;
            });
        }
        if(!editing) group=selectedStickGroup(site);
        const bool placementMode=visible && gradeTool && !editing && group<8 && !groupHidden(site,group);
        if(editing && (newSite || editingGroup!=group || editingId!=id)){
            placement[group].touch(id);
            changed=true;
        }
        editingGroup=editing ? group : 8;
        editingId=editing ? id : 0;
        const bool hadPanel=panel.open;
        const DWORD slot=hadPanel ? panel.padSlot : backSlot;
        const WORD editButton=editPadBinding.load();
        const WORD previewButton=previewPadBinding.load();
        PadInput pad=readPad(slot,editing?editButton:previewButton);
        panel.updateGuard(site,pad);
        if(hadPanel && (!editing || newSite || savePathChanged || panelSite!=site ||
                        panel.group!=group || panel.id!=id)){
            panel.finishBeforeTransition(radii,radiiFile,view);
            panelSite=0;
            changed=true;
        }
        const ULONGLONG now=GetTickCount64();
        const bool previewEligible=placementMode && !hadPanel && !ImGui::GetIO().WantCaptureKeyboard;
        const auto keyPreview=placementKey.update(api->KeyHeld(mod,guideBindings[1].setting)!=0,
            previewEligible,site,group,0,now);
        const auto joyPreview=placementJoy.update(joyDown(1),previewEligible && joyConnected(1),site,group,0,now);
        const bool backDown=configuredEditPadDown(pad.buttons,previewButton);
        const bool editDown=configuredEditPadDown(pad.buttons,editButton);
        if((editing?editDown:backDown) && !hadPanel) backSlot=pad.slot;
        const bool keyboardFallback=(!controllerReady || !editButton || pad.slot==XUSER_MAX_COUNT) && !joyConnected(2) && bindingChip(2).empty();
        const bool fallbackDown=keyboardFallback && foreground==GetCurrentProcessId() && (GetAsyncKeyState('R')&0x8000);
        const auto key=space.update(api->KeyHeld(mod,guideBindings[2].setting)!=0 || joyDown(2) || fallbackDown,
            editing && !hadPanel && !ImGui::GetIO().WantCaptureKeyboard,site,group,id,now);
        const bool disconnected=backSlot<XUSER_MAX_COUNT && pad.slot==XUSER_MAX_COUNT;
        const auto button=back.update(editDown,editing && !hadPanel && controllerReady &&
            !disconnected && !ImGui::GetIO().WantCaptureKeyboard,site,group,id,now);
        const auto placementButton=placementBack.update(backDown,
            placementMode && !hadPanel && controllerReady && !disconnected &&
            !ImGui::GetIO().WantCaptureKeyboard,site,group,0,now);
        resolveDeferredGridAction(site,placementMode && previewButton==XINPUT_GAMEPAD_BACK && !disconnected && !hadPanel,backDown,
                                  placementButton==Gesture::hold,now);
        if(!(editing?editDown:backDown)) backSlot=XUSER_MAX_COUNT;
        if(placementButton==Gesture::hold || keyPreview==Gesture::hold || joyPreview==Gesture::hold){
            cyclePlacementPreview();
            changed=true;
        }
        if(key==Gesture::hold || button==Gesture::hold){
            panel.begin(site,pad,group,id,radii.startingRadii(group,id),button==Gesture::hold);
            changed=true;
        } else if(key==Gesture::tap || button==Gesture::tap){
            const bool show=radii.toggle(group,id);
            if(!radiiFile.save(radii,view)){
                api->Log(mod,"Could not save guide visibility for this save slot");
                api->Toast("Guide visibility was not saved");
            }
            api->Log(mod,"guides group=%u id=%u %s",group,id,show?"on":"off");
            changed=true;
        }
        if(panel.open){
            changed|=panel.draw(pad,now,radii,radiiFile,view);
        }
        circleHint=editing?circleHintState(group,id,radii.visible(group,id)):0;
    }
    static PlacementPlaneFilter terrainPlane{};
    bool terrainSampled=false;
    nextLabels.clear();
    const auto previewMode=placementPreviewMode.load();
    if(visible && previewMode!=PlacementPreviewMode::off && (guideSettings.ruler || guideSettings.previewRings) && selectedGroup<std::size(view.groups) &&
       !groupHidden(site,selectedGroup) && gradeStickToolActive(site)){
        double playerPosition[3]{};
        const auto& group=view.groups[selectedGroup];
        int outerRadius=0;
        for(unsigned i=0;i<group.count;++i)
            outerRadius=std::max(outerRadius,radii.get(selectedGroup,group.rows[i].id)[1]);
        const auto& focus=placement[selectedGroup];
        const bool hasPosition=api->PlayerPos(site,playerPosition)!=0;
        if(previewMode==PlacementPreviewMode::segment || previewMode==PlacementPreviewMode::reverse){
            if(guideSettings.ruler){
                unsigned editedGroup=8,editedId=0;
                const bool reverse=previewMode==PlacementPreviewMode::reverse;
                const auto guideView=measureGuideView(site);
                if(editor(site,editedGroup,editedId) && editedGroup==selectedGroup){
                    addNeighbourGuides(nextLabels,group,editedId,
                                       hasPosition?playerPosition[0]:0.,hasPosition?playerPosition[2]:0.,reverse,guideView);
                } else {
                    GhostPlacementSample sample{};
                    if(readGhostSample(site,selectedGroup,sample)){
                        const Row ghost{sample.x,sample.z,sample.mark,sample.mark,0,0};
                        addGhostGuides(nextLabels,group,ghost,
                                       hasPosition?playerPosition[0]:sample.x,
                                       hasPosition?playerPosition[2]:sample.z,reverse,guideView);
                    }
                }
            }
        } else if(focus.current){
        if(guideSettings.ruler)
            addPlacementGuides(nextLabels,group,focus.current,outerRadius,focus.previous,2.27);
        if(hasPosition){
            const auto patternRadii=radii.get(selectedGroup,focus.current);
            addDynamicPlacementGuides(nextLabels,group,focus.current,outerRadius,patternRadii,
                                      focus.previous,
                                      playerPosition[0],playerPosition[2],2.27);
            double ground=0;
            if(placementGroundHeight(site,playerPosition[0],playerPosition[2],ground)){
                const double height=terrainPlane.sample(site,GetTickCount64(),ground);
                terrainSampled=true;
                movePlacementPlane(nextLabels,group,focus.current,height);
                static bool logged=false;
                if(!logged){
                    api->Log(mod,"Placement plane: player centre %.3f, terrain %.3f, difference %.3f",
                             playerPosition[1],ground,playerPosition[1]-ground);
                    logged=true;
                }
            }
        }
        }
    }
    if(!terrainSampled) terrainPlane.reset();
    applyGuideSettings(nextLabels,guideSettings,true);
    publishLabels(nextLabels);
    // Rebuild saved circles only on geometry/options changes or a quantised
    // level-of-detail transition; the live rulers retain full accuracy.
    const auto now=GetTickCount64();
    if(visible && selectedGroup<std::size(view.groups) && (changed || (gradeStickToolActive(site) && now>=detailAt))){
        detailAt=now+120;
        Camera camera{};
        const bool haveCamera=readCamera(site,camera);
        const auto& group=view.groups[selectedGroup];
        for(unsigned i=0;i<group.count;++i){
            const auto& row=group.rows[i];
            const auto rr=displayedRadii(radii,panel,selectedGroup,row.id,radii.visible(selectedGroup,row.id));
            std::array<int,2> detail{};
            if(rr){
                const double distance=haveCamera?std::hypot(row.x-camera.x,row.mark-camera.y,row.z-camera.z):0;
                for(size_t ring=0;ring<2;++ring)
                    detail[ring]=haveCamera?savedCircleDetail((*rr)[ring],distance,viewportHeight,camera.fov,circleDetail[i][ring]):circleSteps;
            }
            if(detail!=circleDetail[i]){circleDetail[i]=detail;changed=true;}
        }
    }
    if(!changed) return;
    next.site=site;
    next.revision=view.revision;
    next.group=selectedGroup;
    next.lines.clear();
    if(visible && selectedGroup<std::size(view.groups)) {
        const auto& group=view.groups[selectedGroup];
        for(unsigned i=0;i<group.count;++i){
            const auto& row=group.rows[i];
            if(const auto rr=displayedRadii(radii,panel,selectedGroup,row.id,radii.visible(selectedGroup,row.id)))
                addArc(next.lines,row,0,turn,*rr,circleDetail[i]);
        }
    }
    applyGuideSettings(next.lines,guideSettings,false);
    publish(next);
    active=true;
}
