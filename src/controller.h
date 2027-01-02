#pragma once

// Staging5 uses both the dispatcher and a wrapper that delegates to it.
// The first member of their context is the active site.
constexpr uint8_t gradeGridAction=27;
constexpr std::array<uint32_t,8> dispatchCalls{
    0x918633,0x923ec6,0x918fac,0x93000c,0x918111,0x9190d5,0x92abc9,0x92fb85
};
constexpr std::array<uint32_t,dispatchCalls.size()> dispatchTargets{
    0x915f00,0x915f00,0x917ad0,0x917ad0,0x917ad0,0x917ad0,0x917ad0,0x917ad0
};
void* dispatchOriginals[dispatchCalls.size()]{};
using DispatchAction=void (*)(uintptr_t,uint8_t,int);
enum class GridActionCapture { pass, consume, defer };
struct DeferredGridAction {
    bool pending=false;
    uintptr_t site=0, context=0;
    uint8_t action=0;
    int flags=0;
    ULONGLONG since=0;
    DispatchAction original=nullptr;
};
SRWLOCK deferredGridGuard=SRWLOCK_INIT;
DeferredGridAction deferredGrid{};
bool suppressPlacementGridUntilRelease=false;

bool editingStick(uintptr_t site){
    unsigned group,id;
    return gradeStickToolActive(site) && editor(site,group,id);
}

GridActionCapture captureGrid(uintptr_t context,uint8_t action){
    if(!controllerReady || fault || !context) return GridActionCapture::pass;
    __try {
        const auto site=field<uintptr_t>(context,0);
        if(!site) return GridActionCapture::pass;
        if(panelSite==site) return GridActionCapture::consume;
        if(action!=gradeGridAction || !guidesEnabled) return GridActionCapture::pass;
        int player=-1;
        if(api->Session(&player)) return GridActionCapture::pass;
        const bool backDown=(readPad(XUSER_MAX_COUNT,XINPUT_GAMEPAD_BACK).buttons&XINPUT_GAMEPAD_BACK)!=0;
        AcquireSRWLockExclusive(&deferredGridGuard);
        if(suppressPlacementGridUntilRelease){
            if(!backDown) suppressPlacementGridUntilRelease=false;
            ReleaseSRWLockExclusive(&deferredGridGuard);
            return GridActionCapture::consume;
        }
        if(deferredGrid.pending && deferredGrid.site==site && !backDown){
            // The input dispatcher may report button-up separately. The
            // pending press is replayed by the frame callback after release.
            ReleaseSRWLockExclusive(&deferredGridGuard);
            return GridActionCapture::consume;
        }
        ReleaseSRWLockExclusive(&deferredGridGuard);
        if(!backDown || !gradeStickToolActive(site)) return GridActionCapture::pass;
        unsigned group,id;
        if(editor(site,group,id))
            return editPadBinding==XINPUT_GAMEPAD_BACK?GridActionCapture::consume:GridActionCapture::pass;
        if(previewPadBinding!=XINPUT_GAMEPAD_BACK) return GridActionCapture::pass;
        group=selectedStickGroup(site);
        return group<8 && !groupHidden(site,group)
            ? GridActionCapture::defer : GridActionCapture::pass;
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        return GridActionCapture::pass;
    }
}

void deferGridAction(uintptr_t context,uint8_t action,int flags,DispatchAction original){
    __try {
        const auto site=field<uintptr_t>(context,0);
        if(!site) return;
        AcquireSRWLockExclusive(&deferredGridGuard);
        if(!deferredGrid.pending)
            deferredGrid={true,site,context,action,flags,GetTickCount64(),original};
        ReleaseSRWLockExclusive(&deferredGridGuard);
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        api->Log(mod,"Could not defer Grade grid action");
    }
}

void resolveDeferredGridAction(uintptr_t site,bool placementMode,bool backDown,
                               bool longHold,ULONGLONG now){
    DeferredGridAction forward{};
    bool shouldForward=false;
    AcquireSRWLockExclusive(&deferredGridGuard);
    if(!placementMode){
        deferredGrid={};
        suppressPlacementGridUntilRelease=false;
    } else if(longHold){
        if(deferredGrid.pending && deferredGrid.site==site) deferredGrid={};
        suppressPlacementGridUntilRelease=backDown;
    } else if(suppressPlacementGridUntilRelease && !backDown){
        suppressPlacementGridUntilRelease=false;
    } else if(deferredGrid.pending){
        if(deferredGrid.site!=site){
            deferredGrid={};
        } else if(now>=deferredGrid.since && now-deferredGrid.since>=holdTime){
            deferredGrid={};
            suppressPlacementGridUntilRelease=backDown;
        } else if(!backDown){
            forward=deferredGrid;
            deferredGrid={};
            shouldForward=true;
        }
    }
    ReleaseSRWLockExclusive(&deferredGridGuard);
    if(!shouldForward || !forward.original) return;
    __try {
        if(field<uintptr_t>(forward.context,0)==forward.site)
            forward.original(forward.context,forward.action,forward.flags);
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        api->Log(mod,"Deferred Grade grid action could not be forwarded");
    }
}

template<size_t slot>
void controllerAction(uintptr_t context,uint8_t action,int flags){
    const auto original=reinterpret_cast<DispatchAction>(dispatchOriginals[slot]);
    const auto capture=captureGrid(context,action);
    if(capture==GridActionCapture::pass) original(context,action,flags);
    else if(capture==GridActionCapture::defer)
        deferGridAction(context,action,flags,original);
}

// The game can also apply grade edits directly from the input loop. Keep
// adjustments, mode changes and Done from changing the stick under the panel.
constexpr std::array<uint32_t,3> heightCalls{0x91f496,0x92f49a,0x93037c};
constexpr std::array<uint32_t,3> editCalls{0x92f5ad,0x92e48c,0x8f70a9};
constexpr std::array<uint32_t,3> editTargets{0x10b0a40,0x10b0ba0,0x10b0ba0};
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

// This native interaction block tests the target, then checks the same
// bound Interact action (2) for a held press. The short-release path opens
// an editor only if it was previously inactive. Reuse the game's own Done
// routine when the user explicitly enables the toggle.
void* interactSiteOriginal=nullptr;
void* interactHeldOriginal=nullptr;
thread_local uintptr_t interactionSite=0;
uint8_t rememberInteractSite(uintptr_t site){
    const auto ok=reinterpret_cast<uint8_t(*)(uintptr_t)>(interactSiteOriginal)(site);
    interactionSite=ok?site:0;
    return ok;
}
bool finishShortInteract(uintptr_t site,bool held){
    if(held || !site || !editToggleReady || !editToggleEnabled ||
       !controllerReady || panelSite==site || fault || !editOriginals[1]) return false;
    __try {
        unsigned group=0,id=0;
        int player=-1;
        if(api->Session(&player) || !gradeStickToolActive(site) || !editor(site,group,id)) return false;
        reinterpret_cast<void(*)(uintptr_t)>(editOriginals[1])(site);
        api->Log(mod,"Interact finished stick editing group=%u id=%u",group,id);
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER){
        editToggleReady=false;
        api->Log(mod,"Interact toggle disabled after a native exception");
        return false;
    }
}
uint8_t interactHeld(uintptr_t bindings,uint8_t action,uint8_t device,uintptr_t input){
    const auto held=reinterpret_cast<uint8_t(*)(uintptr_t,uint8_t,uint8_t,uintptr_t)>(interactHeldOriginal)(
        bindings,action,device,input);
    const auto site=interactionSite;
    interactionSite=0;
    if(action==2) finishShortInteract(site,held!=0);
    return held;
}
bool installEditToggle(){
    return api->HookCall(mod,0x9236fa,0xc33d50,reinterpret_cast<void*>(&rememberInteractSite),&interactSiteOriginal) &&
           api->HookCall(mod,0x923756,0x10210,reinterpret_cast<void*>(&interactHeld),&interactHeldOriginal);
}

// Each of these verified staging5 direct calls evaluates a resolved native
// input binding and returns its float value. The mod reads its own raw inputs
// independently, so the game must see neutral input while the panel is open.
constexpr std::array<uint32_t,12> nativeInputCalls{
    0xefb4,0xefda,0xf230,0xf258,0xf399,0xf3c1,
    0xf496,0xf4bc,0xf826,0xf84c,0x1039f,0x103ce
};
void* nativeInputOriginals[nativeInputCalls.size()]{};
std::atomic<bool> nativeInputGateReady{false};
using NativeInputValue=float (*)(uintptr_t,uintptr_t,uint8_t,uint8_t,uintptr_t,int);
template<size_t slot>
float modalInputValue(uintptr_t binding,uintptr_t input,uint8_t a,uint8_t b,uintptr_t state,int mode){
    if(nativeInputGateReady && panelSite.load()!=0 && !fault) return 0.0f;
    return reinterpret_cast<NativeInputValue>(nativeInputOriginals[slot])(binding,input,a,b,state,mode);
}
template<size_t... I>
bool installNativeInputGate(std::index_sequence<I...>){
    const std::array<void*,sizeof...(I)> hooks{reinterpret_cast<void*>(&modalInputValue<I>)...};
    for(size_t i=0;i<nativeInputCalls.size();++i)
        if(!api->HookCall(mod,nativeInputCalls[i],0x36a0,hooks[i],&nativeInputOriginals[i])) return false;
    nativeInputGateReady=true;
    return true;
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
        if(!api->HookCall(mod,dispatchCalls[i],dispatchTargets[i],const_cast<void*>(dispatcherHooks[i]),
                          &dispatchOriginals[i])) return false;
    for(size_t i=0;i<heightCalls.size();++i)
        if(!api->HookCall(mod,heightCalls[i],0x10b0930,const_cast<void*>(heightHooks[i]),
                          &heightOriginals[i])) return false;
    for(size_t i=0;i<editCalls.size();++i)
        if(!api->HookCall(mod,editCalls[i],editTargets[i],const_cast<void*>(editHooks[i]),
                          &editOriginals[i])) return false;
    return true;
}
