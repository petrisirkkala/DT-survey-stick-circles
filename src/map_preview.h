#pragma once

// The pause sheet draws the group buttons before it draws the map.
thread_local unsigned hoveredMapGroup=8;
thread_local unsigned focusedMapGroup=8;
std::atomic<bool> mapPreviewReady{false};

void resetMapPreview(){
    hoveredMapGroup=8;
    focusedMapGroup=8;
}

void captureMapGroup(unsigned group){
    if(!mapPreviewReady || group>=8) return;
    MLImGui ui{};
    if(!api->ImGui(&ui) || !ui.context) return;
    const auto& context=*static_cast<const ImGuiContext*>(ui.context);
    const auto item=context.LastItemData.ID;
    if(!item) return;
    if(context.HoveredId==item) hoveredMapGroup=group;
    if(context.NavCursorVisible && context.NavId==item) focusedMapGroup=group;
}

struct NativePoint {float x,y;};
static_assert(sizeof(NativePoint)==sizeof(uint64_t));
struct PauseMap {
    NativePoint origin,size;
    float cell;
    int originX,originZ,cellsX,cellsZ;

    // Same tile origin and uniform scale as the pause map's player marker.
    bool project(float x,float z,float margin,NativePoint& result) const {
        if(!(size.x>0 && size.y>0 && cell>0 && cellsX>0 && cellsZ>0)) return false;
        const float metresPerPixel=std::max(cellsX*cell/size.x,cellsZ*cell/size.y);
        result={origin.x+(x-originX*cell)/metresPerPixel,
                origin.y+(z-originZ*cell)/metresPerPixel};
        return result.x>=origin.x+margin && result.x<=origin.x+size.x-margin &&
               result.y>=origin.y+margin && result.y<=origin.y+size.y-margin;
    }
};

constexpr uint32_t pauseMapCall=0x118b49a, drawPauseMap=0x11ba5d0;
void* originalPauseMap=nullptr;

void drawMapSticks(void* draw,uintptr_t site,NativePoint origin,NativePoint size,unsigned group){
    __try {
        const auto grade=gradeState(site);
        if(!grade) return;
        const auto sticks=field<Area>(grade,group*sizeof(Area));
        if(!sticks.rows || sticks.count>limit || sticks.count>sticks.capacity) return;
        const PauseMap map{origin,size,field<float>(site,0x1c64),field<int>(site,0x10f8),
                           field<int>(site,0x10fc),field<int>(site,0x1100),field<int>(site,0x1104)};
        const float scale=reinterpret_cast<float(*)()>(api->game+0x1718cb0)();
        const float radius=std::clamp(scale*3.f,2.5f,6.f);
        unsigned colour=0xff000000;
        for(unsigned channel=0;channel<3;++channel){
            float value=field<float>(site,groupColourOffset+12*group+4*channel);
            if(!std::isfinite(value)) return;
            colour|=unsigned(std::lround(255*std::clamp(value,0.f,1.f)))<<(8*channel);
        }
        const auto circle=reinterpret_cast<void(*)(void*,const NativePoint*,float,unsigned,int)>(
            api->game+0x17791e0);
        for(size_t i=0;i<sticks.count;++i){
            const auto& stick=sticks.rows[i];
            NativePoint point{};
            if(!map.project(stick.x,stick.z,radius+2,point)) continue;
            circle(draw,&point,radius+1.5f,0xff292119,12);
            circle(draw,&point,radius,colour,12);
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        mapPreviewReady=false;
        api->Log(mod,"Stick map preview stopped after a HUD exception");
    }
}

unsigned pauseMapWithSticks(void* draw,uintptr_t site,const void* image,uint64_t originBits,
                           uint64_t sizeBits,const void* sites){
    using Draw=unsigned (*)(void*,uintptr_t,const void*,uint64_t,uint64_t,const void*);
    const unsigned result=reinterpret_cast<Draw>(originalPauseMap)(draw,site,image,originBits,sizeBits,sites);
    const unsigned group=hoveredMapGroup<8?hoveredMapGroup:focusedMapGroup;
    if(mapPreviewReady && draw && site && group<8)
        drawMapSticks(draw,site,std::bit_cast<NativePoint>(originBits),std::bit_cast<NativePoint>(sizeBits),group);
    return result;
}

bool installMapPreview(){
    return api->HookCall(mod,pauseMapCall,drawPauseMap,reinterpret_cast<void*>(&pauseMapWithSticks),
                         &originalPauseMap)!=0;
}
