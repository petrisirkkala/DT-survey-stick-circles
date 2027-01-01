#pragma once
// Local preferences, separate from per-site/per-stick saved data.
struct GuideSettings {
    bool ruler=true, previewRings=true, hiding=true, outline=true, editToggle=false;
    Radii defaults=defaultRadii;
    std::array<unsigned,3> colours{0,1,2};
    unsigned opacity=100;
    bool operator==(const GuideSettings&) const=default;
};
constexpr std::array<Colour,8> guidePalette{{
    {1.f,.46f,.10f,1.f}, {1.f,.83f,.18f,1.f}, {.35f,.86f,1.f,1.f},
    {1.f,1.f,1.f,1.f}, {.30f,1.f,.30f,1.f}, {1.f,.30f,.65f,1.f},
    {.67f,.46f,1.f,1.f}, {1.f,.22f,.22f,1.f}
}};
bool decodeGuideSettings(const std::string& value, GuideSettings& out){
    std::istringstream input(value);
    input.imbue(std::locale::classic());
    unsigned version=0,ruler=0,preview=0,hiding=0,outline=1,editToggle=0;
    GuideSettings next;
    if(!(input>>version>>ruler>>preview>>hiding>>next.defaults[0]>>next.defaults[1]
         >>next.colours[0]>>next.colours[1]>>next.colours[2]>>next.opacity) ||
       (version<1 || version>3) || ruler>1 || preview>1 || hiding>1 ||
       !validRadius(next.defaults[0]) || !validRadius(next.defaults[1]) ||
       next.opacity<10 || next.opacity>100 ||
       std::any_of(next.colours.begin(),next.colours.end(),[](unsigned c){return c>=guidePalette.size();})) return false;
    if(version>=2 && (!(input>>outline) || outline>1)) return false;
    if(version>=3 && (!(input>>editToggle) || editToggle>1)) return false;
    next.outline=outline!=0;
    next.editToggle=editToggle!=0;
    input>>std::ws;
    if(!input.eof()) return false;
    next.ruler=ruler!=0; next.previewRings=preview!=0; next.hiding=hiding!=0;
    out=next;
    return true;
}
std::string encodeGuideSettings(const GuideSettings& s){
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out<<3<<' '<<s.ruler<<' '<<s.previewRings<<' '<<s.hiding<<' '
       <<s.defaults[0]<<' '<<s.defaults[1]<<' '<<s.colours[0]<<' '<<s.colours[1]<<' '<<s.colours[2]<<' '<<s.opacity<<' '<<s.outline<<' '<<s.editToggle;
    return out.str();
}
GuideSettings guideSettings{};
std::atomic<bool> hideFeatureEnabled{true};
std::atomic<bool> editToggleEnabled{false},editToggleReady{false};

bool activateGuideSettings(const GuideSettings& next,StickRadii& radii){
    if(next==guideSettings) return false;
    const bool radiiChanged=next.defaults!=guideSettings.defaults;
    guideSettings=next;
    hideFeatureEnabled=next.hiding;
    editToggleEnabled=next.editToggle;
    radii.defaults=next.defaults;
    if(radiiChanged) radii.lastApplied.reset();
    return true;
}

bool sameColour(Colour a,Colour b){
    return a.r==b.r && a.g==b.g && a.b==b.b && a.a==b.a;
}
unsigned guideColourIndex(Colour value){
    if(sameColour(value,ringColour(0))) return 0;
    if(sameColour(value,ringColour(1))) return 1;
    return 2;
}
// Called only on newly generated mod lines; native game lines are never changed.
void applyGuideSettings(std::vector<Line>& lines,const GuideSettings& settings,bool preview){
    std::erase_if(lines,[&](const Line& line){
        const unsigned source=guideColourIndex(line.from);
        return source==2 ? !settings.ruler : preview && !settings.previewRings;
    });
    // The engine's 3D line format has no stroke-width field. Add two
    // slightly offset dark strokes in the guide plane for ruler geometry
    // and vector glyphs, then draw the original colour at its exact position.
    const size_t count=lines.size();
    if(settings.outline && settings.ruler){
        const auto rulers=std::count_if(lines.begin(),lines.end(),[](const Line& l){return guideColourIndex(l.from)==2;});
        lines.reserve(count+2*rulers);
        for(size_t i=0;i<count;++i){
            const auto line=lines[i];
            if(guideColourIndex(line.from)!=2) continue;
            const double dx=line.end.x-line.start.x, dz=line.end.z-line.start.z;
            const double length=std::hypot(dx,dz);
            if(length<1e-8) continue;
            const bool fineGlyph=line.from.a==smallGlyphStrokeTag;
            constexpr double offset=.009;
            for(double sign:{-1.,1.}){
                const double x=-dz/length*offset*sign,z=dx/length*offset*sign;
                auto shift=[&](Point p){p.x+=x; p.z+=z; if(fineGlyph) p.y-=.004; p.pad=p.z; return p;};
                const Colour dark{.025f,.025f,.025f,settings.opacity/100.f};
                lines.push_back({shift(line.start),shift(line.end),dark,dark});
            }
        }
        // Render dark strokes before the unchanged foreground geometry.
        std::rotate(lines.begin(),lines.begin()+count,lines.end());
    }
    const size_t start=lines.size()-count;
    for(size_t i=start;i<lines.size();++i){
        auto& line=lines[i];
        auto colour=[&](Colour source){
            auto c=guidePalette[settings.colours[guideColourIndex(source)]];
            c.a*=settings.opacity/100.f;
            return c;
        };
        line.from=colour(line.from);
        line.to=colour(line.to);
    }
}
// Name the game's actual stick colour rather than hard-coding group IDs.
const char* stickColourName(float r,float g,float b){
    if(!std::isfinite(r) || !std::isfinite(g) || !std::isfinite(b) ||
       r<0 || g<0 || b<0 || r>1 || g>1 || b>1) return nullptr;
    const float top=std::max({r,g,b}), bottom=std::min({r,g,b});
    const float delta=top-bottom;
    if(top<.12f) return "black";
    if(delta/top<.15f) return top>.72f?"white":"grey";
    float hue=top==r ? 60.f*(g-b)/delta : top==g ? 60.f*(2+(b-r)/delta) : 60.f*(4+(r-g)/delta);
    if(hue<0) hue+=360.f;
    if(hue<15.f || hue>=345.f) return "red";
    if(hue<45.f) return "orange";
    if(hue<75.f) return "yellow";
    if(hue<165.f) return "green";
    if(hue<195.f) return "cyan";
    if(hue<255.f) return "blue";
    if(hue<290.f) return "purple";
    return "pink";
}
const char* groupStickColour(uintptr_t site,unsigned group){
    if(!site || group>=8) return nullptr;
    __try {
        const auto offset=groupColourOffset+12*group;
        return stickColourName(field<float>(site,offset),field<float>(site,offset+4),field<float>(site,offset+8));
    } __except(EXCEPTION_EXECUTE_HANDLER){return nullptr;}
}
ImU32 uiGuideColour(unsigned index){
    const auto c=guidePalette[index];
    return ImGui::ColorConvertFloat4ToU32(ImVec4(c.r,c.g,c.b,c.a));
}
