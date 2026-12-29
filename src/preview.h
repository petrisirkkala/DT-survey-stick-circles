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
    static bool visible=true, active=false;
    int player=-1;
    if(!site || fault || api->Session(&player)) {
        guides={};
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
    AcquireSRWLockShared(&guard);
    if(!active || view.site!=published.site || view.revision!=published.revision){
        view=published;
        changed=true;
    }
    ReleaseSRWLockShared(&guard);
    if(view.site!=site) return;
    guides.sync(view);
    MLImGui ui{};
    if(visible && api->ImGui(&ui) && ui.context) {
        ImGui::SetAllocatorFunctions(ui.alloc,ui.free,ui.user);
        ImGui::SetCurrentContext((ImGuiContext*)ui.context);
        if(!ImGui::GetIO().WantCaptureKeyboard && ImGui::IsKeyPressed(ImGuiKey_Space,false)){
            unsigned group,id;
            if(editor(site,group,id)){
                guides.toggle(view,group,id);
                changed=true;
            }
        }
    }
    if(!changed) return;
    next.site=site;
    next.revision=view.revision;
    next.lines.clear();
    if(visible) for(unsigned group=0;group<8;group++)
        addGroup(next.lines,view.groups[group],[&](unsigned id){return guides.contains(group,id);});
    publish(next);
    active=true;
}
