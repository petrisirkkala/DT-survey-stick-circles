#pragma once
// The loader owns the persisted keyboard bindings and parses the key names.
struct Binding {const char* setting; const char* label; const char* initial;};
constexpr std::array<Binding,3> guideBindings{{
    {"toggle","All distance guides (show/hide)","Ctrl+Alt+C"},
    {"preview key","Stick preview (toggle)","CapsLock"},
    {"edit key","Circles (toggle) / Adjust radii (hold)","R"}
}};
// Keep legacy edit setting names and defaults. Each action can have its own pad button.
constexpr std::array<const char*,3> padSettings{"toggle controller button","preview controller button","edit controller button"};
constexpr std::array<WORD,3> padDefaults{0,XINPUT_GAMEPAD_BACK,XINPUT_GAMEPAD_A};
constexpr WORD defaultEditPad=XINPUT_GAMEPAD_A;
std::atomic<WORD> editPadBinding{defaultEditPad}, previewPadBinding{XINPUT_GAMEPAD_BACK}, togglePadBinding{0};
struct PadButton { WORD bit; const char* name; };
constexpr PadButton padButtons[]{
    {XINPUT_GAMEPAD_A,"A"},{XINPUT_GAMEPAD_B,"B"},{XINPUT_GAMEPAD_X,"X"},{XINPUT_GAMEPAD_Y,"Y"},
    {XINPUT_GAMEPAD_BACK,"Back"},{XINPUT_GAMEPAD_START,"Start"},
    {XINPUT_GAMEPAD_LEFT_SHOULDER,"LB"},{XINPUT_GAMEPAD_RIGHT_SHOULDER,"RB"},
    {XINPUT_GAMEPAD_LEFT_THUMB,"LS click"},{XINPUT_GAMEPAD_RIGHT_THUMB,"RS click"},
    {XINPUT_GAMEPAD_DPAD_UP,"D-pad up"},{XINPUT_GAMEPAD_DPAD_DOWN,"D-pad down"},
    {XINPUT_GAMEPAD_DPAD_LEFT,"D-pad left"},{XINPUT_GAMEPAD_DPAD_RIGHT,"D-pad right"}
};
constexpr WORD parsePad(std::string_view value,WORD fallback){
    if(value=="none") return 0;
    for(const auto& item:padButtons) if(value==item.name) return item.bit;
    return fallback;
}
constexpr WORD parseEditPad(std::string_view value){return parsePad(value,defaultEditPad);}
constexpr const char* editPadName(WORD button){
    for(const auto& item:padButtons) if(button==item.bit) return item.name;
    return "none";
}
constexpr bool configuredEditPadDown(WORD buttons,WORD binding){return (buttons&binding)!=0;}
std::atomic<WORD>& padSetting(unsigned i){return i==0?togglePadBinding:i==1?previewPadBinding:editPadBinding;}
void loadEditPad(){
    for(unsigned i=0;i<3;++i){
        char value[24]{};
        api->Setting(mod,padSettings[i],value,sizeof value);
        padSetting(i)=parsePad(value,padDefaults[i]);
    }
}
bool savePad(unsigned i,WORD button){
    if(!api->SetSetting(mod,padSettings[i],editPadName(button))) return false;
    padSetting(i)=button;
    return true;
}
bool saveEditPad(WORD button){return savePad(2,button);}
constexpr bool canRemoveBinding(unsigned row,bool otherRoute){return row!=2 || otherRoute;}
std::string padBindingWarning(unsigned index){
    const WORD button=padSetting(index);
    if(!button) return {};
    std::string warning;
    for(unsigned i=0;i<3;++i) if(i!=index && padSetting(i)==button){
        if(!warning.empty()) warning+="; ";
        warning+=guideBindings[i].label;
        if(i && index) warning+=" (different mode)";
    }
    if(!warning.empty()) warning="Also used by mod: "+warning;
    if(api && api->game_id && !std::strcmp(api->game_id,"d92831bb5c11")){
        const char* uses=nullptr;
        switch(button){
            case XINPUT_GAMEPAD_A: uses="Jump; confirm; vehicle controls"; break;
            case XINPUT_GAMEPAD_B: uses="Tool; cancel; vehicle controls"; break;
            case XINPUT_GAMEPAD_X: uses="Use; photo UI"; break;
            case XINPUT_GAMEPAD_Y: uses="Action wheel"; break;
            case XINPUT_GAMEPAD_BACK: uses="Grade grid; respawn; put chain away"; break;
            case XINPUT_GAMEPAD_LEFT_THUMB: uses="Look behind"; break;
            case XINPUT_GAMEPAD_RIGHT_THUMB: uses="Change view"; break;
            case XINPUT_GAMEPAD_LEFT_SHOULDER: uses="Next group / swap tool; camera stick; hydraulics"; break;
            case XINPUT_GAMEPAD_RIGHT_SHOULDER: uses="Right track; trailer jack"; break;
            case XINPUT_GAMEPAD_START: uses="Esc menu"; break;
            case XINPUT_GAMEPAD_DPAD_UP: case XINPUT_GAMEPAD_DPAD_DOWN:
            case XINPUT_GAMEPAD_DPAD_LEFT: case XINPUT_GAMEPAD_DPAD_RIGHT: uses="Camera, movement and vehicle controls"; break;
        }
        if(uses){if(!warning.empty()) warning+=". "; warning+="Game default: "; warning+=uses;}
    }
    return warning;
}
struct CapturedKey {std::string value, chip;};
CapturedKey keyBindingFor(ImGuiKey key,bool ctrl,bool alt,bool shift){
    const char* name=nullptr; const char* chip=nullptr;
    char formatted[24]{};
    if(key>=ImGuiKey_A && key<=ImGuiKey_Z){formatted[0]=char('A'+key-ImGuiKey_A); name=formatted;}
    else if(key>=ImGuiKey_0 && key<=ImGuiKey_9){formatted[0]=char('0'+key-ImGuiKey_0); name=formatted;}
    else if(key>=ImGuiKey_F1 && key<=ImGuiKey_F24){std::snprintf(formatted,sizeof formatted,"F%d",int(key-ImGuiKey_F1+1)); name=formatted;}
    else switch(key){
        case ImGuiKey_Space: name="Space"; break;
        case ImGuiKey_CapsLock: name="CapsLock"; chip="Caps"; break;
        case ImGuiKey_Tab: name="Tab"; break;
        case ImGuiKey_Enter: name="Enter"; break;
        case ImGuiKey_Backspace: name="Backspace"; chip="Bksp"; break;
        case ImGuiKey_PageUp: name="PageUp"; chip="PgUp"; break;
        case ImGuiKey_PageDown: name="PageDown"; chip="PgDn"; break;
        case ImGuiKey_Home: name="Home"; break;
        case ImGuiKey_End: name="End"; break;
        case ImGuiKey_Insert: name="Insert"; chip="Ins"; break;
        case ImGuiKey_Delete: name="Delete"; chip="Del"; break;
        case ImGuiKey_LeftArrow: name="Left"; break;
        case ImGuiKey_RightArrow: name="Right"; break;
        case ImGuiKey_UpArrow: name="Up"; break;
        case ImGuiKey_DownArrow: name="Down"; break;
        case ImGuiKey_Pause: name="Pause"; break;
        case ImGuiKey_ScrollLock: name="ScrollLock"; chip="ScrLk"; break;
        default: break;
    }
    if(!name) return {};
    std::string prefix;
    if(ctrl) prefix+="Ctrl+";
    if(alt) prefix+="Alt+";
    if(shift) prefix+="Shift+";
    return {prefix+name,prefix+(chip?chip:name)};
}
CapturedKey readBindingPress(){
    const auto& io=ImGui::GetIO();
    for(int key=ImGuiKey_NamedKey_BEGIN;key<ImGuiKey_NamedKey_END;++key){
        const auto candidate=keyBindingFor(ImGuiKey(key),io.KeyCtrl,io.KeyAlt,io.KeyShift);
        if(!candidate.value.empty() && ImGui::IsKeyPressed(ImGuiKey(key),false)) return candidate;
    }
    return {};
}
std::string bindingChip(unsigned index){
    char text[64]{};
    api->KeyName(mod,guideBindings[index].setting,text,sizeof text);
    return text;
}
#include "game_default_keys.h"
std::string sharedBindingWarning(unsigned index,const std::array<std::string,3>& chips){
    if(index>=chips.size() || chips[index].empty()) return {};
    std::string warning;
    for(unsigned other=0;other<chips.size();++other){
        if(other==index || chips[other]!=chips[index]) continue;
        if(!warning.empty()) warning+="; ";
        warning+=guideBindings[other].label;
        if(index!=0 && other!=0) warning+=" (different mode)";
    }
    return warning;
}
std::string bindingWarning(unsigned index,const std::array<std::string,3>& chips){
    std::string warning=sharedBindingWarning(index,chips);
    if(!warning.empty()) warning="Also used by mod: "+warning;
    if(api && api->game_id && !std::strcmp(api->game_id,"d92831bb5c11")){
        if(const auto* actions=stagingDefaultUse(chips[index])){
            if(!warning.empty()) warning+=". ";
            warning+="Game default: "; warning+=actions;
        }
    }
    return warning;
}

#include "joystick_buttons.h"
