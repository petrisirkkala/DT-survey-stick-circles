#pragma once
// Included inside survey.cpp's private namespace. These RVAs are specific to
// Dirt Town 0.2.0, game id 8bc760ee0dcf. All changes to the call site belong
// to Community Loader. Do not retain game pointers across calls.
constexpr uint32_t gradeCall=0xeacee6, buildLines=0x11ca4b0;
constexpr uint32_t alignedNew=0x1cfaa80, alignedDelete=0x1cfa980;
constexpr size_t bufferOffset=0x16da0;
using BuildLines=void (*)(uintptr_t);
void* originalBuild=nullptr;
Storage engineStorage{};

bool compatibleLayout(){
    // Producer clears size, writes 96 bytes and grows via aligned new/delete.
    // Renderer reads the same array and subtracts the active camera position.
    const auto code=api->game;
    return code && api->HookCall &&
        !std::memcmp(code+0x11ca51b,"\x48\xc7\x81\xa8\x6d\x01\x00\x00\x00\x00\x00",11) &&
        !std::memcmp(code+0x11caa7c,"\xc5\xfd\x11\x1a\xc5\xfd\x11\x42\x20\xc5\xfc\x11\x4a\x40",14) &&
        !std::memcmp(code+0x11caf10,"\xe8\x6b\xfb\xb2\x00",5) &&
        !std::memcmp(code+0x11cafb5,"\xe8\xc6\xf9\xb2\x00",5) &&
        !std::memcmp(code+0xcb7708,"\x48\x8b\x85\xa0\x6d\x01\x00",7);
}

void appendGuides(uintptr_t site){
    static size_t lastAdded=0;
    if(!site || fault) return;
    size_t added=0, base=0, capacity=0;
    AcquireSRWLockShared(&batchLock);
    __try {
        int player=-1;
        if(ready.site==site && (!ready.lines.empty() || !readyLabels.empty()) &&
           field<int>(site,0x1a50)==ready.revision &&
           selectedStickGroup(site)==ready.group &&
           field<int>(site,0xa88)==1 && !field<unsigned char>(site,0x16db8) &&
           !api->Session(&player)) {
            auto& target=*reinterpret_cast<LineBuffer*>(site+bufferOffset);
            base=target.size;
            if(append(target,ready.lines,engineStorage) &&
               append(target,readyLabels,engineStorage)){
                added=ready.lines.size()+readyLabels.size();
                capacity=target.capacity;
            } else fault=true;
        }
    } __finally {
        ReleaseSRWLockShared(&batchLock);
    }
    if(fault) api->Log(mod,"Native grade buffer rejected. Guides disabled.");
    if(added!=lastAdded){
        if(added) api->Log(mod,"Native grade lines: game=%zu guides=%zu capacity=%zu",base,added,capacity);
        else api->Log(mod,"Native guides hidden");
        lastAdded=added;
    }
}

void drawGrade(uintptr_t site){
    // Always invoke the chain exactly once, including while disabled. Its
    // first operation resets the count, so our additions live for one frame.
    reinterpret_cast<BuildLines>(originalBuild)(site);
    __try {
        appendGuides(site);
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        fault=true;
        api->Log(mod,"Native grade submission stopped after an exception");
    }
}

bool installNative(){
    if(!compatibleLayout()) return false;
    engineStorage={reinterpret_cast<decltype(Storage::allocate)>(api->game+alignedNew),
                   reinterpret_cast<decltype(Storage::release)>(api->game+alignedDelete)};
    return api->HookCall(mod,gradeCall,buildLines,reinterpret_cast<void*>(&drawGrade),&originalBuild)!=0;
}
