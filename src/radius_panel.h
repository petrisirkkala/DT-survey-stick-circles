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

// Match the game's Controls sheet: paper-coloured square, ink outline,
// and a red X when enabled. The existing navigation remains unchanged.
bool guideCheckbox(const char* label,bool* value){
    const float k=paper::S(), side=20*k, gap=9*k;
    const char* end=ImGui::FindRenderedTextEnd(label);
    const auto text=ImGui::CalcTextSize(label,end);
    const float h=std::max(side,text.y);
    const auto pos=ImGui::GetCursorScreenPos();
    const bool clicked=ImGui::InvisibleButton(label,ImVec2(side+gap+text.x,h));
    if(clicked) *value=!*value;
    const ImVec2 a(pos.x,pos.y+(h-side)*.5f), b(a.x+side,a.y+side);
    auto* dl=ImGui::GetWindowDrawList();
    paper::Frame(dl,a,b,paper::Px(1.7f),paper::kInk);
    if(*value){
        const float in=5*k;
        dl->AddLine(ImVec2(a.x+in,a.y+in),ImVec2(b.x-in,b.y-in),paper::kRed,paper::Px(2.6f));
        dl->AddLine(ImVec2(b.x-in-2*k,a.y+in+2*k),ImVec2(a.x+in,b.y-in),paper::kRed,paper::Px(2.6f));
    }
    dl->AddText(ImVec2(a.x+side+gap,pos.y+(h-text.y)*.5f),paper::kInk,label,end);
    return clicked;
}
// The game's text scaling is independent of the loader's paper scale.
float guideRadiusFieldWidth(){
    const auto& style=ImGui::GetStyle();
    return std::max(80*paper::S(),ImGui::CalcTextSize("50.00").x+2*style.FramePadding.x+4*paper::S());
}
float guidePanelWidth(bool settings){
    const auto& style=ImGui::GetStyle();
    const float k=paper::S();
    const char* radius=settings?"Default ring 2 radius (m)":"Ring 2 radius (m)";
    const char* check=settings?"Interact toggles stick editing":"Apply to all sticks of this colour";
    const float row=ImGui::CalcTextSize(radius).x+style.ItemSpacing.x+guideRadiusFieldWidth();
    const float checkbox=29*k+ImGui::CalcTextSize(check).x;
    const float desired=std::max(360*k,std::max(row,checkbox)+2*style.WindowPadding.x+8*k);
    return std::min(desired,std::max(1.0f,ImGui::GetIO().DisplaySize.x-48*k));
}
void drawPanelFocus(ImDrawList* draw,ImVec2 a,ImVec2 b){
    const float margin=3*paper::S();
    const auto pos=ImGui::GetWindowPos(), size=ImGui::GetWindowSize();
    const float padding=ImGui::GetStyle().WindowPadding.x;
    paper::Frame(draw,ImVec2(std::max(a.x-margin,pos.x+padding),a.y-margin),
                 ImVec2(std::min(b.x+margin,pos.x+size.x-padding),b.y+margin),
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
    std::array<std::string,3> bindingChips{};
    std::array<bool,3> keyboardDefaults{};
    ULONGLONG bindingsReadAt=0;
    void refreshBindings(){
        for(unsigned i=0;i<3;++i){
            bindingChips[i]=bindingChip(i); char current[128]{};
            keyboardDefaults[i]=!api->Setting(mod,guideBindings[i].setting,current,sizeof current) || !_stricmp(current,guideBindings[i].initial);
        }
        bindingsReadAt=GetTickCount64();
    }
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
        bindingsTab=true; bindingsFocus=0; captureBinding=-1; bindingsError.clear(); refreshBindings();
    }
    void closeBindings(){
        bindingsTab=false; captureBinding=-1; bindingsError.clear();
    }
    bool bindingAtDefault(unsigned row,int device) const {
        if(device==2) return joyBinding[row].empty();
        if(device==1) return padSetting(row)==padDefaults[row];
        return keyboardDefaults[row];
    }
    bool hiddenBindingFocus(int index) const {
        return index%3==2 && bindingAtDefault(unsigned(index/9),(index%9)/3);
    }
    static constexpr int moveBindingFocus(int focus,int vertical,int horizontal,bool tab){
        if(tab) return (focus+horizontal+27)%27;
        const int row=(focus/9+vertical+3)%3;
        const int col=(focus%9+horizontal+9)%9;
        return row*9+col;
    }
    bool bindingResetButton(float side){
        const bool clicked=ImGui::Button("##reset",ImVec2(side,side));
        auto a=ImGui::GetItemRectMin(), b=ImGui::GetItemRectMax();
        const ImVec2 c((a.x+b.x)*.5f,(a.y+b.y)*.5f);
        const float r=side*.25f;
        auto* dl=ImGui::GetWindowDrawList();
        const ImU32 ink=ImGui::GetColorU32(ImGuiCol_Text);
        dl->PathArcTo(c,r,-2.8f,2.4f,14); dl->PathStroke(ink,0,paper::Px(1.7f));
        const ImVec2 tip(c.x+r*std::cos(-2.8f),c.y+r*std::sin(-2.8f));
        dl->AddTriangleFilled(tip,ImVec2(tip.x+r*.15f,tip.y-r*.85f),ImVec2(tip.x+r*.80f,tip.y+r*.32f),ink);
        return clicked;
    }
    bool drawBindings(WORD pressed,int vertical,int horizontal,bool activate,bool escape){
        if(GetTickCount64()-bindingsReadAt>=1000) refreshBindings();
        const bool wasCapturing=captureBinding>=0;
        const bool back=(pressed&XINPUT_GAMEPAD_B)!=0 || escape;
        auto saveKey=[&](unsigned i,const char* value){
            if(!api->SetSetting(mod,guideBindings[i].setting,value)) bindingsError="Could not save this key.";
            else {bindingsError.clear(); refreshBindings();}
        };
        auto saveButton=[&](unsigned i,WORD value){
            if(!savePad(i,value)) bindingsError="Could not save this button.";
            else bindingsError.clear();
        };
        if(wasCapturing){
            if(escape) captureBinding=-1;
            else{
                unsigned row=unsigned(captureBinding/3);
                int device=captureBinding%3;
                if(device==2){
                    auto binding=readJoyPress();
                    if(!binding.empty()){if(saveJoy(row,binding)) captureBinding=-1;else bindingsError="Could not save joystick button.";}
                } else if(device==1){
                    for(const auto& choice:padButtons) if(pressed&choice.bit){
                        saveButton(row,choice.bit); captureBinding=-1; break;
                    }
                } else if(back) captureBinding=-1;
                else {
                    const auto key=readBindingPress();
                    if(!key.value.empty()){saveKey(row,key.value.c_str()); captureBinding=-1;}
                }
            }
        } else if(back){closeBindings(); return false;}
        else {
            const bool tab=ImGui::IsKeyPressed(ImGuiKey_Tab,true);
            bindingsFocus=moveBindingFocus(bindingsFocus,vertical,horizontal,tab);
            if(horizontal){
                for(int n=0;n<27 && hiddenBindingFocus(bindingsFocus);++n)
                    bindingsFocus=moveBindingFocus(bindingsFocus,0,horizontal>0?1:-1,tab);
            } else if(hiddenBindingFocus(bindingsFocus)) bindingsFocus-=2;
        }
        const float width=std::min(1120*paper::S(),ImGui::GetIO().DisplaySize.x-48*paper::S());
        ImGui::SetNextWindowPos(ImVec2(24*paper::S(),88*paper::S()),ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(width,0));
        ImGui::SetNextWindowFocus();
        if(ImGui::Begin("Distance guide controls",nullptr,ImGuiWindowFlags_AlwaysAutoResize |
                         ImGuiWindowFlags_NoNavInputs | ImGuiWindowFlags_NoSavedSettings |
                         ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove)){
            paper::Sheet();
            if(paper::Title("KEY BINDINGS","Back")) closeBindings();
            ImGui::PushStyleColor(ImGuiCol_TableHeaderBg,ImGui::ColorConvertU32ToFloat4(paper::kPaperBot));
            ImGui::PushStyleColor(ImGuiCol_TableBorderLight,ImGui::ColorConvertU32ToFloat4(paper::kRule));
            if(ImGui::BeginTable("bindings",4,ImGuiTableFlags_BordersInnerH|ImGuiTableFlags_BordersInnerV|ImGuiTableFlags_SizingStretchProp)){
                ImGui::TableSetupColumn("Action",ImGuiTableColumnFlags_WidthStretch,1.45f);
                ImGui::TableSetupColumn("Keyboard",ImGuiTableColumnFlags_WidthStretch,1);
                ImGui::TableSetupColumn("Gamepad",ImGuiTableColumnFlags_WidthStretch,1);
                ImGui::TableSetupColumn("Joystick",ImGuiTableColumnFlags_WidthStretch,1.15f);
                { paper::Font font(paper::fBold,17.5f); ImGui::TableHeadersRow(); }
                for(unsigned i=0;i<guideBindings.size();++i){
                    ImGui::PushID(int(i)); ImGui::TableNextRow(); ImGui::TableSetColumnIndex(0);
                    { paper::Font font(paper::fLabel,15.5f); ImGui::TextWrapped("%s",guideBindings[i].label); }
                    for(int col=0;col<3;++col){
                        ImGui::PushID(col); ImGui::TableSetColumnIndex(col+1);
                        const auto& key=bindingChips[i]; const WORD pad=padSetting(i);
                        const bool assigned=col==2?!joyBinding[i].empty():col==1?pad!=0:!key.empty();
                        const auto chip=col==2?joyChip(i):col==1?std::string(editPadName(pad)):key;
                        const int cell=int(i)*3+col;
                        const int keyFocus=cell*3;
                        std::string label=captureBinding==cell?"PRESS INPUT":assigned?chip:"NOT BOUND";

                        if(i==2 && col!=2 && assigned && captureBinding!=cell) label=chip+" / "+chip+" (hold)";
                        if(col==2 && assigned && captureBinding!=cell){
                            const auto split=chip.rfind(" #");
                            if(split!=std::string::npos)
                                label="Button "+chip.substr(split+2)+"\n"+chip.substr(0,split);
                            if(i==2) label+="\n(tap / hold)";
                        }
                        if(i==1 && assigned && captureBinding!=cell) label+=" (hold)";
                        if(bindingsFocus==keyFocus) ImGui::PushStyleColor(ImGuiCol_Button,ImVec4(.85f,.72f,.42f,1));
                        // Reserve space for two square icons. Size the value font
                        // independently of the game's global UI font scale.
                        const float side=std::max(28*paper::S(),ImGui::GetStyle().FramePadding.y*2+15*paper::S());
                        const float bindingWidth=std::max(1.0f,ImGui::GetContentRegionAvail().x-2*(side+ImGui::GetStyle().ItemSpacing.x));
                        float fontSize=15.5f;
                        {
                            paper::Font font(paper::fBold,fontSize);
                            const float usable=std::max(1.0f,bindingWidth-2*ImGui::GetStyle().FramePadding.x);
                            const float measured=ImGui::CalcTextSize(label.c_str()).x;
                            if(measured>usable) fontSize=std::max(10.5f,fontSize*usable/measured);
                        }
                        bool clicked=false;
                        {
                            paper::Font font(paper::fBold,fontSize);
                            const float height=std::max(side,ImGui::CalcTextSize(label.c_str()).y+2*ImGui::GetStyle().FramePadding.y);
                            clicked=ImGui::Button(label.c_str(),ImVec2(bindingWidth,height));
                        }
                        if(bindingsFocus==keyFocus) ImGui::PopStyleColor();
                        if(assigned && ImGui::IsItemHovered()) ImGui::SetTooltip("%s",col==2?joyChip(i,true).c_str():chip.c_str());
                        if(!wasCapturing && (clicked || (activate && bindingsFocus==keyFocus))){
                            bindingsFocus=keyFocus; captureBinding=cell; bindingsError.clear();
                        }
                        const bool otherRoute=(col!=0 && !key.empty()) || (col!=1 && pad!=0) || (col!=2 && !joyBinding[i].empty());
                        const bool canRemove=assigned && canRemoveBinding(i,otherRoute);
                        ImGui::SameLine();
                        ImGui::BeginDisabled(wasCapturing || !canRemove);
                        const bool clearFocus=bindingsFocus==keyFocus+1;
                        if(clearFocus) ImGui::PushStyleColor(ImGuiCol_Button,ImVec4(.85f,.72f,.42f,1));
                        bool clearClicked=false;
                        { paper::Font font(paper::fBold,15.5f); clearClicked=ImGui::Button("X",ImVec2(side,side)); }
                        if(clearFocus) ImGui::PopStyleColor();
                        if(!wasCapturing && canRemove && (clearClicked || (activate && clearFocus))){
                            bindingsFocus=keyFocus+1;
                            if(col==2) saveJoy(i,"");else if(col==1) saveButton(i,0);else saveKey(i,"none");
                        }
                        ImGui::EndDisabled();
                        if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                            ImGui::SetTooltip("%s",!assigned?"No binding":canRemove?"Clear binding":"At least one Adjust radii binding must remain.");
                        ImGui::SameLine();
                        if(bindingAtDefault(i,col)){
                            ImGui::Dummy(ImVec2(side,side));
                        } else {
                            ImGui::BeginDisabled(wasCapturing);
                            const bool resetFocus=bindingsFocus==keyFocus+2;
                            if(resetFocus) ImGui::PushStyleColor(ImGuiCol_Button,ImVec4(.85f,.72f,.42f,1));
                            const bool resetClicked=bindingResetButton(side);
                            if(resetFocus) ImGui::PopStyleColor();
                            if(!wasCapturing && (resetClicked || (activate && resetFocus))){
                                bindingsFocus=keyFocus+2;
                                if(col==2){if(canRemoveBinding(i,otherRoute)) saveJoy(i,"");else bindingsError="Keep at least one Adjust radii binding.";}
                                else if(col==1) saveButton(i,padDefaults[i]);else saveKey(i,guideBindings[i].initial);
                            }
                            ImGui::EndDisabled();
                            if(ImGui::IsItemHovered()) ImGui::SetTooltip("Restore default");
                        }
                        const auto warning=col==2?joyWarning(i):col==1?padBindingWarning(i):bindingWarning(i,bindingChips);
                        if(!warning.empty()){
                            ImGui::PushStyleColor(ImGuiCol_Text,ImVec4(.72f,.24f,.08f,1));
                            { paper::Font font(paper::fLabel,13.5f); ImGui::TextWrapped("%s",warning.c_str()); } ImGui::PopStyleColor();
                        }
                        ImGui::PopID();
                    }

                    ImGui::PopID();
                }
                ImGui::EndTable();
            }
            ImGui::PopStyleColor(2);
            {
                paper::Font font(paper::fLabel,13.5f);
                if(captureBinding>=0) ImGui::TextUnformatted("Press input or Esc to cancel.");
                else ImGui::TextUnformatted("Select a binding to change it. X clears it; Reset restores the default.");
                if(!bindingsError.empty()) ImGui::TextWrapped("%s",bindingsError.c_str());
                ImGui::TextWrapped("Warnings are informational. Game defaults are a reference; remapped game controls and other mods are not checked.");
                ImGui::TextWrapped("Hold bindings may also trigger game actions. Back / Grade grid is the exception.");
                ImGui::TextWrapped("If the Adjust radii controller is disconnected, R is available as a fallback.");
                ImGui::TextUnformatted("Saved automatically");
            }
        }
        ImGui::End();
        ImGui::SetNextFrameWantCaptureKeyboard(true);
        ImGui::SetNextFrameWantCaptureMouse(true);
        return false;
    }
    bool drawSettings(PadInput pad,WORD pressed,int vertical,int horizontal,bool activate,bool escape,
                      bool wasTyping,StickRadii& radii){
        if(bindingsTab) return drawBindings(pressed,vertical,horizontal,activate,escape);
        constexpr int last=13;
        settingsFocus=(settingsFocus+vertical+last+1)%(last+1);
        if(escape || (pressed&XINPUT_GAMEPAD_B)){closeSettings(); return false;}
        if(settingsFocus==0 && horizontal<0){closeSettings(); return false;}
        ImGui::SetNextWindowPos(ImVec2(24*paper::S(),88*paper::S()),ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(guidePanelWidth(true),0));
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
                if(guideCheckbox(label,&value)) settingsFocus=row;
                if(settingsFocus==row)
                    drawPanelFocus(ImGui::GetWindowDrawList(),ImGui::GetItemRectMin(),ImGui::GetItemRectMax());
            };
            toggle(1,"Placement preview rings",settingsDraft.previewRings);
            toggle(2,"Ruler and crosshair",settingsDraft.ruler);
            toggle(3,"Allow hiding grade sticks",settingsDraft.hiding);
            for(unsigned i=0;i<2;++i){
                const int row=4+int(i);
                ImGui::PushID(int(i));
                const char* label=i==0?"Default ring 1 radius (m)":"Default ring 2 radius (m)";
                const float available=ImGui::GetContentRegionAvail().x, inputWidth=guideRadiusFieldWidth();
                const float fieldX=ImGui::GetCursorPosX()+available-inputWidth;
                ImGui::TextUnformatted(label);
                if(ImGui::CalcTextSize(label).x+ImGui::GetStyle().ItemSpacing.x+inputWidth<=available){
                    ImGui::SameLine(0,0);
                    ImGui::SetCursorPosX(fieldX);
                }
                ImGui::SetNextItemWidth(std::min(inputWidth,available));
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
            if(!firstValid || !secondValid) ImGui::TextWrapped("Enter 0 (off) or 0.05 to 50.00 m.");
            if(activateGuideSettings(settingsDraft,radii)){
                // Live rendering, with a quiet period before writing the INI.
                settingsPending=true;
                settingsSaveAt=GetTickCount64()+250;
                changed=true;
            }
            if(settingsFailed) paper::Note("Could not save settings. Check the mod log.");
            else { paper::Font font(paper::fLabel,13.5f); ImGui::TextUnformatted(settingsPending?"Saving automatically...":"Saved automatically"); }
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
        if(tab) vertical=bindingsTab?0:(ImGui::GetIO().KeyShift?-1:1);
        else if(!wasTyping && !vertical) vertical=int(keyboardDown)-int(keyboardUp);
        constexpr WORD horizontalButtons=XINPUT_GAMEPAD_DPAD_LEFT|XINPUT_GAMEPAD_DPAD_RIGHT;
        const WORD direction=pad.buttons&horizontalButtons;
        const int padStep=int(direction==XINPUT_GAMEPAD_DPAD_RIGHT)-int(direction==XINPUT_GAMEPAD_DPAD_LEFT);
        const int repeated=padHorizontalStep(direction,padStep,now,repeatButton,repeatAt,settingsTab);
        const int horizontal=bindingsTab && tab?(ImGui::GetIO().KeyShift?-1:1):padStep?repeated:(wasTyping?0:int(keyboardRight)-int(keyboardLeft));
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
        ImGui::SetNextWindowSize(ImVec2(guidePanelWidth(false),0));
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
            const char* colour=groupStickColour(panelSite.load(),group);
            if(colour && *colour){
                std::string title=colour;
                if(title[0]>='a' && title[0]<='z') title[0]=char(title[0]-'a'+'A');
                ImGui::Text("%s Stick #%u",title.c_str(),id);
            } else ImGui::Text("Stick #%u",id);
            for(unsigned i=0;i<draft.size();++i){
                ImGui::PushID(int(i));
                ImGui::BeginGroup();
                const float scale=paper::S(), inputWidth=guideRadiusFieldWidth();
                const float fieldX=ImGui::GetCursorPosX()+ImGui::GetContentRegionAvail().x-inputWidth;
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(i==0?"Ring 1 radius (m)":"Ring 2 radius (m)");
                ImGui::SameLine(0,0);
                ImGui::SetCursorPosX(fieldX);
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
            if(colour) std::snprintf(scopeLabel,sizeof scopeLabel,"Apply to all %s sticks###apply_to_group",colour);
            else std::snprintf(scopeLabel,sizeof scopeLabel,"Apply to all sticks of this colour###apply_to_group");
            if(guideCheckbox(scopeLabel,&applyToGroup))
                focus=PanelItem::group;
            if(focus==PanelItem::group)
                drawPanelFocus(ImGui::GetWindowDrawList(),ImGui::GetItemRectMin(),ImGui::GetItemRectMax());
            Radii values{};
            const bool valid=parseRadius(fields[0],values[0]) && parseRadius(fields[1],values[1]);
            if(!valid) ImGui::TextWrapped("Enter 0 (off) or 0.05 to 50.00 m.");
            if(before!=draft){
                singlePending=true;
                singleSaveAt=now+250;
            }
            if(closing) finish(radii,file,view);
            else saveSingleIfDue(now,radii,file,view);
            { paper::Font font(paper::fLabel,13.5f);
                if(saveFailed) paper::Note("Could not save the radii. Check the mod log.");
                else if(applyToGroup) ImGui::TextWrapped("Preview - all sticks saved when closed");
                else ImGui::TextUnformatted(singlePending?"Saving automatically...":"Saved automatically");
                if(controllerHints) ImGui::TextWrapped("D-pad to move   A to select   B to close");
                else ImGui::TextWrapped("Tab or arrows to move   Esc to close");
            }
        }
        ImGui::End();
        ImGui::SetNextFrameWantCaptureKeyboard(true);
        ImGui::SetNextFrameWantCaptureMouse(true);
        return before!=draft || previousScope!=applyToGroup || !open;
    }
};
