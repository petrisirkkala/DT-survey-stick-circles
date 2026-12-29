#pragma once
#include "grade_lines.h"

// Same group and persistent ID used by the height editor on 8bc760ee0dcf.
bool editor(uintptr_t site,unsigned& group,unsigned& id){
    __try {
        group=field<unsigned>(site,0x1b24);
        id=field<unsigned>(site,0x1b28);
        return group<8 && id!=0;
    } __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
struct Guides {
    uintptr_t site{};
    int revision{};
    unsigned ids[8][limit]{};
    bool contains(unsigned group,unsigned id) const {
        for(auto value:ids[group]) if(value==id) return true;
        return false;
    }
    void sync(const Survey& view){
        if(site!=view.site || revision>view.revision) *this={};
        else if(revision==view.revision) return;
        site=view.site;
        revision=view.revision;
        for(unsigned k=0;k<8;k++){
            const auto& g=view.groups[k];
            for(auto& id:ids[k]) if(id){
                unsigned i=0;
                while(i<g.count && g.rows[i].id!=id) ++i;
                if(i==g.count) id=0;
            }
        }
    }
    void toggle(const Survey& view,unsigned group,unsigned id){
        const auto& g=view.groups[group];
        for(unsigned i=0;i<g.count;i++) if(g.rows[i].id==id){
            bool on=!contains(group,id);
            for(auto& value:ids[group]) if(value==(on?0:id)){
                value=on?id:0;
                api->Log(mod,"guides group=%u id=%u %s",group,id,on?"on":"off");
                return;
            }
        }
    }
};

#include "stick_radii.h"
#include "radius_panel.h"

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
    static Guides guides{};
    static Survey view{};
    static Batch next{};
    static RadiusPanel panel{};
    static StickRadii radii{};
    static bool radiiLoaded=false;
    static Press space{}, back{};
    static DWORD backSlot=XUSER_MAX_COUNT;
    static bool visible=true, active=false;
    int player=-1;
    if(!site || fault || api->Session(&player)) {
        guides={};
        radii.clear();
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
    AcquireSRWLockShared(&guard);
    if(!active || view.site!=published.site || view.revision!=published.revision){
        view=published;
        changed=true;
    }
    ReleaseSRWLockShared(&guard);
    if(view.site!=site) {
        panel.close();
        panelSite=0;
        return;
    }
    if(guides.site!=view.site || guides.revision>view.revision) radii.clear();
    else if(guides.revision!=view.revision) radii.prune(view);
    guides.sync(view);
    MLImGui ui{};
    if(api->ImGui(&ui) && ui.context) {
        paper::Begin(ui);
        if(!radiiLoaded){
            radii.defaults=loadRadii();
            radiiLoaded=true;
        }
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
        if(hadPanel && (!editing || panelSite!=site || panel.group!=group || panel.id!=id)){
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
            guides.toggle(view,group,id);
            changed=true;
        }
        if(panel.open){
            changed|=panel.draw(pad,now,radii,view.groups[panel.group]);
        }
    }
    if(!changed) return;
    next.site=site;
    next.revision=view.revision;
    next.lines.clear();
    if(visible) for(unsigned group=0;group<8;group++)
        addGroup(next.lines,view.groups[group],[&](unsigned id){
            return displayedRadii(radii,panel,group,id,guides.contains(group,id));
        });
    publish(next);
    active=true;
}
