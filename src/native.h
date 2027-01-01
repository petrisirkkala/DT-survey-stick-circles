#pragma once
// Included inside survey.cpp's private namespace. These RVAs are specific to
// Dirt Town staging5, game id d92831bb5c11. All changes to the call site belong
// to Community Loader. Do not retain game pointers across calls.
constexpr uint32_t gradeCall=0xd90831, buildLines=0x10b43a0;
constexpr uint32_t alignedNew=0x1b24d70, alignedDelete=0x1b24c70;
constexpr size_t bufferOffset=0x928;
constexpr size_t otherGradeModeOffset=0x940;
using BuildLines=void (*)(uintptr_t);
void* originalBuild=nullptr;
Storage engineStorage{};

bool compatibleLayout(){
    // Producer clears size, writes 96 bytes and grows via aligned new/delete.
    // Staging5 moved the line array into the grade state at site+0x910.
    const auto code=api->game;
    return code && api->HookCall &&
        !std::memcmp(code+0x10b440d,"\x48\x8b\x99\x10\x09\x00\x00\x48\xc7\x83\x30\x09\x00\x00\x00\x00\x00\x00",18) &&
        !std::memcmp(code+0x10b4995,"\xc5\xfd\x11\x2a\xc5\xfd\x11\x52\x20\xc5\xfc\x11\x42\x40",14) &&
        !std::memcmp(code+0x10b4e3f,"\xe8\x2c\xff\xa6\x00",5) &&
        !std::memcmp(code+0x10b4ee4,"\xe8\x87\xfd\xa6\x00",5);
}

void appendGuides(uintptr_t site){
    static size_t lastAdded=0;
    if(!site || fault) return;
    size_t added=0, base=0, capacity=0;
    AcquireSRWLockShared(&batchLock);
    __try {
        int player=-1;
        const auto grade=gradeState(site);
        if(grade && ready.site==site && (!ready.lines.empty() || !readyLabels.empty()) &&
           field<int>(grade,revisionOffset)==ready.revision &&
           field<unsigned>(grade,selectedGroupOffset)==ready.group &&
           field<int>(site,gradeToolOffset)==1 && !field<unsigned char>(grade,otherGradeModeOffset) &&
           !api->Session(&player)) {
            auto& target=*reinterpret_cast<LineBuffer*>(grade+bufferOffset);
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
