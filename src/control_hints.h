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

ControlRows* gradeControlsWithHints(ControlRows* rows,uintptr_t site,uint8_t input,float scale){
    auto* result=reinterpret_cast<BuildGradeControls>(originalGradeControls)(rows,site,input,scale);
    if(controlHintsFault || fault || !guidesEnabled || !result || result!=rows || !site) return result;
    __try {
        int player=-1;
        if(!rows->data || !rows->count || rows->count>rows->capacity || rows->capacity>64 ||
           api->Session(&player)) return result;
        const bool editing=editingStick(site);
        const auto group=selectedStickGroup(site);
        const bool placement=gradeStickToolActive(site) && !editing &&
                             group<8 && !groupHidden(site,group);
        if(input==0){
            if(editing){
                addControlHint(rows,"Toggle circles","Space (tap)");
                addControlHint(rows,"Adjust radii","Space (hold)");
            } else if(placement){
                addControlHint(rows,"Toggle stick preview","Caps Lock");
            }
        } else if(controllerReady){
            if(editing){
                addControlHint(rows,"Toggle circles","Back (tap)");
                addControlHint(rows,"Adjust radii","Back (hold)");
            } else if(placement){
                addControlHint(rows,"Toggle stick preview","Back (hold)");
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
