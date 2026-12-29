#pragma once

// This call is inside the game's explicit .save deletion routine. It is
// separate from autosave rotation and returns true only after actual removal.
constexpr uint32_t removeSaveCall=0x8ad2b2, removeSaveFile=0x1c69260;
void* originalRemoveSave=nullptr;
using RemoveSaveFile=bool (*)(const void*,void*);

bool copyRemovedPath(const void* path,std::array<wchar_t,4096>& buffer){
    __try {
        const auto address=reinterpret_cast<uintptr_t>(path);
        const auto* name=field<const wchar_t*>(address,0);
        const auto length=field<size_t>(address,sizeof(void*));
        if(!name || !length || length>=buffer.size() || wmemchr(name,L'\0',length)) return false;
        std::copy_n(name,length,buffer.data());
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool removeSaveAndRadii(const void* path,void* error){
    const bool removed=reinterpret_cast<RemoveSaveFile>(originalRemoveSave)(path,error);
    if(!removed) return false;
    try {
        std::array<wchar_t,4096> name{};
        if(!copyRemovedPath(path,name)) return true;
        std::filesystem::path save(name.data());
        if(!save.is_absolute() || _wcsicmp(save.extension().c_str(),L".save")!=0) return true;
        if(GetFileAttributesW(save.c_str())!=INVALID_FILE_ATTRIBUTES ||
           GetLastError()!=ERROR_FILE_NOT_FOUND) return true;
        save+=L".stick-circles.tsv";
        if(DeleteFileW(save.c_str())) api->Log(mod,"Removed circle radii for deleted save slot");
        else if(GetLastError()!=ERROR_FILE_NOT_FOUND)
            api->Log(mod,"Could not remove the circle radii file for the deleted save slot");
    } catch(...) {
        api->Log(mod,"Could not check the circle radii file for the deleted save slot");
    }
    return true;
}

bool installSaveCleanup(){
    return api->HookCall(mod,removeSaveCall,removeSaveFile,
                         reinterpret_cast<void*>(&removeSaveAndRadii),&originalRemoveSave)!=0;
}
