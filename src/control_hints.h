#pragma once

// 8bc760ee0dcf. The HUD calls this builder for the expanded Grade sticks
// controls before it measures and lays out the list.
constexpr uint32_t gradeControlsCall=0x13304b7;
constexpr uint32_t buildGradeControls=0x132d720;
constexpr uint32_t appendControlRow=0x131c8a0;
void* originalGradeControls=nullptr;
bool controlHintsFault=false;

struct ControlRows {void* data; size_t count,capacity;};
// The game's row helper moves the key string into its own storage. Use only
// inline strings so there is no allocation owned by this DLL.
struct ControlKey {char* data; size_t length; char inlineData[16];};
static_assert(sizeof(ControlRows)==24 && sizeof(ControlKey)==32 &&
              offsetof(ControlKey,inlineData)==16);
using AppendControlRow=void (*)(ControlRows*,const char*,size_t,ControlKey*);
using BuildGradeControls=ControlRows* (*)(ControlRows*,uintptr_t,uint8_t,float);

template<size_t LabelLength,size_t KeyLength>
void addControlHint(ControlRows* rows,const char (&label)[LabelLength],const char (&key)[KeyLength]){
    static_assert(KeyLength<=16);
    ControlKey hint{};
    hint.data=hint.inlineData;
    hint.length=KeyLength-1;
    std::memcpy(hint.inlineData,key,KeyLength);
    reinterpret_cast<AppendControlRow>(api->game+appendControlRow)(rows,label,LabelLength-1,&hint);
}

template<size_t LabelLength>
void addBindingHint(ControlRows* rows,const char (&label)[LabelLength],unsigned index){
    ControlKey hint{};
    hint.data=hint.inlineData;
    if(!api->KeyName(mod,guideBindings[index].setting,hint.inlineData,sizeof hint.inlineData)) return;
    hint.length=std::strlen(hint.inlineData);
    if(hint.length) reinterpret_cast<AppendControlRow>(api->game+appendControlRow)(rows,label,LabelLength-1,&hint);
}

ControlRows* gradeControlsWithHints(ControlRows* rows,uintptr_t site,uint8_t input,float scale){
    auto* result=reinterpret_cast<BuildGradeControls>(originalGradeControls)(rows,site,input,scale);
    if(controlHintsFault || fault || !guidesEnabled || !result || result!=rows || !site) return result;
    __try {
        int player=-1;
        if(!rows->data || !rows->count || rows->count>rows->capacity || rows->capacity>64 ||
           api->Session(&player)) return result;
        unsigned editedGroup=0,editedId=0;
        const bool editing=gradeStickToolActive(site) && editor(site,editedGroup,editedId);
        const bool shown=editing && circlesShownFor(editedGroup,editedId);
        const auto group=selectedStickGroup(site);
        const bool placement=gradeStickToolActive(site) && !editing &&
                             group<8 && !groupHidden(site,group);
        if(input==0){
            if(editing){
                if(shown) addBindingHint(rows,"Hide circles (tap)",2);
                else addBindingHint(rows,"Show circles (tap)",2);
                addBindingHint(rows,"Adjust radii (hold)",2);
            } else if(placement){
                switch(placementPreviewMode.load()){
                    case PlacementPreviewMode::off: addBindingHint(rows,"Stick preview: off",1); break;
                    case PlacementPreviewMode::crosshair: addBindingHint(rows,"Stick preview: crosshair",1); break;
                    case PlacementPreviewMode::segment: addBindingHint(rows,"Stick preview: from stick",1); break;
                    case PlacementPreviewMode::reverse: addBindingHint(rows,"Stick preview: to stick",1); break;
                }
            }
        } else if(controllerReady){
            if(editing){
                if(editPadBinding==XINPUT_GAMEPAD_BACK){
                    if(shown) addControlHint(rows,"Hide circles","Back (tap)");
                    else addControlHint(rows,"Show circles","Back (tap)");
                    addControlHint(rows,"Adjust radii","Back (hold)");
                } else {
                    if(shown) addControlHint(rows,"Hide circles","A (tap)");
                    else addControlHint(rows,"Show circles","A (tap)");
                    addControlHint(rows,"Adjust radii","A (hold)");
                }
            } else if(placement){
                switch(placementPreviewMode.load()){
                    case PlacementPreviewMode::off: addControlHint(rows,"Stick preview: off","Back (hold)"); break;
                    case PlacementPreviewMode::crosshair: addControlHint(rows,"Stick preview: crosshair","Back (hold)"); break;
                    case PlacementPreviewMode::segment: addControlHint(rows,"Stick preview: from stick","Back (hold)"); break;
                    case PlacementPreviewMode::reverse: addControlHint(rows,"Stick preview: to stick","Back (hold)"); break;
                }
            }
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        controlHintsFault=true;
        api->Log(mod,"Grade stick control hints disabled after a HUD exception");
    }
    return result;
}

bool installControlHints(){
    constexpr uint8_t expected[]{0x41,0x54,0x55,0x57,0x56,0x53,0x48,0x81,0xec,0xa0,0x00,0x00};
    if(std::memcmp(api->game+appendControlRow,expected,sizeof expected))
        return false;
    return api->HookCall(mod,gradeControlsCall,buildGradeControls,
                         reinterpret_cast<void*>(&gradeControlsWithHints),&originalGradeControls)!=0;
}
