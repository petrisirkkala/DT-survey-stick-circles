#pragma once
#include "camera.h"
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
void frame(uintptr_t site){
    static Guides guides{};
    static Survey view{};
    static int mode=0;
    int player=-1;
    if(!site || fault || api->Session(&player)){ guides={}; return; }
    if(api->KeyPressed(mod,"toggle")) mode=mode?0:2;

    if(TryAcquireSRWLockShared(&guard)){
        view=published;
        ReleaseSRWLockShared(&guard);
    }
    if(view.site!=site) return;
    guides.sync(view);
    if(mode==2) return;
    bool any=false;
    for(auto& g:view.groups) any|=g.count>0;
    if(!any) return;
    MLImGui ui{};
    Camera c{};
    if(!api->ImGui(&ui)||!ui.context) return;
    ImGui::SetAllocatorFunctions(ui.alloc,ui.free,ui.user);
    ImGui::SetCurrentContext((ImGuiContext*)ui.context);
    if(mode==0 && !ImGui::GetIO().WantCaptureKeyboard && ImGui::IsKeyPressed(ImGuiKey_Space,false)){
        unsigned group,id;
        if(editor(site,group,id)) guides.toggle(view,group,id);
    }

    if(!readCamera(site,c)) return;
    auto dl=ImGui::GetForegroundDrawList();
    auto size=ImGui::GetIO().DisplaySize;
    double horizontal=hypot(c.fx,c.fz);
    if(horizontal<1e-6) return;
    double scale=size.y/(2*tan(c.fov*0.00872664626));
    auto project=[&](double x,double y,double z,ImVec2& p){
        x-=c.x;y-=c.y;z-=c.z;
        double depth=x*c.fx+y*c.fy+z*c.fz;
        if(!(depth>.15)) return false;
        double side=(z*c.fx-x*c.fz)/horizontal;
        double up=y*horizontal-c.fy*(x*c.fx+z*c.fz)/horizontal;
        p={float(size.x*.5+scale*side/depth),float(size.y*.5-scale*up/depth)};
        return fabs(p.x)<1e6 && fabs(p.y)<1e6;
    };
    static bool logged=false;
    if(!logged && view.groups[0].count){
        logged=true;
        const auto& g=view.groups[0];
        for(unsigned i=0;i<g.count;i++){
            const auto& r=g.rows[i];
            ImVec2 pos;
            if(project(r.x,r.mark,r.z,pos))
                api->Log(mod,"projection id=%u pixel %.1f %.1f viewport %.0f %.0f fov %.1f",r.id,pos.x,pos.y,size.x,size.y,c.fov);
        }
    }
    auto arc=[&](unsigned group,const Row& a,double start,double span){
        if(mode!=0 || !guides.contains(group,a.id)) return;
        int n=int(ceil(fabs(span)*16));
        for(double radius:{1.0,2.0}){
        ImVec2 p,q;
        bool last=false;
        for(int i=0;i<=n && n;i++){
            double t=start+span*i/n;
            bool ok=project(a.x+radius*cos(t),a.mark,a.z+radius*sin(t),q);
            if(last&&ok) dl->AddLine(p,q,radius==1?IM_COL32(255,130,48,255):IM_COL32(255,209,64,235),2);
            last=ok;p=q;
        }
        }
    };
    for(unsigned group=0;group<8;group++){
        auto& g=view.groups[group];
        if(g.road || g.count<=2){

            for(unsigned i=0;i<g.count;i++) arc(group,g.rows[i],0,6.28318530718);
        } else for(unsigned i=0;i<g.length;i++){
            auto v=g.mesh[i].vertex;
            for(int j=0;j<3;j++){
                auto& a=g.rows[v[j]];
                auto& b=g.rows[v[(j+1)%3]];
                auto& d=g.rows[v[(j+2)%3]];

                double t=atan2(b.z-a.z,b.x-a.x);
                arc(group,a,t,remainder(atan2(d.z-a.z,d.x-a.x)-t,6.28318530718));
            }
        }
    }
}




