#pragma once

// Included inside survey.cpp's private namespace.
constexpr int adjustment=10;
constexpr ULONGLONG holdTime=500;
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
    result=int(std::lround(100.0*metres));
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

enum class PanelItem { orange, yellow, group, cancel, apply };

PanelItem movePanelFocus(PanelItem item,int vertical,int horizontal,bool wrap){
    constexpr int first=int(PanelItem::orange), last=int(PanelItem::apply);
    int index=int(item);
    if(vertical){
        index+=vertical;
        if(wrap && index<first) return PanelItem::apply;
        if(wrap && index>last) return PanelItem::orange;
        return static_cast<PanelItem>(std::clamp(index,first,last));
    }
    if(horizontal && index>=int(PanelItem::cancel))
        return horizontal<0?PanelItem::cancel:PanelItem::apply;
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
    for(int cm:{10,50,100,150,200,250,300,350,400,450,500,1500,3000,5000}){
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
        controllerHints=openedWithController;
        open=true;
        panelSite=site;
        api->FreeMouse(mod,1);
        api->Log(mod,"Radius panel opened for group=%u id=%u",group,id);
    }
    void close(){
        if(!open) return;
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
        const int horizontal=padStep?padStep:(wasTyping?0:int(keyboardRight)-int(keyboardLeft));
        focus=movePanelFocus(focus,vertical,horizontal,tab);
        const auto selected=static_cast<unsigned>(focus);
        if(selected<draft.size() && horizontal && (!wasTyping || padStep)){
            if(!padStep || repeatButton!=direction || now>=repeatAt){
                draft[selected]=std::clamp(draft[selected]+horizontal*adjustment,minRadius,maxRadius);
                format(selected);
                repeatAt=now+(repeatButton==direction?90:350);
            }
        }
        repeatButton=direction;
        const bool activate=(pressed&XINPUT_GAMEPAD_A)!=0 || (!wasTyping && keyboardActivate);
        if(activate && focus==PanelItem::group) applyToGroup=!applyToGroup;
        bool confirm=activate && focus==PanelItem::apply;
        bool cancel=(pressed&XINPUT_GAMEPAD_B)!=0 || escape || (activate && focus==PanelItem::cancel);
        ImGui::SetNextWindowPos(ImVec2(24*paper::S(),88*paper::S()),ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(360*paper::S(),0));
        ImGui::SetNextWindowFocus();
        if(ImGui::Begin("Distance guides",nullptr,ImGuiWindowFlags_AlwaysAutoResize |
                        ImGuiWindowFlags_NoNavInputs | ImGuiWindowFlags_NoSavedSettings |
                        ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove)){
            paper::Sheet();
            cancel|=paper::Title("DISTANCE GUIDES","Cancel");
            ImGui::Text("Stick %u",id);
            for(unsigned i=0;i<draft.size();++i){
                ImGui::PushID(int(i));
                ImGui::BeginGroup();
                const float scale=paper::S(), inputWidth=77*scale;
                const float fieldX=ImGui::GetCursorPosX()+ImGui::GetContentRegionAvail().x-inputWidth;
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(i==0?"Orange radius (m)":"Yellow radius (m)");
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
                if(radiusTrack(draft[i],i==0?IM_COL32(255,131,46,255):IM_COL32(255,212,46,255)))
                    format(i);
                if(ImGui::IsItemActive()) focus=static_cast<PanelItem>(i);
                ImGui::EndGroup();
                if(focus==static_cast<PanelItem>(i))
                    drawPanelFocus(ImGui::GetWindowDrawList(),ImGui::GetItemRectMin(),ImGui::GetItemRectMax());
                ImGui::Dummy(ImVec2(0,4*scale));
                ImGui::PopID();
            }
            if(ImGui::Checkbox("Apply to group",&applyToGroup))
                focus=PanelItem::group;
            if(focus==PanelItem::group)
                drawPanelFocus(ImGui::GetWindowDrawList(),ImGui::GetItemRectMin(),ImGui::GetItemRectMax());
            Radii values{};
            const bool valid=parseRadius(fields[0],values[0]) && parseRadius(fields[1],values[1]);
            if(!valid) ImGui::TextUnformatted("Enter a radius from 0.10 to 50.00 m.");
            if(saveFailed) paper::Note("Could not save the radii. Check the mod log.");
            if(controllerHints) ImGui::TextUnformatted("D-pad to move   A to select   B to cancel");
            else ImGui::TextUnformatted("Tab or arrows to move   Esc to cancel");
            cancel|=dialogButton("CANCEL",focus==PanelItem::cancel?(controllerHints?"A":"Enter"):"",
                                 false,focus==PanelItem::cancel);
            ImGui::SameLine();
            confirm|=dialogButton("APPLY",focus==PanelItem::apply?(controllerHints?"A":"Enter"):"",
                                  true,focus==PanelItem::apply,valid);
            if(cancel) close();
            else if(confirm && valid){
                auto updated=radii;
                if(applyToGroup) updated.setGroup(group,view.groups[group],values);
                else updated.set(group,id,values);
                updated.lastApplied=values;
                if(file.save(updated,view)){
                    radii=std::move(updated);
                    api->Log(mod,"Guide radii %s: group=%u id=%u scope=%s %d / %d cm",
                             file.path.empty()?"applied for this session":"saved",
                             group,id,applyToGroup?"group":"stick",values[0],values[1]);
                    close();
                } else {
                    if(!saveFailed) api->Log(mod,"Could not write the circle radii file for this save slot");
                    saveFailed=true;
                }
            }
        }
        ImGui::End();
        ImGui::SetNextFrameWantCaptureKeyboard(true);
        ImGui::SetNextFrameWantCaptureMouse(true);
        return before!=draft || previousScope!=applyToGroup || !open;
    }
};
