#pragma once
// DirectInput instance GUID + button number; never bind analog axes.
constexpr std::array<const char*,3> joySettings{"toggle joystick button","preview joystick button","edit joystick button"};
std::array<std::string,3> joyBinding{};
struct JoyDevice {
    std::string id,name,path,model;
    IDirectInputDevice8A* device=nullptr;
    std::array<BYTE,128> buttons{},previous{};
    bool available=false;
    HANDLE changed=nullptr;
    bool needsPoll=true,buffered=false;
    ULONGLONG checked=0;
};
std::vector<JoyDevice> joyDevices; // frame-thread snapshots, never call device APIs here
std::vector<JoyDevice> workerJoyDevices; // exclusively owned by one background job
std::atomic<bool> joyJobBusy{false};
SRWLOCK joySnapshotLock=SRWLOCK_INIT;
std::vector<JoyDevice> joySnapshot;
uint64_t joySnapshotEpoch=0;
ULONGLONG joySnapshotAt=0;
struct JoyRequest {
    HMODULE module=nullptr;
    HWND window=nullptr;
    std::array<std::string,3> bindings;
    uint64_t epoch=0;
    bool enabled=false, captureAll=false;
};
JoyRequest joyRequest; // single writer, published before submission

IDirectInput8A* joystickInput=nullptr;
ULONGLONG lastJoyScan=0;
HWND joystickWindow=nullptr;
std::string joystickId(const GUID& guid){
    char out[33]{};
    const auto* bytes=reinterpret_cast<const unsigned char*>(&guid);
    for(unsigned i=0;i<16;++i) std::snprintf(out+i*2,3,"%02x",unsigned(bytes[i]));
    return out;
}
struct JoyRole {std::string path,model,name;};
std::vector<JoyRole> gameJoyRoles;
std::filesystem::path joyRoleFile;
ULONGLONG roleCheckAt=0;
std::string lowerAscii(std::string value){
    for(char& c:value) if(c>='A' && c<='Z') c=char(c-'A'+'a');
    return value;
}
std::string quotedRoleValue(std::string_view line){
    const auto first=line.find('"'),last=line.rfind('"');
    if(first==std::string_view::npos || last<=first) return {};
    std::string value;
    for(size_t i=first+1;i<last;++i){
        if(line[i]=='\\' && i+1<last && line[i+1]=='\\') ++i;
        value+=line[i];
    }
    return lowerAscii(value);
}
std::vector<JoyRole> readJoyRoles(std::istream& stream){
    std::vector<JoyRole> roles; JoyRole current; bool active=false;
    const auto finish=[&]{if(active && !current.path.empty() && !current.name.empty() && current.name!="off") roles.push_back(current); current={};};
    std::string line;
    while(std::getline(stream,line)){
        if(line.starts_with("[")){finish();active=line.starts_with("[[joystick]]");}
        else if(active){
            if(line.starts_with("path =")) current.path=quotedRoleValue(line);
            else if(line.starts_with("model =")) current.model=quotedRoleValue(line);
            else if(line.starts_with("kind =")){
                current.name=quotedRoleValue(line);
                if(current.name=="right stick") current.name="right";
                else if(current.name=="left stick") current.name="left";
            }
        }
    }
    finish();return roles;
}
std::string roleForJoystick(const JoyDevice& device){
    for(const auto& role:gameJoyRoles) if(!device.path.empty() && role.path==device.path) return role.name;
    // Some DirectInput drivers expose a different interface path. Only fall
    // back to a model if both game config and connected devices are unique.
    if(device.model.empty()) return {};
    const auto count=std::count_if(joyDevices.begin(),joyDevices.end(),[&](const auto& d){return d.model==device.model;});
    if(count!=1) return {};
    std::string found;
    for(const auto& role:gameJoyRoles) if(role.model==device.model){
        if(!found.empty()) return {};
        found=role.name;
    }
    return found;
}
void refreshJoyRoles(const char* savePath){
    if(GetTickCount64()<roleCheckAt) return;
    roleCheckAt=GetTickCount64()+2000;
    if(!savePath || !*savePath) return;
    const int size=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,savePath,-1,nullptr,0);
    if(size<=1) return;
    std::wstring wide(size_t(size),L'\0');
    if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,savePath,-1,wide.data(),size)) return;
    wide.pop_back();
    auto current=std::filesystem::path(wide).parent_path();
    if(!current.is_absolute()) return;
    for(unsigned i=0;i<5 && !current.empty();++i){
        auto path=current/L"settings.machine.toml";
        std::error_code ec;
        const auto bytes=std::filesystem::file_size(path,ec);
        if(!ec && bytes<256*1024){
            std::ifstream input(path);
            if(input){gameJoyRoles=readJoyRoles(input);joyRoleFile=path;}
            return;
        }
        const auto parent=current.parent_path();
        if(parent==current) break;
        current=parent;
    }
    gameJoyRoles.clear();joyRoleFile.clear();
}
BOOL CALLBACK discoverJoystick(const DIDEVICEINSTANCEA* instance,void*){
    const DWORD type=GET_DIDEVICE_TYPE(instance->dwDevType);
    // XInput pads are captured in their own column, not duplicated here.
    if(type==DI8DEVTYPE_GAMEPAD || type==DI8DEVTYPE_KEYBOARD || type==DI8DEVTYPE_MOUSE) return DIENUM_CONTINUE;
    const auto id=joystickId(instance->guidInstance);
    for(const auto& item:workerJoyDevices) if(item.id==id) return DIENUM_CONTINUE;
    IDirectInputDevice8A* device=nullptr;
    if(FAILED(joystickInput->CreateDevice(instance->guidInstance,&device,nullptr))) return DIENUM_CONTINUE;
    if(FAILED(device->SetDataFormat(&c_dfDIJoystick2)) ||
       FAILED(device->SetCooperativeLevel(joystickWindow,DISCL_NONEXCLUSIVE|DISCL_BACKGROUND))){
        device->Release(); return DIENUM_CONTINUE;
    }
    DIPROPDWORD buffer{};
    buffer.diph.dwSize=sizeof buffer; buffer.diph.dwHeaderSize=sizeof(DIPROPHEADER);
    buffer.diph.dwHow=DIPH_DEVICE; buffer.dwData=128;
    const bool buffered=SUCCEEDED(device->SetProperty(DIPROP_BUFFERSIZE,&buffer.diph));
    HANDLE event=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    if(event && FAILED(device->SetEventNotification(event))){CloseHandle(event);event=nullptr;}
    DIDEVCAPS caps{};caps.dwSize=sizeof caps;
    const bool needsPoll=!event || FAILED(device->GetCapabilities(&caps)) || (caps.dwFlags&(DIDC_POLLEDDATAFORMAT|DIDC_POLLEDDEVICE))!=0;
    device->Acquire();
    DIPROPGUIDANDPATH property{};
    property.diph.dwSize=sizeof property; property.diph.dwHeaderSize=sizeof(DIPROPHEADER);
    property.diph.dwHow=DIPH_DEVICE;
    std::string path;
    if(SUCCEEDED(device->GetProperty(DIPROP_GUIDANDPATH,&property.diph))){
        char utf8[1024]{};
        if(WideCharToMultiByte(CP_UTF8,0,property.wszPath,-1,utf8,sizeof utf8,nullptr,nullptr))
            path=lowerAscii(utf8);
    }
    char model[32]{};
    std::snprintf(model,sizeof model,"vid_%04x&pid_%04x",unsigned(LOWORD(instance->guidProduct.Data1)),unsigned(HIWORD(instance->guidProduct.Data1)));
    workerJoyDevices.push_back({id,instance->tszInstanceName,path,model,device});
    auto& d=workerJoyDevices.back(); d.changed=event; d.needsPoll=needsPoll; d.buffered=buffered;
    return DIENUM_CONTINUE;
}
void loadJoy(){
    for(unsigned i=0;i<3;++i){
        char val[64]{}; api->Setting(mod,joySettings[i],val,sizeof val);
        joyBinding[i]=std::strcmp(val,"none")==0?"":val;
    }
}
bool saveJoy(unsigned i,std::string value){
    if(!api->SetSetting(mod,joySettings[i],value.empty()?"none":value.c_str())) return false;
    joyBinding[i]=std::move(value); return true;
}
void releaseWorkerJoy(){
    for(auto& d:workerJoyDevices){
        d.device->Unacquire();
        if(d.changed) {d.device->SetEventNotification(nullptr);CloseHandle(d.changed);}
        d.device->Release();
    }
    workerJoyDevices.clear();
    if(joystickInput){joystickInput->Release();joystickInput=nullptr;}
    lastJoyScan=0;joystickWindow=nullptr;
}
void readWorkerJoy(const JoyRequest& request){
    if(!request.enabled){releaseWorkerJoy();return;}
    const auto now=GetTickCount64();
    if(!joystickInput){
        joystickWindow=request.window;
        if(!joystickWindow || FAILED(DirectInput8Create(GetModuleHandle(nullptr),DIRECTINPUT_VERSION,IID_IDirectInput8A,
             reinterpret_cast<void**>(&joystickInput),nullptr))) return;
    }
    if(!lastJoyScan || now-lastJoyScan>=2000){
        lastJoyScan=now;
        joystickInput->EnumDevices(DI8DEVCLASS_GAMECTRL,discoverJoystick,nullptr,DIEDFL_ATTACHEDONLY);
    }
    for(auto& d:workerJoyDevices){
        if(!request.captureAll && std::none_of(request.bindings.begin(),request.bindings.end(),[&](const auto& value){return value.starts_with(d.id+":");})){
            d.buttons.fill(0);d.available=false;continue;
        }
        // Drivers that require Poll still run here, never on the frame thread.
        if(d.needsPoll) d.device->Poll();
        const bool changed=d.changed && WaitForSingleObject(d.changed,0)==WAIT_OBJECT_0;
        const bool heartbeat=!d.available || now-d.checked>=250;
        if(!changed && !d.needsPoll && !heartbeat) continue;
        if(d.buffered && d.available && !heartbeat){
            DIDEVICEOBJECTDATA events[128]{}; DWORD count=128;
            const HRESULT result=d.device->GetDeviceData(sizeof(DIDEVICEOBJECTDATA),events,&count,0);
            if(result==DI_OK){
                for(DWORD j=0;j<count;++j){
                    constexpr DWORD first=DWORD(offsetof(DIJOYSTATE2,rgbButtons));
                    const DWORD offset=events[j].dwOfs;
                    if(offset>=first && offset-first<d.buttons.size())
                        d.buttons[offset-first]=BYTE(events[j].dwData&0x80);
                }
                continue;
            }
        }
        // Initial state, periodic connection check, unsupported buffering or overflow.
        DIJOYSTATE2 state{};
        if(FAILED(d.device->GetDeviceState(sizeof state,&state))){
            if(FAILED(d.device->Acquire())){d.buttons.fill(0);d.available=false;continue;}
            if(d.needsPoll) d.device->Poll();
            if(FAILED(d.device->GetDeviceState(sizeof state,&state))){d.buttons.fill(0);d.available=false;continue;}
        }
        d.checked=now;d.available=true;
        std::copy_n(state.rgbButtons,d.buttons.size(),d.buttons.begin());
        if(d.buffered){
            DWORD count=INFINITE;
            d.device->GetDeviceData(sizeof(DIDEVICEOBJECTDATA),nullptr,&count,0);
        }
    }
}
void CALLBACK joyWorker(PTP_CALLBACK_INSTANCE instance,void* context){
    // Retain the DLL for this finite callback, even when the loader hot-reloads it.
    auto* request=static_cast<JoyRequest*>(context);
    FreeLibraryWhenCallbackReturns(instance,request->module);
    const auto epoch=request->epoch;
    try {
        readWorkerJoy(*request);
        auto snapshot=workerJoyDevices;
        for(auto& d:snapshot){d.device=nullptr;d.changed=nullptr;}
        AcquireSRWLockExclusive(&joySnapshotLock);
        joySnapshot.swap(snapshot);joySnapshotEpoch=epoch;joySnapshotAt=GetTickCount64();
        ReleaseSRWLockExclusive(&joySnapshotLock);
    } catch(...) {}
    joyJobBusy.store(false,std::memory_order_release);
}
void pollJoy(bool enabled,bool captureAll){
    static bool previousEnabled=false,previousCapture=false;
    static uint64_t epoch=1;
    static ULONGLONG submitted=0,lastRead=0;
    static bool cleanupNeeded=false;
    const auto now=GetTickCount64();
    if(enabled!=previousEnabled || captureAll!=previousCapture){
        ++epoch;cleanupNeeded=previousEnabled && !enabled;
        previousEnabled=enabled;previousCapture=captureAll;
        for(auto& d:joyDevices){d.buttons.fill(0);d.previous.fill(0);d.available=false;}
        lastRead=0;
    }
    // A snapshot's rising edges are exposed exactly once to the frame thread.
    for(auto& d:joyDevices) d.previous=d.buttons;
    std::vector<JoyDevice> next;
    ULONGLONG received=0;
    if(enabled && TryAcquireSRWLockExclusive(&joySnapshotLock)){
        if(joySnapshotEpoch==epoch && joySnapshotAt!=lastRead && GetTickCount64()-joySnapshotAt<=500){
            next.swap(joySnapshot);received=joySnapshotAt;
        }
        ReleaseSRWLockExclusive(&joySnapshotLock);
    }
    if(received){
        for(auto& d:next){
            auto old=std::find_if(joyDevices.begin(),joyDevices.end(),[&](const auto& item){return item.id==d.id;});
            d.previous=old!=joyDevices.end() && old->available ? old->buttons : d.buttons;
        }
        joyDevices.swap(next);lastRead=received;
    }
    if(!enabled || (lastRead && GetTickCount64()-lastRead>500))
        for(auto& d:joyDevices){d.buttons.fill(0);d.previous.fill(0);d.available=false;}
    if((!enabled && !cleanupNeeded) || now-submitted<16 || joyJobBusy.exchange(true,std::memory_order_acq_rel)) return;
    HMODULE module=nullptr;
    if(!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,reinterpret_cast<LPCSTR>(&joyWorker),&module)){
        joyJobBusy=false;return;
    }
    joyRequest={module,GetForegroundWindow(),joyBinding,epoch,enabled,captureAll};
    if(!TrySubmitThreadpoolCallback(joyWorker,&joyRequest,nullptr)){
        FreeLibrary(module);joyJobBusy=false;return;
    }
    submitted=now;cleanupNeeded=false;
}
bool decodeJoy(std::string_view value,std::string_view& id,unsigned& button){
    if(value.size()<34 || value[32]!=':') return false;
    id=value.substr(0,32);
    auto result=std::from_chars(value.data()+33,value.data()+value.size(),button);
    return result.ec==std::errc{} && result.ptr==value.data()+value.size() && button<128;
}
std::string joyChip(unsigned i,bool fullName=false){
    if(joyBinding[i].empty()) return {};
    std::string_view id; unsigned button=0;
    if(!decodeJoy(joyBinding[i],id,button)) return "Invalid binding";
    for(const auto& d:joyDevices) if(d.id==id){
        const auto role=roleForJoystick(d);
        if(!fullName && !role.empty()) return role+" button "+std::to_string(button+1);
        return d.name+" #"+std::to_string(button+1);
    }
    return "Disconnected #"+std::to_string(button+1);
}
bool joyDown(unsigned i,bool pressed=false){
    std::string_view id; unsigned button=0;
    if(!decodeJoy(joyBinding[i],id,button)) return false;
    for(const auto& d:joyDevices) if(d.id==id && d.available)
        return bool(d.buttons[button]&0x80) && (!pressed || !(d.previous[button]&0x80));
    return false;
}
bool joyConnected(unsigned i){
    std::string_view id;unsigned button=0;
    if(!decodeJoy(joyBinding[i],id,button)) return false;
    for(const auto& d:joyDevices) if(d.id==id && d.available) return true;
    return false;
}
std::string readJoyPress(){
    for(const auto& d:joyDevices) if(d.available)
        for(unsigned b=0;b<d.buttons.size();++b)
            if((d.buttons[b]&0x80) && !(d.previous[b]&0x80)) return d.id+":"+std::to_string(b);
    return {};
}
std::string joyWarning(unsigned index){
    if(joyBinding[index].empty()) return {};
    std::string warning;
    for(unsigned i=0;i<3;++i) if(i!=index && joyBinding[i]==joyBinding[index]){
        if(!warning.empty()) warning+="; ";
        warning+=guideBindings[i].label;
        if(i && index) warning+=" (different mode)";
    }
    return warning.empty()?warning:"Also used by mod: "+warning;
}
