#pragma once
#include "camera.h"
#include "grade_lines.h"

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
void resolveDeferredGridAction(uintptr_t site,bool placementMode,bool backDown,
                               bool longHold,ULONGLONG now);
#include "stick_radii.h"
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
    static std::vector<Line> nextLabels{};
    static RadiusPanel panel{};
    static StickRadii radii{};
    static RadiiFile radiiFile{};
    static bool radiiLoaded=false, placementPreviewVisible=true;
    static Press space{}, back{}, placementBack{};
    static DWORD backSlot=XUSER_MAX_COUNT;
    static bool visible=true, active=false;
    static bool wasMultiplayer=false;
    int player=-1;
    const bool multiplayer=site && api->Session(&player);
    if(wasMultiplayer!=multiplayer) selectVisibilitySite(0);
    wasMultiplayer=multiplayer;
    selectVisibilitySite(site);
    if(multiplayer && visibilityHooks) multiplayerVisibility();
    if(!site || fault || multiplayer) {
        lastSite=0;
        lastRevision=0;
        placement.fill({});
        editingGroup=8;
        editingId=0;
        radii.clear();
        radiiFile={};
        panel.close();
        panelSite=0;
        space={};
        back={};
        placementBack={};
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
    bool changed=api->KeyPressed(mod,"toggle")!=0;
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
        view=published;
        changed=true;
    }
    ReleaseSRWLockShared(&guard);
    if(view.site!=site) {
        placementBack={};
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
    if(!radiiLoaded){
        radii.defaults=loadRadii();
        radiiLoaded=true;
    }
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
        DWORD foreground=0;
        GetWindowThreadProcessId(GetForegroundWindow(),&foreground);
        unsigned group=0,id=0;
        const bool gradeTool=visible && foreground==GetCurrentProcessId() &&
            gradeStickToolActive(site);
        bool editing=gradeTool && editor(site,group,id);
        if(editing){
            const auto& sticks=view.groups[group];
            editing=std::any_of(sticks.rows,sticks.rows+sticks.count,[&](const Row& row){
                return row.id==id;
            });
        }
        if(!editing) group=selectedStickGroup(site);
        const bool placementMode=gradeTool && !editing && group<8 && !groupHidden(site,group);
        if(editing && (newSite || editingGroup!=group || editingId!=id)){
            placement[group].touch(id);
            changed=true;
        }
        editingGroup=editing ? group : 8;
        editingId=editing ? id : 0;
        const bool hadPanel=panel.open;
        const DWORD slot=hadPanel ? panel.padSlot : backSlot;
        PadInput pad=readPad(slot,XINPUT_GAMEPAD_BACK);
        panel.updateGuard(site,pad);
        if(hadPanel && (!editing || newSite || savePathChanged || panelSite!=site ||
                        panel.group!=group || panel.id!=id)){
            panel.close();
            panelSite=0;
            changed=true;
        }
        const ULONGLONG now=GetTickCount64();
        if(placementMode && !hadPanel && !ImGui::GetIO().WantCaptureKeyboard &&
           ImGui::IsKeyPressed(ImGuiKey_CapsLock,false)){
            placementPreviewVisible=!placementPreviewVisible;
            api->Log(mod,"placement preview %s",placementPreviewVisible?"on":"off");
            changed=true;
        }
        const bool backDown=(pad.buttons&XINPUT_GAMEPAD_BACK)!=0;
        if(backDown && !hadPanel) backSlot=pad.slot;
        const auto key=space.update(ImGui::IsKeyDown(ImGuiKey_Space),
            editing && !hadPanel && !ImGui::GetIO().WantCaptureKeyboard,site,group,id,now);
        const bool disconnected=backSlot<XUSER_MAX_COUNT && pad.slot==XUSER_MAX_COUNT;
        const auto button=back.update(backDown,editing && !hadPanel && controllerReady &&
            !disconnected && !ImGui::GetIO().WantCaptureKeyboard,site,group,id,now);
        const auto placementButton=placementBack.update(backDown,
            placementMode && !hadPanel && controllerReady && !disconnected &&
            !ImGui::GetIO().WantCaptureKeyboard,site,group,0,now);
        resolveDeferredGridAction(site,placementMode && !disconnected && !hadPanel,backDown,
                                  placementButton==Gesture::hold,now);
        if(!backDown) backSlot=XUSER_MAX_COUNT;
        if(placementButton==Gesture::hold){
            placementPreviewVisible=!placementPreviewVisible;
            api->Log(mod,"placement preview %s",placementPreviewVisible?"on":"off");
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
    }
    nextLabels.clear();
    if(visible && placementPreviewVisible && selectedGroup<std::size(view.groups) &&
       !groupHidden(site,selectedGroup) &&
       placement[selectedGroup].current){
        double playerPosition[3]{};
        const auto& group=view.groups[selectedGroup];
        if(api->PlayerPos(site,playerPosition)){
            int outerRadius=0;
            for(unsigned i=0;i<group.count;++i)
                outerRadius=std::max(outerRadius,radii.get(selectedGroup,group.rows[i].id)[1]);
            const auto& focus=placement[selectedGroup];
            const auto patternRadii=radii.get(selectedGroup,focus.current);
            addDynamicPlacementGuides(nextLabels,group,focus.current,outerRadius,patternRadii,
                                      focus.previous,
                                      playerPosition[0],playerPosition[2],2.27);
        }
    }
    publishLabels(nextLabels);
    if(!changed) return;
    next.site=site;
    next.revision=view.revision;
    next.group=selectedGroup;
    next.lines.clear();
    if(visible && selectedGroup<std::size(view.groups)) {
        const auto& group=view.groups[selectedGroup];
        addGroup(next.lines,group,[&](unsigned id){
            return displayedRadii(radii,panel,selectedGroup,id,radii.visible(selectedGroup,id));
        });
        if(placementPreviewVisible && placement[selectedGroup].current &&
           !groupHidden(site,selectedGroup)) {
            int outerRadius=0;
            for(unsigned i=0;i<group.count;++i)
                outerRadius=std::max(outerRadius,radii.get(selectedGroup,group.rows[i].id)[1]);
            const auto& focus=placement[selectedGroup];
            addPlacementGuides(next.lines,group,focus.current,outerRadius,focus.previous,2.27);
        }
    }
    publish(next);
    active=true;
}
