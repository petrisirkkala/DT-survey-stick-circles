#pragma once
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
SRWLOCK batchLock=SRWLOCK_INIT;
Batch ready;
void publish(Batch& next) {
    AcquireSRWLockExclusive(&batchLock);
    std::swap(ready,next);
    ReleaseSRWLockExclusive(&batchLock);
}

void frame(uintptr_t site){
    static uintptr_t lastSite=0;
    static int lastRevision=0;
    static unsigned lastGroup=8;
    static Survey view{};
    static Batch next{};
    static RadiusPanel panel{};
    static StickRadii radii{};
    static RadiiFile radiiFile{};
    static bool radiiLoaded=false;
    static Press space{}, back{};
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
        radii.clear();
        radiiFile={};
        panel.close();
        panelSite=0;
        space={};
        back={};
        backSlot=XUSER_MAX_COUNT;
        if(active) {
            next.site=0;
            next.lines.clear();
            publish(next);
            active=false;
        }
        return;
    }
    bool changed=api->KeyPressed(mod,"toggle")!=0;
    if(changed) visible=!visible;
    guidesEnabled=visible;
    bool savePathChanged=false;
    AcquireSRWLockShared(&guard);
    savePathChanged=view.savePath!=published.savePath;
    if(!active || view.site!=published.site || view.revision!=published.revision || savePathChanged){
        view=published;
        changed=true;
    }
    ReleaseSRWLockShared(&guard);
    if(view.site!=site) {
        panel.close();
        panelSite=0;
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
    lastSite=view.site;
    lastRevision=view.revision;
    if(visibilityHooks){
        visibilityReady=true;
        if(visibilityDirty.exchange(false)){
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
        bool editing=visible && foreground==GetCurrentProcessId() && editor(site,group,id);
        if(editing){
            const auto& sticks=view.groups[group];
            editing=std::any_of(sticks.rows,sticks.rows+sticks.count,[&](const Row& row){
                return row.id==id;
            });
        }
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
        const bool backDown=(pad.buttons&XINPUT_GAMEPAD_BACK)!=0;
        if(backDown && !hadPanel) backSlot=pad.slot;
        const auto key=space.update(ImGui::IsKeyDown(ImGuiKey_Space),
            editing && !hadPanel && !ImGui::GetIO().WantCaptureKeyboard,site,group,id,now);
        const bool disconnected=backSlot<XUSER_MAX_COUNT && pad.slot==XUSER_MAX_COUNT;
        const auto button=back.update(backDown,editing && !hadPanel && controllerReady &&
            !disconnected && !ImGui::GetIO().WantCaptureKeyboard,site,group,id,now);
        if(!backDown) backSlot=XUSER_MAX_COUNT;
        if(key==Gesture::hold || button==Gesture::hold){
            panel.begin(site,pad,group,id,radii.get(group,id),button==Gesture::hold);
            changed=true;
        } else if(key==Gesture::tap || button==Gesture::tap){
            const bool show=!radii.visible(group,id);
            radii.setVisible(group,id,show);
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
    if(!changed) return;
    next.site=site;
    next.revision=view.revision;
    next.group=selectedGroup;
    next.lines.clear();
    if(visible && selectedGroup<std::size(view.groups))
        addGroup(next.lines,view.groups[selectedGroup],[&](unsigned id){
            return displayedRadii(radii,panel,selectedGroup,id,radii.visible(selectedGroup,id));
        });
    publish(next);
    active=true;
}
