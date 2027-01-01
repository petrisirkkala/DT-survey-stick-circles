#pragma once

// Included inside survey.cpp's private namespace.
#include "key_bindings.h"
constexpr int adjustment=5;
int stepRadius(int radius,int direction){
    if(!direction) return radius;
    const int next=std::clamp(direction>0?(radius/adjustment+1)*adjustment:
                             ((radius-1)/adjustment)*adjustment,minRadius,maxRadius);
    return next<minActiveRadius?0:next;
}
constexpr ULONGLONG holdTime=500;
unsigned stepOpacity(unsigned value,int direction){
    const int v=int(value);
    const int next=direction>0?(v/10+1)*10:((v-1)/10)*10;
    return unsigned(std::clamp(next,10,100));
}
int padHorizontalStep(WORD direction,int step,ULONGLONG now,WORD& previous,ULONGLONG& repeatAt,bool settings){
    if(!step){ previous=0; return 0; }
    if(direction!=previous){
        previous=direction;
        repeatAt=now+400;
        return step;
    }
    if(now<repeatAt) return 0;
    repeatAt=now+(settings?160:120);
    return step;
}
// Publish the edited stick's actual persistent circle visibility to the HUD.
std::atomic<uint64_t> circleHint{0};
constexpr uint64_t circleHintState(unsigned group,unsigned id,bool visible){
    return (uint64_t(group+1)<<33)|(uint64_t(id)<<1)|uint64_t(visible);
}
bool circlesShownFor(unsigned group,unsigned id){
    return circleHint.load()==circleHintState(group,id,true);
}
std::atomic<uintptr_t> panelSite{0};
std::atomic<bool> guidesEnabled{true};
std::atomic<bool> controllerReady{false};

struct PadInput {
    DWORD slot=XUSER_MAX_COUNT;
    WORD buttons=0;
};

PadInput readPad(DWORD preferred=XUSER_MAX_COUNT,WORD preferredButton=0){
    XINPUT_STATE state{};
    if(preferred<XUSER_MAX_COUNT){
        if(XInputGetState(preferred,&state)==ERROR_SUCCESS)
            return {preferred,state.Gamepad.wButtons};
        return {};
    }
    PadInput first;
    for(DWORD slot=0;slot<XUSER_MAX_COUNT;++slot){
        if(XInputGetState(slot,&state)!=ERROR_SUCCESS) continue;
        if(first.slot==XUSER_MAX_COUNT) first={slot,state.Gamepad.wButtons};
        if(state.Gamepad.wButtons&preferredButton) return {slot,state.Gamepad.wButtons};
    }
    return first;
}

enum class Gesture { none, tap, hold };
struct Press {
    bool down=false;
    bool armed=false;
    ULONGLONG since=0;
    uintptr_t site=0;
    unsigned group=0,id=0;

    Gesture update(bool held,bool eligible,uintptr_t currentSite,unsigned currentGroup,
                   unsigned currentId,ULONGLONG now){
        const bool same=site==currentSite && group==currentGroup && id==currentId;
        if(down && (!eligible || !same)) armed=false;
        Gesture result=Gesture::none;
        if(held && !down && eligible){
            armed=true;
            since=now;
            site=currentSite;
            group=currentGroup;
            id=currentId;
        }
        if(armed && now-since>=holdTime){
            result=Gesture::hold;
            armed=false;
        } else if(armed && !held){
            result=Gesture::tap;
            armed=false;
        }
        down=held;
        return result;
    }
};

bool parseRadius(const char* input,int& result){
    char normalized[24]{};
    const size_t size=std::strlen(input);
    if(size>=sizeof normalized) return false;
    std::copy_n(input,size,normalized);
    std::replace(normalized,normalized+size,',','.');
    double metres=0.0;
    const auto parse=std::from_chars(normalized,normalized+size,metres,std::chars_format::fixed);
    if(parse.ec!=std::errc{} || parse.ptr!=normalized+size ||
       !(metres>=minRadius/100.0 && metres<=maxRadius/100.0)) return false;
    const int cm=int(std::lround(100.0*metres));
    if(!validRadius(cm)) return false;
    result=cm;
    return true;
}

Radii loadRadii(){
    char setting[32]{};
    if(!api->Setting(mod,"radii cm",setting,sizeof setting)) return defaultRadii;
    Radii values{};
    const char* end=setting+std::strlen(setting);
    const auto first=std::from_chars(setting,end,values[0]);
    if(first.ec!=std::errc{} || first.ptr==end || *first.ptr!=' ') return defaultRadii;
    const auto second=std::from_chars(first.ptr+1,end,values[1]);
    if(second.ec!=std::errc{} || second.ptr!=end || !validRadius(values[0]) ||
       !validRadius(values[1])) return defaultRadii;
    return values;
}

enum class PanelItem { tabs=-1, orange, yellow, group };

PanelItem movePanelFocus(PanelItem item,int vertical,int horizontal,bool wrap){
    constexpr int first=int(PanelItem::tabs), last=int(PanelItem::group);
    int index=int(item);
    if(vertical){
        index+=vertical;
        if(wrap && index<first) return PanelItem::group;
        if(wrap && index>last) return PanelItem::tabs;
        return static_cast<PanelItem>(std::clamp(index,first,last));
    }
    (void)horizontal;
    return item;
}

void drawPanelFocus(ImDrawList* draw,ImVec2 a,ImVec2 b){
    const float margin=3*paper::S();
    paper::Frame(draw,ImVec2(a.x-margin,a.y-margin),ImVec2(b.x+margin,b.y+margin),
                 paper::Px(1.5f),paper::kRed);
}

bool dialogButton(const char* label,const char* key,bool primary,bool focused,bool enabled=true){
    const float scale=paper::S(), height=paper::RowH();
    const float padding=11*scale, gap=9*scale;
    ImVec2 labelSize,keySize;
    {
        paper::Font font(paper::fBold,paper::kCaps);
        labelSize=ImGui::CalcTextSize(label);
    }
    {
        paper::Font font(paper::fMono,paper::kSmall);
        keySize=ImGui::CalcTextSize(key);
    }
    const float width=2*padding+labelSize.x+(key[0]?gap+keySize.x:0);
    const ImVec2 a=ImGui::GetCursorScreenPos(), b(a.x+width,a.y+height);
    ImGui::BeginDisabled(!enabled);
    const bool clicked=ImGui::InvisibleButton(label,ImVec2(width,height));
    const bool hovered=ImGui::IsItemHovered(), pressed=ImGui::IsItemActive();
    ImGui::EndDisabled();

    auto* draw=ImGui::GetWindowDrawList();
    const bool filled=primary || pressed;
    const float opacity=enabled?1.f:.42f;
    if(filled) draw->AddRectFilled(a,b,paper::Col(paper::kInk,opacity));
    else paper::Frame(draw,a,b,paper::Px(2),paper::kInk);
    if(hovered) draw->AddRectFilled(a,b,paper::Col(filled?paper::kPaper:paper::kInk,.12f));
    if(focused) drawPanelFocus(draw,a,b);
    const ImU32 foreground=filled?paper::kPaperTop:paper::kInk;
    {
        paper::Font font(paper::fBold,paper::kCaps);
        draw->AddText(ImVec2(a.x+padding,a.y+std::floor((height-labelSize.y)*.5f)),
                      paper::Col(foreground,opacity),label);
    }
    {
        paper::Font font(paper::fMono,paper::kSmall);
        draw->AddText(ImVec2(a.x+padding+labelSize.x+gap,a.y+std::floor((height-keySize.y)*.5f)),
                      paper::Col(foreground,opacity*.8f),key);
    }
    return clicked;
}

// Give the distances most useful for placing neighbouring sticks more room
// on the track, while keeping the full range available by mouse.
constexpr int trackMidRadius=500;
constexpr float trackMid=2.f/3.f;
float radiusToTrack(int cm){
    if(cm<=trackMidRadius) return trackMid*(cm-minRadius)/(trackMidRadius-minRadius);
    return trackMid+(1.f-trackMid)*(cm-trackMidRadius)/(maxRadius-trackMidRadius);
}

int trackToRadius(float position){
    const float t=std::clamp(position,0.f,1.f);
    const float cm=t<=trackMid
        ? minRadius+(trackMidRadius-minRadius)*t/trackMid
        : trackMidRadius+(maxRadius-trackMidRadius)*(t-trackMid)/(1.f-trackMid);
    return std::clamp(int(std::lround(cm/adjustment))*adjustment,minRadius,maxRadius);
}

bool radiusTrack(int& radius,ImU32 colour){
    const float scale=paper::S(), height=20*scale;
    const float width=ImGui::GetContentRegionAvail().x, inset=4*scale;
    const ImVec2 origin=ImGui::GetCursorScreenPos();
    const float left=origin.x+inset, right=origin.x+width-inset;
    if(right<=left) return false;
    ImGui::InvisibleButton("##radius track",ImVec2(width,height));
    const bool active=ImGui::IsItemActive();
    const int before=radius;
    if(active) radius=trackToRadius((ImGui::GetIO().MousePos.x-left)/(right-left));

    auto* draw=ImGui::GetWindowDrawList();
    const float y=origin.y+14*scale;
    const auto xAt=[&](int cm){return left+(right-left)*radiusToTrack(cm);};
    draw->AddLine(ImVec2(left,y),ImVec2(right,y),paper::kInk,paper::Px(1));
    for(int cm:{0,50,100,150,200,250,300,350,400,450,500,1500,3000,5000}){
        const float x=xAt(cm);
        const float length=(cm==minRadius || cm==trackMidRadius || cm==maxRadius)?7*scale:4*scale;
        draw->AddLine(ImVec2(x,y-length),ImVec2(x,y),paper::kInk,paper::Px(1));
    }
    const float knob=xAt(radius);
    const ImVec2 start(knob-1.6f*scale,y-11*scale), end(knob+1.6f*scale,y+3*scale);
    draw->AddLine(start,end,paper::kInk,paper::Px(4.5f));
    draw->AddLine(start,end,colour,paper::Px(active?3.5f:2.5f));
    return radius!=before;
}

struct RadiusPanel {
    Radii draft=defaultRadii;
    bool open=false, applyToGroup=false, controllerHints=false, typing=false, saveFailed=false;
    unsigned group=0, id=0;
    PanelItem focus=PanelItem::orange;
    DWORD padSlot=XUSER_MAX_COUNT;
    WORD previousButtons=0, repeatButton=0;
    ULONGLONG repeatAt=0;
    char fields[2][24]{};
    bool singlePending=false;
    ULONGLONG singleSaveAt=0;

    // A group edit is only a preview until the dialog closes. No other
    // stick's saved radii are touched while the group checkbox is toggled.
    bool saveRadii(StickRadii& radii,RadiiFile& file,const Survey& view,bool groupScope){
        if(group>=std::size(view.groups)) return false;
        const auto& sticks=view.groups[group];
        if(std::none_of(sticks.rows,sticks.rows+sticks.count,[&](const Row& row){return row.id==id;})) return false;
        auto updated=radii;
        if(groupScope) updated.setGroup(group,sticks,draft);
        else updated.set(group,id,draft);
        updated.lastApplied=draft;
        if(!file.save(updated,view)){
            if(!saveFailed) api->Log(mod,"Could not write the circle radii file for this save slot");
            saveFailed=true;
            singleSaveAt=GetTickCount64()+2000;
            return false;
        }
        radii=std::move(updated);
        singlePending=false;
        saveFailed=false;
        api->Log(mod,"Guide radii saved: group=%u id=%u scope=%s %d / %d cm",group,id,
                 groupScope?"group":"stick",draft[0],draft[1]);
        return true;
    }
    void saveSingleIfDue(ULONGLONG now,StickRadii& radii,RadiiFile& file,const Survey& view){
        if(singlePending && now>=singleSaveAt) saveRadii(radii,file,view,false);
    }
    bool finish(StickRadii& radii,RadiiFile& file,const Survey& view){
        if(!open) return true;
        if((applyToGroup || singlePending) && !saveRadii(radii,file,view,applyToGroup)) return false;
        close();
        return true;
    }
    void finishBeforeTransition(StickRadii& radii,RadiiFile& file,const Survey& view){
        if(!finish(radii,file,view)){
            api->Toast("Distance guides could not save before leaving the site");
            singlePending=false;
            close();
        }
    }
    bool settingsTab=false, settingsFailed=false, settingsPending=false;
    bool bindingsTab=false;
    int bindingsFocus=0, captureBinding=-1;
    std::string bindingsError;
    ULONGLONG settingsSaveAt=0;
    int settingsFocus=0;
    GuideSettings settingsDraft{};
    char defaultFields[2][24]{};

    void formatDefault(unsigned index){
        const int value=settingsDraft.defaults[index];
        std::snprintf(defaultFields[index],sizeof defaultFields[index],"%d.%02d",value/100,value%100);
    }
    void openSettings(){
        settingsTab=true;
        bindingsTab=false; captureBinding=-1;
        settingsDraft=guideSettings;
        settingsFocus=0;
        typing=false;
        formatDefault(0); formatDefault(1);
    }
    void saveSettingsIfDue(ULONGLONG now,bool force=false){
        if(!settingsPending || (!force && now<settingsSaveAt)) return;
        const auto encoded=encodeGuideSettings(guideSettings);
        if(api->SetSetting(mod,"guide preferences",encoded.c_str())){
            settingsPending=false;
            settingsFailed=false;
        } else {
            if(!settingsFailed) api->Log(mod,"Could not save guide preferences");
            settingsFailed=true;
            settingsSaveAt=now+2000;
        }
    }
    void closeSettings(){
        saveSettingsIfDue(GetTickCount64(),true);
        settingsTab=false;
        bindingsTab=false; captureBinding=-1;
        focus=PanelItem::tabs;
        typing=false;
        if(ImGui::GetActiveID()) ImGui::ClearActiveID();
    }
    void openBindings(){
        bindingsTab=true; bindingsFocus=0; captureBinding=-1; bindingsError.clear();
    }
    void closeBindings(){
        bindingsTab=false; captureBinding=-1; bindingsError.clear();
    }
    bool drawBindings(WORD pressed,int vertical,bool activate,bool escape){
        const bool wasCapturing=captureBinding>=0;
        const bool back=(pressed&XINPUT_GAMEPAD_B)!=0 || escape;
        if(wasCapturing){
            if(back) captureBinding=-1;
            else {
                const auto key=readBindingPress();
                if(!key.value.empty()){
                    if(bindingConflict(unsigned(captureBinding),key.chip))
                        bindingsError="Already used by another distance guide action.";
                    else if(api->SetSetting(mod,guideBindings[captureBinding].setting,key.value.c_str())){
                        captureBinding=-1; bindingsError.clear();
                    } else bindingsError="Could not save this key.";
                }
            }
        } else if(back){closeBindings(); return false;}
        else bindingsFocus=(bindingsFocus+vertical+5)%5;
        ImGui::SetNextWindowPos(ImVec2(24*paper::S(),88*paper::S()),ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(360*paper::S(),0));
        ImGui::SetNextWindowFocus();
        if(ImGui::Begin("Distance guides",nullptr,ImGuiWindowFlags_AlwaysAutoResize |
                         ImGuiWindowFlags_NoNavInputs | ImGuiWindowFlags_NoSavedSettings |
                         ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove)){
            paper::Sheet();
            if(paper::Title("KEY BINDINGS","Back")) closeBindings();
            for(unsigned i=0;i<guideBindings.size();++i){
                ImGui::PushID(int(i));
                ImGui::TextUnformatted(guideBindings[i].label);
                const auto chip=bindingChip(i);
                const char* label=captureBinding==int(i)?"PRESS A KEY":chip.empty()?"NOT BOUND":chip.c_str();
                const bool clicked=dialogButton(label,"",false,bindingsFocus==int(i));
                if(!wasCapturing && (clicked || (activate && bindingsFocus==int(i)))){
                    bindingsFocus=int(i); captureBinding=int(i); bindingsError.clear();
                }
                ImGui::PopID();
            }
            ImGui::TextUnformatted("Controller edit button (tap / hold)");
            const WORD pad=editPadBinding.load();
            if(!wasCapturing && (dialogButton(editPadName(pad),"",false,bindingsFocus==3) ||
                                (activate && bindingsFocus==3))){
                bindingsFocus=3; bindingsError.clear();
                if(!saveEditPad(pad==XINPUT_GAMEPAD_A?XINPUT_GAMEPAD_BACK:XINPUT_GAMEPAD_A))
                    bindingsError="Could not save controller button.";
            }
            const bool reset=dialogButton("RESET KEYS","",false,bindingsFocus==4);
            if(!wasCapturing && (reset || (activate && bindingsFocus==4))){
                bindingsError.clear();
                for(const auto& item:guideBindings)
                    if(!api->SetSetting(mod,item.setting,item.initial)) bindingsError="Could not reset every key.";
                if(!saveEditPad(defaultEditPad)) bindingsError="Could not reset controller button.";
            }
            if(captureBinding>=0) ImGui::TextUnformatted("Press a key or Esc to cancel.");
            else ImGui::TextUnformatted("Select a key to change it.");
            if(!bindingsError.empty()) ImGui::TextWrapped("%s",bindingsError.c_str());
            ImGui::TextWrapped("Gamepad placement preview: hold Back. Interact follows the game's binding.");
            ImGui::TextUnformatted("Saved automatically");
        }
        ImGui::End();
        ImGui::SetNextFrameWantCaptureKeyboard(true);
        ImGui::SetNextFrameWantCaptureMouse(true);
        return false;
    }
    bool drawSettings(PadInput pad,WORD pressed,int vertical,int horizontal,bool activate,bool escape,
                      bool wasTyping,StickRadii& radii){
        if(bindingsTab) return drawBindings(pressed,vertical,activate,escape);
        constexpr int last=13;
        settingsFocus=(settingsFocus+vertical+last+1)%(last+1);
        if(escape || (pressed&XINPUT_GAMEPAD_B)){closeSettings(); return false;}
        if(settingsFocus==0 && horizontal<0){closeSettings(); return false;}
        ImGui::SetNextWindowPos(ImVec2(24*paper::S(),88*paper::S()),ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(360*paper::S(),0));
        ImGui::SetNextWindowFocus();
        bool changed=false;
        if(ImGui::Begin("Distance guides",nullptr,ImGuiWindowFlags_AlwaysAutoResize |
                         ImGuiWindowFlags_NoNavInputs | ImGuiWindowFlags_NoSavedSettings |
                         ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove)){
            paper::Sheet();
            bool back=paper::Title("DISTANCE GUIDES","Back");
            back|=dialogButton("RADII","",false,false);
            ImGui::SameLine();
            dialogButton("SETTINGS","",true,settingsFocus==0);
            auto toggle=[&](int row,const char* label,bool& value){
                if(activate && settingsFocus==row) value=!value;
                if(ImGui::Checkbox(label,&value)) settingsFocus=row;
                if(settingsFocus==row)
                    drawPanelFocus(ImGui::GetWindowDrawList(),ImGui::GetItemRectMin(),ImGui::GetItemRectMax());
            };
            toggle(1,"Placement preview rings",settingsDraft.previewRings);
            toggle(2,"Ruler and crosshair",settingsDraft.ruler);
            toggle(3,"Allow hiding grade sticks",settingsDraft.hiding);
            for(unsigned i=0;i<2;++i){
                const int row=4+int(i);
                ImGui::PushID(int(i));
                ImGui::TextUnformatted(i==0?"Default ring 1 radius (m)":"Default ring 2 radius (m)");
                ImGui::SameLine();
                ImGui::SetNextItemWidth(80*paper::S());
                if(settingsFocus==row && horizontal && !wasTyping){
                    settingsDraft.defaults[i]=stepRadius(settingsDraft.defaults[i],horizontal);
                    formatDefault(i);
                }
                if(settingsFocus==row && activate && pad.slot==XUSER_MAX_COUNT) ImGui::SetKeyboardFocusHere();
                if(ImGui::InputText("##default radius",defaultFields[i],sizeof defaultFields[i],ImGuiInputTextFlags_CharsDecimal))
                    parseRadius(defaultFields[i],settingsDraft.defaults[i]);
                if(ImGui::IsItemActive()){typing=true; settingsFocus=row;}
                if(settingsFocus==row)
                    drawPanelFocus(ImGui::GetWindowDrawList(),ImGui::GetItemRectMin(),ImGui::GetItemRectMax());
                ImGui::PopID();
            }
            constexpr const char* labels[]{"Ring 1 colour","Ring 2 colour","Ruler colour"};
            for(unsigned i=0;i<3;++i){
                const int row=6+int(i);
                ImGui::PushID(10+int(i));
                ImGui::TextUnformatted(labels[i]);
                if(settingsFocus==row && (horizontal || activate)){
                    const int count=int(guidePalette.size());
                    settingsDraft.colours[i]=unsigned((int(settingsDraft.colours[i])+(horizontal?horizontal:1)+count)%count);
                }
                for(unsigned j=0;j<guidePalette.size();++j){
                    if(j) ImGui::SameLine();
                    ImGui::PushID(int(j));
                    const auto c=guidePalette[j];
                    if(ImGui::ColorButton("##swatch",ImVec4(c.r,c.g,c.b,1.f),
                                          ImGuiColorEditFlags_NoTooltip,ImVec2(23*paper::S(),23*paper::S()))){
                        settingsDraft.colours[i]=j; settingsFocus=row;
                    }
                    if(settingsDraft.colours[i]==j)
                        drawPanelFocus(ImGui::GetWindowDrawList(),ImGui::GetItemRectMin(),ImGui::GetItemRectMax());
                    ImGui::PopID();
                }
                if(settingsFocus==row) ImGui::TextUnformatted("Left / right to choose");
                ImGui::PopID();
            }
            if(settingsFocus==9 && (horizontal || activate)){
                settingsDraft.opacity=stepOpacity(settingsDraft.opacity,horizontal?horizontal:1);
            }
            int opacity=int(settingsDraft.opacity);
            ImGui::TextUnformatted("Opacity");
            ImGui::SetNextItemWidth(-FLT_MIN);
            if(ImGui::SliderInt("##opacity",&opacity,10,100,"%d%%")){
                settingsDraft.opacity=unsigned(std::clamp((opacity+5)/10*10,10,100)); settingsFocus=9;
            }
            if(settingsFocus==9)
                drawPanelFocus(ImGui::GetWindowDrawList(),ImGui::GetItemRectMin(),ImGui::GetItemRectMax());
            toggle(10,"Dark ruler outline",settingsDraft.outline);
            if(editToggleReady) toggle(11,"Interact toggles stick editing",settingsDraft.editToggle);
            else ImGui::TextDisabled("Interact toggle unavailable");
            if(dialogButton("KEY BINDINGS","",false,settingsFocus==12) || (activate && settingsFocus==12))
                openBindings();
            bool reset=dialogButton("RESET DEFAULTS","",false,settingsFocus==13);
            reset|=activate && settingsFocus==13;
            if(reset){
                settingsDraft=GuideSettings{};
                formatDefault(0); formatDefault(1);
            }
            int value=0;
            const bool firstValid=parseRadius(defaultFields[0],value);
            const bool secondValid=parseRadius(defaultFields[1],value);
            if(!firstValid || !secondValid) ImGui::TextUnformatted("Enter 0 (off) or 0.05 to 50.00 m.");
            if(activateGuideSettings(settingsDraft,radii)){
                // Live rendering, with a quiet period before writing the INI.
                settingsPending=true;
                settingsSaveAt=GetTickCount64()+250;
                changed=true;
            }
            if(settingsFailed) paper::Note("Could not save settings. Check the mod log.");
            else ImGui::TextUnformatted(settingsPending?"Saving automatically...":"Saved automatically");
            if(back) closeSettings();
        }
        ImGui::End();
        ImGui::SetNextFrameWantCaptureKeyboard(true);
        ImGui::SetNextFrameWantCaptureMouse(true);
        return changed;
    }

    void format(unsigned i){
        std::snprintf(fields[i],sizeof fields[i],"%d.%02d",draft[i]/100,draft[i]%100);
    }
    void begin(uintptr_t site,PadInput pad,unsigned editedGroup,unsigned editedId,Radii initial,
               bool openedWithController){
        group=editedGroup;
        id=editedId;
        draft=initial;
        format(0);
        format(1);
        focus=PanelItem::orange;
        typing=false;
        saveFailed=false;
        padSlot=pad.slot;
        previousButtons=pad.buttons;
        repeatButton=0;
        applyToGroup=false;
        singlePending=false;
        settingsTab=false;
        bindingsTab=false; captureBinding=-1;
        controllerHints=openedWithController;
        open=true;
        panelSite=site;
        api->FreeMouse(mod,1);
        api->Log(mod,"Radius panel opened for group=%u id=%u",group,id);
    }
    void close(){
        if(!open) return;
        saveSettingsIfDue(GetTickCount64(),true);
        open=false;
        api->FreeMouse(mod,0);
        // The next frame drops the input guard after the panel buttons are up.
    }
    void updateGuard(uintptr_t site,PadInput pad){
        constexpr WORD panelButtons=XINPUT_GAMEPAD_A|XINPUT_GAMEPAD_B|XINPUT_GAMEPAD_BACK|
            XINPUT_GAMEPAD_DPAD_UP|XINPUT_GAMEPAD_DPAD_DOWN|
            XINPUT_GAMEPAD_DPAD_LEFT|XINPUT_GAMEPAD_DPAD_RIGHT;
        if(!open && (panelSite!=site || !(pad.buttons&panelButtons))) panelSite=0;
    }
    bool draw(PadInput pad,ULONGLONG now,StickRadii& radii,RadiiFile& file,const Survey& view){
        const auto before=draft;
        const bool previousScope=applyToGroup;
        const WORD pressed=pad.buttons&~previousButtons;
        previousButtons=pad.buttons;
        const bool keyboardUp=ImGui::IsKeyPressed(ImGuiKey_UpArrow,true);
        const bool keyboardDown=ImGui::IsKeyPressed(ImGuiKey_DownArrow,true);
        const bool keyboardLeft=ImGui::IsKeyPressed(ImGuiKey_LeftArrow,true);
        const bool keyboardRight=ImGui::IsKeyPressed(ImGuiKey_RightArrow,true);
        const bool tab=ImGui::IsKeyPressed(ImGuiKey_Tab,true);
        const bool keyboardActivate=ImGui::IsKeyPressed(ImGuiKey_Enter,false) ||
            ImGui::IsKeyPressed(ImGuiKey_KeypadEnter,false) || ImGui::IsKeyPressed(ImGuiKey_Space,false);
        const bool escape=ImGui::IsKeyPressed(ImGuiKey_Escape,false);
        if(pressed) controllerHints=true;
        if(pad.slot==XUSER_MAX_COUNT || ImGui::IsMouseClicked(ImGuiMouseButton_Left) ||
           keyboardUp || keyboardDown || keyboardLeft || keyboardRight || tab || keyboardActivate || escape)
            controllerHints=false;

        const bool wasTyping=typing;
        typing=false;
        if(wasTyping && (tab || pressed)) ImGui::ClearActiveID();
        int vertical=int((pressed&XINPUT_GAMEPAD_DPAD_DOWN)!=0)-int((pressed&XINPUT_GAMEPAD_DPAD_UP)!=0);
        if(tab) vertical=ImGui::GetIO().KeyShift?-1:1;
        else if(!wasTyping && !vertical) vertical=int(keyboardDown)-int(keyboardUp);
        constexpr WORD horizontalButtons=XINPUT_GAMEPAD_DPAD_LEFT|XINPUT_GAMEPAD_DPAD_RIGHT;
        const WORD direction=pad.buttons&horizontalButtons;
        const int padStep=int(direction==XINPUT_GAMEPAD_DPAD_RIGHT)-int(direction==XINPUT_GAMEPAD_DPAD_LEFT);
        const int repeated=padHorizontalStep(direction,padStep,now,repeatButton,repeatAt,settingsTab);
        const int horizontal=padStep?repeated:(wasTyping?0:int(keyboardRight)-int(keyboardLeft));
        const bool activated=(pressed&XINPUT_GAMEPAD_A)!=0 || (!wasTyping && keyboardActivate);
        if(settingsTab){
            saveSingleIfDue(now,radii,file,view);
            return drawSettings(pad,pressed,vertical,horizontal,activated,escape,wasTyping,radii);
        }
        focus=movePanelFocus(focus,vertical,horizontal,tab);
        if(horizontal>0 && focus==PanelItem::tabs){
            openSettings();
            return false;
        }
        const auto selected=static_cast<unsigned>(focus);
        if(selected<draft.size() && horizontal && (!wasTyping || padStep)){
            draft[selected]=stepRadius(draft[selected],horizontal);
            format(selected);
        }
        const bool activate=(pressed&XINPUT_GAMEPAD_A)!=0 || (!wasTyping && keyboardActivate);
        if(activate && focus==PanelItem::group) applyToGroup=!applyToGroup;
        bool closing=(pressed&XINPUT_GAMEPAD_B)!=0 || escape;
        ImGui::SetNextWindowPos(ImVec2(24*paper::S(),88*paper::S()),ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(360*paper::S(),0));
        ImGui::SetNextWindowFocus();
        if(ImGui::Begin("Distance guides",nullptr,ImGuiWindowFlags_AlwaysAutoResize |
                        ImGuiWindowFlags_NoNavInputs | ImGuiWindowFlags_NoSavedSettings |
                        ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove)){
            paper::Sheet();
            closing|=paper::Title("DISTANCE GUIDES","Close");
            dialogButton("RADII","",true,focus==PanelItem::tabs);
            ImGui::SameLine();
            if(dialogButton("SETTINGS","",false,false)){
                openSettings();
            }
            ImGui::Text("Stick %u",id);
            for(unsigned i=0;i<draft.size();++i){
                ImGui::PushID(int(i));
                ImGui::BeginGroup();
                const float scale=paper::S(), inputWidth=77*scale;
                const float fieldX=ImGui::GetCursorPosX()+ImGui::GetContentRegionAvail().x-inputWidth;
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(i==0?"Ring 1 radius (m)":"Ring 2 radius (m)");
                ImGui::SameLine(fieldX);
                ImGui::SetNextItemWidth(inputWidth);
                if(i==selected && !wasTyping && keyboardActivate) ImGui::SetKeyboardFocusHere();
                if(ImGui::InputText("##metres",fields[i],sizeof fields[i],ImGuiInputTextFlags_CharsDecimal)){
                    parseRadius(fields[i],draft[i]);
                    controllerHints=false;
                }
                if(ImGui::IsItemActive()){
                    typing=true;
                    focus=static_cast<PanelItem>(i);
                }
                if(radiusTrack(draft[i],uiGuideColour(guideSettings.colours[i])))
                    format(i);
                if(ImGui::IsItemActive()) focus=static_cast<PanelItem>(i);
                ImGui::EndGroup();
                if(focus==static_cast<PanelItem>(i))
                    drawPanelFocus(ImGui::GetWindowDrawList(),ImGui::GetItemRectMin(),ImGui::GetItemRectMax());
                ImGui::Dummy(ImVec2(0,4*scale));
                ImGui::PopID();
            }
            char scopeLabel[80]{};
            const char* colour=groupStickColour(panelSite.load(),group);
            if(colour) std::snprintf(scopeLabel,sizeof scopeLabel,"Apply to all %s sticks###apply_to_group",colour);
            else std::snprintf(scopeLabel,sizeof scopeLabel,"Apply to all sticks of this colour###apply_to_group");
            if(ImGui::Checkbox(scopeLabel,&applyToGroup))
                focus=PanelItem::group;
            if(focus==PanelItem::group)
                drawPanelFocus(ImGui::GetWindowDrawList(),ImGui::GetItemRectMin(),ImGui::GetItemRectMax());
            Radii values{};
            const bool valid=parseRadius(fields[0],values[0]) && parseRadius(fields[1],values[1]);
            if(!valid) ImGui::TextUnformatted("Enter 0 (off) or 0.05 to 50.00 m.");
            if(before!=draft){
                singlePending=true;
                singleSaveAt=now+250;
            }
            if(closing) finish(radii,file,view);
            else saveSingleIfDue(now,radii,file,view);
            if(saveFailed) paper::Note("Could not save the radii. Check the mod log.");
            else if(applyToGroup) ImGui::TextUnformatted("Preview - all sticks saved when closed");
            else ImGui::TextUnformatted(singlePending?"Saving automatically...":"Saved automatically");
            if(controllerHints) ImGui::TextUnformatted("D-pad to move   A to select   B to close");
            else ImGui::TextUnformatted("Tab or arrows to move   Esc to close");
        }
        ImGui::End();
        ImGui::SetNextFrameWantCaptureKeyboard(true);
        ImGui::SetNextFrameWantCaptureMouse(true);
        return before!=draft || previousScope!=applyToGroup || !open;
    }
};
