#pragma once

// 8bc760ee0dcf. Both of the game's action tables dispatch player.grid
// (action 27) to the same settings toggle. The dispatcher takes a context
// whose first member is the active site.
constexpr uint32_t dispatch=0x9669f0;
constexpr uint8_t gradeGridAction=27;
constexpr std::array<uint32_t,8> dispatchCalls{
    0x968c47,0x969108,0x9695d5,0x969b52,0x978fc9,0x97b4a0,0x97ff3e,0x980872
};
void* dispatchOriginals[dispatchCalls.size()]{};

bool editingStick(uintptr_t site){
    unsigned group,id;
    return site && field<int>(site,0xa88)==1 && editor(site,group,id);
}

bool captureGrid(uintptr_t context,uint8_t action){
    if(!controllerReady || fault || !context) return false;
    __try {
        const auto site=field<uintptr_t>(context,0);
        if(!site) return false;
        if(panelSite==site) return true;
        if(action!=gradeGridAction || !guidesEnabled || !editingStick(site)) return false;
        int player=-1;
        if(api->Session(&player)) return false;
        return (readPad(XUSER_MAX_COUNT,XINPUT_GAMEPAD_BACK).buttons&XINPUT_GAMEPAD_BACK)!=0;
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

template<size_t slot>
void controllerAction(uintptr_t context,uint8_t action,int flags){
    if(!captureGrid(context,action))
        reinterpret_cast<void(*)(uintptr_t,uint8_t,int)>(dispatchOriginals[slot])(context,action,flags);
}

// The game can also apply grade edits directly from the input loop. Keep
// adjustments, mode changes and Done from changing the stick under the panel.
constexpr std::array<uint32_t,3> heightCalls{0x970d91,0x980a48,0x980cd0};
constexpr std::array<uint32_t,3> editCalls{0x97f8c4,0x980edc,0x979e21};
constexpr std::array<uint32_t,3> editTargets{0x11c63f0,0x11c63f0,0x11c6540};
void* heightOriginals[heightCalls.size()]{};
void* editOriginals[editCalls.size()]{};

template<size_t slot>
void controllerHeight(uintptr_t site,int delta){
    if((!controllerReady || panelSite!=site) && !editedGroupHidden(site))
        reinterpret_cast<void(*)(uintptr_t,int)>(heightOriginals[slot])(site,delta);
}
template<size_t slot>
void controllerEdit(uintptr_t site){
    if((!controllerReady || panelSite!=site) && !editedGroupHidden(site))
        reinterpret_cast<void(*)(uintptr_t)>(editOriginals[slot])(site);
}

bool installController(){
    const void* const dispatcherHooks[]{
        reinterpret_cast<void*>(&controllerAction<0>),reinterpret_cast<void*>(&controllerAction<1>),
        reinterpret_cast<void*>(&controllerAction<2>),reinterpret_cast<void*>(&controllerAction<3>),
        reinterpret_cast<void*>(&controllerAction<4>),reinterpret_cast<void*>(&controllerAction<5>),
        reinterpret_cast<void*>(&controllerAction<6>),reinterpret_cast<void*>(&controllerAction<7>)
    };
    const void* const heightHooks[]{
        reinterpret_cast<void*>(&controllerHeight<0>),reinterpret_cast<void*>(&controllerHeight<1>),
        reinterpret_cast<void*>(&controllerHeight<2>)
    };
    const void* const editHooks[]{
        reinterpret_cast<void*>(&controllerEdit<0>),reinterpret_cast<void*>(&controllerEdit<1>),
        reinterpret_cast<void*>(&controllerEdit<2>)
    };
    for(size_t i=0;i<dispatchCalls.size();++i)
        if(!api->HookCall(mod,dispatchCalls[i],dispatch,const_cast<void*>(dispatcherHooks[i]),
                          &dispatchOriginals[i])) return false;
    for(size_t i=0;i<heightCalls.size();++i)
        if(!api->HookCall(mod,heightCalls[i],0x11c62f0,const_cast<void*>(heightHooks[i]),
                          &heightOriginals[i])) return false;
    for(size_t i=0;i<editCalls.size();++i)
        if(!api->HookCall(mod,editCalls[i],editTargets[i],const_cast<void*>(editHooks[i]),
                          &editOriginals[i])) return false;
    return true;
}
