#pragma once
// The loader owns the persisted keyboard bindings and parses the key names.
struct Binding {const char* setting; const char* label; const char* initial;};
constexpr std::array<Binding,3> guideBindings{{
    {"toggle","Show / hide all distance guides","Ctrl+Alt+C"},
    {"preview key","Toggle placement preview","CapsLock"},
    {"edit key","Toggle circles / adjust radii (hold)","R"}
}};
// A is Jump and is unused during stick editing; Back remains a legacy option.
constexpr char editPadSetting[]="edit controller button";
constexpr WORD defaultEditPad=XINPUT_GAMEPAD_A;
std::atomic<WORD> editPadBinding{defaultEditPad};
constexpr WORD parseEditPad(const std::string_view value){
    return value=="Back" ? XINPUT_GAMEPAD_BACK : defaultEditPad;
}
constexpr const char* editPadName(WORD button){return button==XINPUT_GAMEPAD_BACK?"Back":"A";}
constexpr bool configuredEditPadDown(WORD buttons,WORD binding){return (buttons&binding)!=0;}
void loadEditPad(){
    char value[24]{};
    api->Setting(mod,editPadSetting,value,sizeof value);
    editPadBinding=parseEditPad(value);
}
bool saveEditPad(WORD button){
    if(!api->SetSetting(mod,editPadSetting,editPadName(button))) return false;
    editPadBinding=button;
    return true;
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
bool bindingConflict(unsigned index,const std::string& chip){
    // Preview and edit act in disjoint situations, so they may share a key.
    for(unsigned other=0;other<guideBindings.size();++other)
        if(other!=index && (index==0 || other==0) && bindingChip(other)==chip) return true;
    return false;
}
