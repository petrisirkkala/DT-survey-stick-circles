#define NOMINMAX
#include "grade_lines.h"
#include "paper.h"
#include <algorithm>
#include <atomic>
#include <bit>
#include <charconv>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <numeric>
#include <sstream>
#include <unordered_map>
#include <unordered_set>
#include "modloader.h"
#include <Xinput.h>
#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>
#pragma comment(lib,"dinput8.lib")
#pragma comment(lib,"dxguid.lib")
#pragma comment(lib,"xinput.lib")

namespace {
const MLApi* api;
constexpr char mod[]="stick_circles";
using namespace grade;
struct Area {unsigned mode,next; const Row* rows; size_t count,capacity;};
struct Block {const unsigned* indices; size_t count,capacity;};
static_assert(sizeof(Row)==24 && sizeof(Area)==32 && sizeof(Block)==24);

// Read scalar fields only during a live callback for build d92831bb5c11.
template<class T> T field(uintptr_t site, size_t offset) {
    T value;
    std::memcpy(&value,reinterpret_cast<const void*>(site+offset),sizeof(T));
    return value;
}

constexpr size_t gradeStateOffset=0x910;
constexpr size_t gradeToolOffset=0x820;
constexpr size_t revisionOffset=0x400;
constexpr size_t selectedGroupOffset=0x408;
constexpr size_t editedGroupOffset=0x470;
constexpr size_t editedIdOffset=0x474;
constexpr size_t groupColourOffset=0x9e4;

uintptr_t gradeState(uintptr_t site) {
    return field<uintptr_t>(site,gradeStateOffset);
}

unsigned selectedStickGroup(uintptr_t site) {
    const auto grade=gradeState(site);
    return grade ? field<unsigned>(grade,selectedGroupOffset) : 8;
}

// Only copied survey data crosses from the simulation to the input callback.
SRWLOCK guard=SRWLOCK_INIT;
Survey published{}, working{};
std::atomic<unsigned> ticks{0};
std::atomic<bool> fault{false};

bool capture(uintptr_t site, Survey& w, bool report) {
    const auto grade=gradeState(site);
    if(!grade) return false;
    w.site=site;
    w.revision=field<int>(grade,revisionOffset);
    w.step=field<float>(grade,0x42c);
    if(!(w.step>0 && w.step<=1)) return false;
    // The game logs this string as its active save path.
    w.savePath.fill(0);
    const auto* path=field<const char*>(site,0x3fb0);
    const auto pathLength=strnlen_s(path,w.savePath.size());
    if(pathLength>0 && pathLength<w.savePath.size()){
        std::memcpy(w.savePath.data(),path,pathLength);
    }
    for(unsigned gi=0;gi<8;++gi) {
        const auto a=field<Area>(grade,gi*sizeof(Area));
        auto& g=w.groups[gi];
        g.count=g.length=0;
        if(!a.count) continue;
        if((a.mode&255)>1 || a.count>limit || a.count>a.capacity || !a.rows) return false;
        g.count=unsigned(a.count);
        g.road=(a.mode&255)==1;
        g.next=a.next;
        std::memcpy(g.rows,a.rows,a.count*sizeof(Row));
        for(unsigned j=0;j<g.count;++j) {
            const auto& r=g.rows[j];
            if(!validRow(r,w.step) || r.id>=g.next) return false;
            for(unsigned k=0;k<j;++k) if(r.id==g.rows[k].id) return false;
        }
    }
    if(report) api->Log(mod,"survey start rev=%d step=%.9g",w.revision,w.step);
    for(unsigned gi=0;gi<8;++gi) {
        auto& g=w.groups[gi];
        if(g.count<2) continue;
        const auto offset=0x100+gi*0x60;
        auto faces=field<Block>(grade,offset);
        auto ring=field<Block>(grade,offset+48);
        auto road=field<Block>(grade,offset+72);
        Edge edges[limit]{};
        if(report) api->Log(mod,"area=%u mode=%s sticks=%u next=%u faces=%zu ring=%zu chain=%zu",gi,
                     g.road?"road":"pad",g.count,g.next,faces.count,ring.count,road.count);
        if(g.road) {
            if(road.count>road.capacity || road.count!=g.count ||
               !roadEdges(g.count,road.indices,unsigned(road.count),edges)) continue;
            g.length=g.count-1;
            std::copy_n(edges,g.length,g.edges);
        } else {
            if(!faces.count || faces.count>2*g.count || faces.count>faces.capacity ||
               !ring.count || ring.count>g.count || ring.count>ring.capacity ||
               !faces.indices || !ring.indices) continue;
            Triangle triangles[2*limit];
            Side sides[limit];
            std::memcpy(triangles,faces.indices,faces.count*sizeof(Triangle));
            std::memcpy(sides,ring.indices,ring.count*sizeof(Side));
            if(!padEdges(g.count,triangles,unsigned(faces.count),sides,unsigned(ring.count),edges)) {
                if(report) api->Log(mod,"area=%u rejected boundary. First triangle %u,%u,%u first side %u,%u",
                    gi, triangles[0].vertex[0],triangles[0].vertex[1],triangles[0].vertex[2],
                    sides[0].face,sides[0].side);
                continue;
            }
            g.length=unsigned(faces.count);
            std::copy_n(triangles,g.length,g.mesh);
        }
    }
    if(report) api->Log(mod,"survey end rev=%d",w.revision);
    return grade==gradeState(site) && w.revision==field<int>(grade,revisionOffset);
}

void survey(uintptr_t site) {
    static uintptr_t previous=0;
    static int revision=-1;
    static unsigned samples=0;
    int player=-1;
    if(fault || !site || api->Session(&player)) return;
    __try {
        unsigned tick=++ticks;
        const auto grade=gradeState(site);
        if(!grade) return;
        int rev=field<int>(grade,revisionOffset);
        bool changed=previous!=site || revision!=rev;
        if(!changed && tick%60) return;
        if(changed) { previous=site; revision=rev; samples=0; }
        bool report=samples<2;
        if(!capture(site,working,report)) {
            working.site=0;
            if(report) api->Log(mod,"survey skipped: inconsistent snapshot");
        }
        ++samples;
        if(TryAcquireSRWLockExclusive(&guard)) {
            published=working;
            ReleaseSRWLockExclusive(&guard);
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        fault=true;
        api->Log(mod,"survey stopped: incompatible layout");
    }
}
#include "stick_radii.h"
#include "guide_settings.h"
#include "map_preview.h"
#include "group_visibility.h"
#include "preview.h"
#include "native.h"
#include "controller.h"
#include "control_hints.h"
#include "save_cleanup.h"
}
BOOL WINAPI DllMain(HINSTANCE,DWORD reason,LPVOID) {
    if(reason==DLL_PROCESS_ATTACH) {
        api=MLBind();
        if(api && api->version>=5 && api->engine && api->game_id &&
           !std::strcmp(api->game_id,"d92831bb5c11") &&
           api->Subscribe(mod,ML_TICK,reinterpret_cast<void*>(&survey)) &&
           api->Subscribe(mod,ML_FRAME,reinterpret_cast<void*>(&frame))) {
            if(installNative()){
                controllerReady=installController();
                const bool inputGate=installNativeInputGate(std::make_index_sequence<nativeInputCalls.size()>{});
                api->Log(mod,"Modal game input gate %s",inputGate?"enabled":"unavailable");
                editToggleReady=controllerReady && installEditToggle();
                const bool controlHints=installControlHints();
                const bool ghostProbe=installGhostProbe();
                api->Log(mod,"Ghost candidate probe %s",ghostProbe?"enabled":"unavailable");
                const bool saveCleanup=installSaveCleanup();
                visibilityHooks=installGroupVisibility();
                mapPreviewReady=visibilityHooks && installMapPreview();
                api->Log(mod,"0.8.1-staging5 ready. Back %s. F1 hints %s. Save cleanup %s. Group visibility %s. Map preview %s",
                         controllerReady?"enabled":"unavailable",controlHints?"enabled":"unavailable",
                         saveCleanup?"enabled":"unavailable",visibilityHooks?"enabled":"unavailable",
                         mapPreviewReady?"enabled":"unavailable");
            }
            else {
                fault=true;
                api->Log(mod,"Native grade hook unavailable. Guides disabled.");
            }
        }
    }
    return TRUE;
}



