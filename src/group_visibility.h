#pragma once

// Local view and input state. None of these values is a game setting or a
// replicated property. The frame callback saves the mask in the mod's data.
std::atomic<uintptr_t> visibilitySite{0};
std::atomic<unsigned> hiddenGroupMask{0};
std::atomic<bool> visibilityReady{false},visibilityDirty{false};
std::atomic<bool> visibilityHooks{false};

void selectVisibilitySite(uintptr_t site){
    if(visibilitySite==site) return;
    visibilityReady=false;
    hiddenGroupMask=0;
    visibilityDirty=false;
    visibilitySite=site;
}

bool groupHidden(uintptr_t site,unsigned group){
    return hideFeatureEnabled && visibilityHooks && visibilityReady && site && site==visibilitySite &&
           group<8 && (hiddenGroupMask.load()&(1u<<group));
}

// Removing the last stick must release the group's local hide state.
bool clearGroupHidden(uintptr_t site,unsigned group){
    if(!site || visibilitySite!=site || group>=8) return false;
    const unsigned bit=1u<<group;
    if(!(hiddenGroupMask.fetch_and(~bit)&bit)) return false;
    visibilityDirty=true;
    return true;
}

void clearEmptyHiddenGroups(uintptr_t site,const Survey& view){
    if(view.site!=site || !site || visibilitySite!=site || !hiddenGroupMask) return;
    for(unsigned group=0;group<8;++group)
        if(!view.groups[group].count) clearGroupHidden(site,group);
}

bool editedGroupHidden(uintptr_t site){
    return site && visibilityReady && hiddenGroupMask &&
           groupHidden(site,field<unsigned>(site,0x1b24));
}

void clearHiddenTargets(uintptr_t site){
    if(!hiddenGroupMask || visibilitySite!=site) return;
    __try {
        // Same empty group/ID pair as the game's normal targeting and editor.
        constexpr uint64_t noTarget=0xffffffff;
        for(size_t offset:{size_t(0x1b14),size_t(0x1b1c),size_t(0x1b24)})
            if(groupHidden(site,field<unsigned>(site,offset)))
                std::memcpy(reinterpret_cast<void*>(site+offset),&noTarget,sizeof noTarget);
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        visibilityHooks=false;
        api->Log(mod,"Group visibility disabled after a targeting exception");
    }
}

void* pickOriginal=nullptr;
void pickVisibleStick(uintptr_t site){
    reinterpret_cast<void(*)(uintptr_t)>(pickOriginal)(site);
    clearHiddenTargets(site);
}

struct StickDrawItems {const unsigned char* data; size_t count,capacity;};
thread_local uintptr_t hiddenStickTransform=0;
void* shaftDetailsOriginal=nullptr;
void* markDetailsOriginal=nullptr;

bool omitShaft(uintptr_t site,StickDrawItems* items,uintptr_t groupColour){
    const uintptr_t colours=site+0x13d4;
    if(!hiddenGroupMask || groupColour<colours || groupColour-colours>=8*12 ||
       (groupColour-colours)%12 || !groupHidden(site,unsigned((groupColour-colours)/12)) ||
       uintptr_t(items)!=site+0x16cb0) return false;
    __try {
        // The builder just appended one plain 0x120-byte shaft record.
        if(!items->data || !items->count || items->count>items->capacity ||
           items->capacity>1000000) return false;
        const auto* shaft=items->data+0x120*(items->count-1);
        if(field<unsigned>(reinterpret_cast<uintptr_t>(shaft),0x70)!=6) return false;
        --items->count;
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        visibilityHooks=false;
        api->Log(mod,"Group visibility disabled after a draw-list exception");
        return false;
    }
}
void drawShaftDetails(uintptr_t site,StickDrawItems* items,uintptr_t transform,float height,
                      uintptr_t colour,uint8_t type){
    hiddenStickTransform=0;
    if(omitShaft(site,items,colour)){
        hiddenStickTransform=transform;
        return;
    }
    reinterpret_cast<void(*)(uintptr_t,StickDrawItems*,uintptr_t,float,uintptr_t,uint8_t)>(
        shaftDetailsOriginal)(site,items,transform,height,colour,type);
}
void drawMarkDetails(uintptr_t site,StickDrawItems* items,uintptr_t transform,float height,
                     uintptr_t colour,uintptr_t motion,uint8_t type){
    const bool omit=hiddenStickTransform && hiddenStickTransform==transform;
    hiddenStickTransform=0;
    if(!omit)
        reinterpret_cast<void(*)(uintptr_t,StickDrawItems*,uintptr_t,float,uintptr_t,uintptr_t,uint8_t)>(
            markDetailsOriginal)(site,items,transform,height,colour,motion,type);
}

void* placementOriginals[3]{};
template<size_t slot>
bool canPlaceVisibleStick(uintptr_t site,void* output){
    if(hiddenGroupMask && groupHidden(site,selectedStickGroup(site))) return false;
    return reinterpret_cast<bool(*)(uintptr_t,void*)>(placementOriginals[slot])(site,output);
}

void* targetActionOriginals[2]{};
template<size_t slot>
void editVisibleTarget(uintptr_t site,uint64_t target){
    if(!groupHidden(site,static_cast<unsigned>(target)))
        reinterpret_cast<void(*)(uintptr_t,uint64_t)>(targetActionOriginals[slot])(site,target);
}

// The pause panel uses native button IDs and navigation. Use a child ID for
// Show/Hide, then put the cursor and ID stack back for the game's Remove.
thread_local uintptr_t pauseSite=0;
thread_local unsigned pauseGroup=8;
void* pauseLayoutOriginal=nullptr;
void* pauseGroupOriginal=nullptr;
void* removeButtonOriginal=nullptr;

void* pauseLayout(void* layout,uintptr_t site){
    resetMapPreview();
    pauseSite=site;
    pauseGroup=8;
    return reinterpret_cast<void*(*)(void*,uintptr_t)>(pauseLayoutOriginal)(layout,site);
}
void pauseGroupId(unsigned group){
    pauseGroup=group;
    reinterpret_cast<void(*)(unsigned)>(pauseGroupOriginal)(group);
}
using NativeButton=int (*)(const char*,int,uint8_t,float,const char*,float);
int groupVisibilityButton(const char* label,int style,uint8_t flags,float pad,
                          const char* key,float extra){
    const auto button=reinterpret_cast<NativeButton>(removeButtonOriginal);
    if(hideFeatureEnabled && visibilityHooks && visibilityReady && pauseSite && pauseSite==visibilitySite && pauseGroup<8){
        const auto* game=api->game;
        const auto raw=reinterpret_cast<uint64_t(*)()>(game+0x1849490)();
        const auto cursor=std::bit_cast<NativePoint>(raw);
        const auto setCursor=reinterpret_cast<void(*)(const NativePoint*)>(game+0x18494b0);
        const auto measure=reinterpret_cast<float(*)(const char*,float,const char*,float)>(game+0x137a970);
        const auto scale=reinterpret_cast<float(*)()>(game+0x18440b0)();
        const bool hidden=groupHidden(pauseSite,pauseGroup);
        const char* toggle=hidden?"Show###stick_visibility":"Hide###stick_visibility";
        const NativePoint left{cursor.x-measure(toggle,pad,nullptr,0)-8*scale,cursor.y};
        setCursor(&left);
        reinterpret_cast<void(*)(unsigned)>(game+0x1864ea0)(0x5343);
        const bool clicked=button(toggle,style,flags,pad,nullptr,0)!=0;
        captureMapGroup(pauseGroup);
        reinterpret_cast<void(*)()>(game+0x18746b0)();
        setCursor(&cursor);
        if(clicked){
            hiddenGroupMask.fetch_xor(1u<<pauseGroup);
            visibilityDirty=true;
            clearHiddenTargets(pauseSite);
            api->Log(mod,"Stick group %u %s locally",pauseGroup,hidden?"shown":"hidden");
        }
    }
    const auto result=button(label,style,flags,pad,key,extra);
    if(result && visibilityHooks && visibilityReady && clearGroupHidden(pauseSite,pauseGroup))
        api->Log(mod,"Stick group %u visibility reset on Remove",pauseGroup);
    captureMapGroup(pauseGroup);
    return result;
}

bool installGroupVisibility(){
    return api->HookCall(mod,0x11c9ef8,0x11c7760,reinterpret_cast<void*>(&drawShaftDetails),&shaftDetailsOriginal) &&
           api->HookCall(mod,0x11c9f2a,0x11c7950,reinterpret_cast<void*>(&drawMarkDetails),&markDetailsOriginal) &&
           api->HookCall(mod,0xd26463,0x11c6940,reinterpret_cast<void*>(&pickVisibleStick),&pickOriginal) &&
           api->HookCall(mod,0x11c6185,0x11c4ac0,reinterpret_cast<void*>(&canPlaceVisibleStick<0>),&placementOriginals[0]) &&
           api->HookCall(mod,0x11c6811,0x11c4ac0,reinterpret_cast<void*>(&canPlaceVisibleStick<1>),&placementOriginals[1]) &&
           api->HookCall(mod,0x11cb3e5,0x11c4ac0,reinterpret_cast<void*>(&canPlaceVisibleStick<2>),&placementOriginals[2]) &&
           api->HookCall(mod,0x97ec9b,0x11c6490,reinterpret_cast<void*>(&editVisibleTarget<0>),&targetActionOriginals[0]) &&
           api->HookCall(mod,0x97c8e8,0x11c61f0,reinterpret_cast<void*>(&editVisibleTarget<1>),&targetActionOriginals[1]) &&
           api->HookCall(mod,0x12b2ad8,0x12b09c0,reinterpret_cast<void*>(&pauseLayout),&pauseLayoutOriginal) &&
           api->HookCall(mod,0x12b4e47,0x1864ea0,reinterpret_cast<void*>(&pauseGroupId),&pauseGroupOriginal) &&
           api->HookCall(mod,0x12b4ea5,0x137aaf0,reinterpret_cast<void*>(&groupVisibilityButton),&removeButtonOriginal);
}
