#pragma once

// Keep the mod's data next to the exact save slot, with a different suffix.
std::filesystem::path radiiFileFor(const char* savePath){
    if(!*savePath) return {};
    const int size=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,savePath,-1,nullptr,0);
    if(size<=1) return {};
    std::wstring wide(size_t(size),L'\0');
    if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,savePath,-1,wide.data(),size)) return {};
    wide.pop_back();
    std::filesystem::path path(wide);
    if(!path.is_absolute() || _wcsicmp(path.extension().c_str(),L".save")!=0) return {};
    path+=L".stick-circles.tsv";
    return path;
}

constexpr char radiiHeader[]="survey-stick-circles 3";
constexpr uintmax_t maxRadiiFileSize=256*1024;

std::string encodeRadii(const StickRadii& radii,const Survey& view){
    std::ostringstream stream;
    stream.imbue(std::locale::classic());
    stream<<radiiHeader<<'\n'<<"hidden_groups\t"<<radii.hiddenGroups<<'\n'
          <<std::setprecision(std::numeric_limits<float>::max_digits10);
    for(unsigned group=0;group<radii.overrides.size();++group){
        const auto& sticks=view.groups[group];
        for(unsigned i=0;i<sticks.count;++i){
            const auto& row=sticks.rows[i];
            const auto entry=radii.overrides[group].find(row.id);
            const auto values=entry==radii.overrides[group].end()?Radii{0,0}:entry->second;
            const bool visible=radii.visible(group,row.id);
            if(!visible && entry==radii.overrides[group].end()) continue;
            stream<<group<<'\t'<<row.id<<'\t'<<row.x<<'\t'<<row.z<<'\t'
                  <<values[0]<<'\t'<<values[1]<<'\t'<<visible<<'\n';
        }
    }
    return stream.str();
}

bool decodeRadii(std::istream& stream,StickRadii& radii,const Survey& view){
    std::string line;
    if(!std::getline(stream,line)) return false;
    if(!line.empty() && line.back()=='\r') line.pop_back();
    const bool legacy=line=="survey-stick-circles 1";
    const bool version2=line=="survey-stick-circles 2";
    if(!legacy && !version2 && line!=radiiHeader) return false;
    StickRadii loaded;
    loaded.defaults=radii.defaults;
    loaded.lastApplied=radii.lastApplied;
    loaded.showOnPlacement=radii.showOnPlacement;
    if(!legacy && !version2){
        if(!std::getline(stream,line)) return false;
        std::istringstream groups(line);
        std::string label;
        if(!(groups>>label>>loaded.hiddenGroups) || label!="hidden_groups" ||
           loaded.hiddenGroups>255) return false;
        groups>>std::ws;
        if(!groups.eof()) return false;
    }
    unsigned count=0;
    while(std::getline(stream,line)){
        if(++count>limit*8) return false;
        std::istringstream rowStream(line);
        rowStream.imbue(std::locale::classic());
        unsigned group,id;
        float x,z;
        Radii values;
        int visibility=0;
        if(!(rowStream>>group>>id>>x>>z>>values[0]>>values[1]) || group>=8 || !id ||
           !std::isfinite(x) || !std::isfinite(z))
            return false;
        const bool usesDefaults=!legacy && values==Radii{0,0};
        if(!usesDefaults && (!validRadius(values[0]) || !validRadius(values[1]))) return false;
        if(!legacy && (!(rowStream>>visibility) || (visibility!=0 && visibility!=1))) return false;
        rowStream>>std::ws;
        if(!rowStream.eof()) return false;
        const auto& sticks=view.groups[group];
        for(unsigned i=0;i<sticks.count;++i){
            const auto& row=sticks.rows[i];
            if(row.id==id && row.x==x && row.z==z){
                if(!usesDefaults) loaded.set(group,id,values);
                loaded.setVisible(group,id,visibility!=0);
                break;
            }
        }
    }
    if(!stream.eof() || stream.bad()) return false;
    radii=std::move(loaded);
    return true;
}

bool readRadiiFile(const std::filesystem::path& path,StickRadii& radii,const Survey& view){
    const DWORD attributes=GetFileAttributesW(path.c_str());
    if(attributes==INVALID_FILE_ATTRIBUTES) return GetLastError()==ERROR_FILE_NOT_FOUND;
    std::error_code error;
    if(std::filesystem::file_size(path,error)>maxRadiiFileSize || error) return false;
    std::ifstream stream(path,std::ios::binary);
    return stream && decodeRadii(stream,radii,view);
}

bool writeRadiiFile(const std::filesystem::path& path,const StickRadii& radii,const Survey& view){
    const std::string content=encodeRadii(radii,view);
    if(content.size()>maxRadiiFileSize) return false;
    auto temporary=path;
    LARGE_INTEGER timestamp{};
    QueryPerformanceCounter(&timestamp);
    temporary+=L".tmp-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(timestamp.QuadPart);
    HANDLE file=CreateFileW(temporary.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,
                            FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE) return false;
    DWORD written=0;
    const DWORD length=static_cast<DWORD>(content.size());
    const bool complete=WriteFile(file,content.data(),length,&written,nullptr) &&
                        written==length && FlushFileBuffers(file);
    const bool closed=CloseHandle(file)!=0;
    if(complete && closed && MoveFileExW(temporary.c_str(),path.c_str(),
                                        MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) return true;
    DeleteFileW(temporary.c_str());
    return false;
}

struct RadiiFile {
    std::filesystem::path path;
    bool readable=true;
    bool pending=false;

    void sync(const char* savePath,const Survey& view,StickRadii& radii,bool newSite){
        auto next=radiiFileFor(savePath);
        if(!newSite && path==next) return;
        const bool carry=!newSite && pending && path.empty();
        path=std::move(next);
        pending=false;
        readable=true;
        if(!carry) radii.clear();
        if(path.empty()){
            pending=carry;
            return;
        }
        if(carry){
            // Same running site, now writing to a new slot (or its first slot).
            StickRadii existing;
            readable=readRadiiFile(path,existing,view);
            pending=!readable || !writeRadiiFile(path,radii,view);
            if(pending) api->Log(mod,"Could not carry circle radii to the new save slot");
        } else {
            readable=readRadiiFile(path,radii,view);
            if(readable){
                size_t count=0, visible=0;
                for(const auto& entries:radii.overrides) count+=entries.size();
                for(const auto& ids:radii.visibleSticks) visible+=ids.size();
                api->Log(mod,"Loaded %zu radius override(s) and %zu visible stick guide(s) for this save slot",
                         count,visible);
            } else api->Log(mod,"Could not read the circle radii file");
        }
    }

    bool save(const StickRadii& radii,const Survey& view){
        if(path.empty()){
            pending=true;
            return true;
        }
        if(!readable){
            StickRadii existing;
            if(!readRadiiFile(path,existing,view)) return false;
            readable=true;
        }
        if(!writeRadiiFile(path,radii,view)) return false;
        pending=false;
        return true;
    }
};
