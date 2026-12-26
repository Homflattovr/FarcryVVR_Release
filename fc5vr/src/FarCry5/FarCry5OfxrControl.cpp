#include "FarCry5OfxrControl.h"
#include "FarCry5DesktopInput.h"
#include "FarCry5VodkaStyle.h"
#include <ShlObj.h>
#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cwctype>
#include <filesystem>
#include <memory>
#include <string_view>
#include <spdlog/spdlog.h>

namespace fc5::ofxr {
namespace {
namespace fs = std::filesystem;
using u64 = std::uint64_t;
using u32 = std::uint32_t;

// v681 d7fcca72, autonomous_control.cpp Shared, autonomous_control.hpp,
// interface_metrics.hpp. Partial MSVC x64 view. Unused ranges are opaque,
// never copied back. Do not use the embedded V2 export for autonomous edits.
struct ChannelData {
    u32 magic, abi, bytes;
    char reserved0[4];
    bool enabled;
    char settings0[147];
    int position;
    char settings1[240];
    u64 revision;
    u32 pid;
    int pacing;
    bool steam;
    char reserved1[7];
    u64 heartbeat, applied;
    u32 sessions, ready, pending, errors;
    char runtime0[32];
    u32 provider_error, overlay_limits;
    u64 updated;
    float output, game, generated;
    char timings[28];
    bool valid, generating;
    char sources[26];
    u32 output_source;
    char runtime1[48];
    u32 generation_state;
    char runtime2[1390];
    bool vdxr;
    char runtime3[21];
    u32 benchmark_phase;
    char benchmark[1356];
    wchar_t file[32768];
    u64 visible_until[3];
    char remainder[464];
};
static_assert(sizeof(ChannelData)==69432 && offsetof(ChannelData,enabled)==16 &&
    offsetof(ChannelData,position)==164 && offsetof(ChannelData,revision)==408 &&
    offsetof(ChannelData,pid)==416 && offsetof(ChannelData,steam)==424 &&
    offsetof(ChannelData,heartbeat)==432 && offsetof(ChannelData,applied)==440 &&
    offsetof(ChannelData,sessions)==448 && offsetof(ChannelData,provider_error)==496 &&
    offsetof(ChannelData,updated)==504 && offsetof(ChannelData,output)==512 &&
    offsetof(ChannelData,valid)==552 && offsetof(ChannelData,output_source)==580 &&
    offsetof(ChannelData,generation_state)==632 && offsetof(ChannelData,vdxr)==2026 &&
    offsetof(ChannelData,benchmark_phase)==2048 && offsetof(ChannelData,file)==3408 &&
    offsetof(ChannelData,visible_until)==68944);
static_assert(std::atomic_ref<u64>::is_always_lock_free &&
    offsetof(ChannelData,visible_until) % std::atomic_ref<u64>::required_alignment == 0);

struct Paths {
    fs::path profile;
    Paths() {
        fs::path directory;
        wchar_t buf[32768]{};
        auto n = GetEnvironmentVariableW(L"OFXR_BRIDGE_PROFILE_DIR",buf,32768);
        if (n && n<32768 && fs::path(buf).is_absolute()) directory = buf;
        else {
            PWSTR local{};
            if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&local))) return;
            directory = fs::path(local)/L"ofxr-bridge";
            CoTaskMemFree(local);
        }
        n = GetModuleFileNameW(nullptr,buf,32768);
        if (n && n<32768) profile = directory/L"Profiles"/(fs::path(buf).filename().wstring()+L".ini");
    }
};
std::wstring channel_name(const fs::path& path) {
    u64 hash = 14695981039346659037ULL;
    for (wchar_t c : path.native()) { hash ^= std::towlower(c); hash *= 1099511628211ULL; }
    return L"Local\\OFXRBridgeV667-" + std::to_wstring(hash);
}

struct Channel {
    HANDLE mutex{}, mapping{};
    ChannelData* data{};
    Channel() = default;
    Channel(const Channel&) = delete;
    ~Channel() { close(); }
    void close() {
        if (data) UnmapViewOfFile(data);
        if (mapping) CloseHandle(mapping);
        if (mutex) CloseHandle(mutex);
        data = nullptr; mapping = mutex = nullptr;
    }
    bool open(const fs::path& path) {
        close();
        const auto prefix = channel_name(path);
        mutex = OpenMutexW(SYNCHRONIZE|MUTEX_MODIFY_STATE,FALSE,(prefix+L"-mutex").c_str());
        if (!mutex) return false;
        mapping = OpenFileMappingW(FILE_MAP_READ|FILE_MAP_WRITE,FALSE,(prefix+L"-control").c_str());
        if (!mapping) return false;
        data = static_cast<ChannelData*>(MapViewOfFile(mapping,FILE_MAP_READ|FILE_MAP_WRITE,0,0,sizeof(ChannelData)));
        return data != nullptr;
    }
    bool valid(const fs::path& path) const {
        return data && data->magic==0x41465952 && data->abi==68101 && data->bytes==sizeof(ChannelData) &&
            path.native().size()<32768 && std::wmemcmp(data->file,path.c_str(),path.native().size()+1)==0;
    }
};
struct Lock {
    HANDLE mutex;
    DWORD result;
    explicit Lock(const Channel& c) : mutex(c.mutex), result(WaitForSingleObject(mutex,0)) {}
    ~Lock() { if (result==WAIT_OBJECT_0 || result==WAIT_ABANDONED) ReleaseMutex(mutex); }
    bool acquired() const { return result==WAIT_OBJECT_0; }
};
bool live(const ChannelData& d, u64 now) {
    return d.pid==GetCurrentProcessId() && d.sessions && d.heartbeat &&
        now>=d.heartbeat && now-d.heartbeat<5000;
}

enum class Edit { Generation, Hud };
bool publish(ChannelData& d, Edit edit, bool value) {
    if (edit==Edit::Generation) {
        if (d.enabled==value) return false;
        d.enabled=value;
    } else {
        if (d.position==overlay(value).position) return false;
        d.position=overlay(value).position;
    }
    ++d.revision;
    return true;
}

// v681 seeds new game profiles from global defaults once. The running layer
// consumes both settings from the bound game's revision.
bool request_changes(const Paths& paths, Edit edit, bool value) noexcept {
    try {
        Channel profile;
        if (!profile.open(paths.profile)) return false;
        Lock guard(profile);
        if (!guard.acquired() || !profile.valid(paths.profile)) return false;
        auto& d=*profile.data;
        if (!live(d,GetTickCount64()) || d.benchmark_phase==1 || d.benchmark_phase==2) return false;
        const auto file=paths.profile.c_str();
        const auto text=value ? L"1" : L"0";
        if (edit==Edit::Generation) {
            if (!WritePrivateProfileStringW(L"ofxr",L"enabled",text,file)) return false;
        } else {
            wchar_t old[64]{};
            if (GetPrivateProfileStringW(L"ofxr",L"overlay_position",L"",old,64,file)>=63 ||
                !WritePrivateProfileStringW(L"ofxr",L"overlay_position",overlay(value).numeric,file)) return false;
            if (!WritePrivateProfileStringW(L"fcvvr_enh",L"performance_hud",text,file)) {
                WritePrivateProfileStringW(L"ofxr",L"overlay_position",*old ? old : nullptr,file);
                return false;
            }
        }
        publish(d,edit,value);
        return true;
    } catch (...) { return false; }
}

std::atomic<Runtime> detected{};
std::atomic<float> panel_hz{};
std::atomic<unsigned> frames{};
// update(), draw_controls() and draw_hud() run on VVR's D3D thread.
OfxrControlSnapshot state;
Channel bridge;
enum class Request { Idle, Pending, Succeeded, Failed };
std::atomic<Request> request{Request::Idle};
bool failed{}, hud{}, initialized{}, conflict{};
Acknowledgement ack;
const Paths& paths() { static const Paths p; return p; }

// No wait during DLL detach. Own the arguments and hold a DLL reference
// until the pool has returned from our code, including on explicit unload.
struct WriteJob { Paths paths; Edit edit; bool value; HMODULE module{}; };
void CALLBACK write_settings(PTP_CALLBACK_INSTANCE instance, void* context) noexcept {
    std::unique_ptr<WriteJob> job(static_cast<WriteJob*>(context));
    FreeLibraryWhenCallbackReturns(instance,job->module);
    request=request_changes(job->paths,job->edit,job->value) ? Request::Succeeded : Request::Failed;
}

void submit(Edit edit, bool value) {
    if (request!=Request::Idle) return;
    try {
        auto job=new WriteJob{paths(),edit,value};
        request=Request::Pending;
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                                reinterpret_cast<LPCWSTR>(&write_settings),&job->module) ||
            !TrySubmitThreadpoolCallback(write_settings,job,nullptr)) {
            if (job->module) FreeLibrary(job->module);
            delete job;
            request=Request::Idle;
            failed=true;
            return;
        }
        failed=false;
        if (edit==Edit::Hud) hud=value;
        else ack={};
    } catch (...) { failed=true; }
}

void poll(u64 now, bool menu) {
    static u64 last_read{}, retry{};
    if (!GetModuleHandleW(L"XR_APILAYER_XRFrameBridge_diagnostic.dll")) {
        if (bridge.mutex) bridge.close();
        state={};
        return;
    }
    state.loaded=true;
    const auto& p=paths();
    if (p.profile.empty()) { state.error=true; return; }
    if (!bridge.data) {
        if (now<retry) return;
        retry=now+1000;
        if (!bridge.open(p.profile)) { state.error=bridge.mapping!=nullptr; return; }
    }
    Lock guard(bridge);
    if (!guard.acquired()) {
        if (now-last_read>=2000) { state={}; state.loaded=true; }
        return;
    }
    last_read=now;
    state={};
    state.loaded=true;
    if (!bridge.valid(p.profile)) { state.error=true; return; }
    auto& d=*bridge.data;
    state.connected=live(d,now);
    if (!state.connected) return;
    if (!initialized) {
        // Position 6 is also the upstream default. Opt in only on a user click.
        hud=GetPrivateProfileIntW(L"fcvvr_enh",L"performance_hud",0,p.profile.c_str())!=0;
        initialized=true;
    }
    if (d.position!=6 && request==Request::Idle) hud=false;
    state.enabled=d.enabled;
    state.revision=d.revision;
    state.applied=d.applied;
    state.pending=d.pending!=0;
    state.ready=d.ready!=0 && d.generation_state==1; // GenerationState::ready
    state.error=d.errors || d.provider_error;
    state.runtime=d.vdxr ? Runtime::VDXR : d.steam ? Runtime::SteamVR : Runtime::Unknown;
    conflict=d.benchmark_phase==1 || d.benchmark_phase==2;
    if (menu || hud) {
        // Desktop lease requests measurement only. Never claim F10's headset lease.
        auto lease=std::atomic_ref<u64>(d.visible_until[0]);
        if (lease.load(std::memory_order_acquire)<now+500) lease.store(now+1000,std::memory_order_release);
    }
    if (d.updated && now>=d.updated && now-d.updated<2000) {
        if (d.valid) {
            state.generated=d.generated;
            state.generating=d.generating && d.generated>0;
        }
        if (d.output_source && d.output>0) state.output=d.output;
    }
}
}

void runtime_name(const char* name) {
    const std::string_view n{name};
    detected=n.find("VirtualDesktop")!=n.npos || n.find("Virtual Desktop")!=n.npos || n.find("VDXR")!=n.npos
        ? Runtime::VDXR : n.find("SteamVR")!=n.npos ? Runtime::SteamVR : Runtime::Unknown;
}
void refresh_rate(float hz) { panel_hz=hz; }
void game_frame() { frames.fetch_add(1,std::memory_order_relaxed); }

bool update(bool menu) {
    const auto now=GetTickCount64();
    static u64 start=now;
    static float real=-1;
    if (now-start>=1000) {
        const auto count=frames.exchange(0);
        real=count && now-start<2500 ? count*1000.f/float(now-start) : -1;
        start=now;
    }
    const auto result=request.load();
    if (result==Request::Succeeded || result==Request::Failed) {
        request=Request::Idle;
        failed=result==Request::Failed;
        if (failed) {
            initialized=false;
            spdlog::warn("[FCVVR-ENHANCED OFXR] Settings write refused or busy. Check the bridge/profile and retry.");
        }
    }
    try { poll(now,menu); }
    catch (...) { state={}; state.loaded=state.error=true; }
    state.real=real;
    state.hz=panel_hz.load();
    if (state.runtime==Runtime::Unknown) state.runtime=detected.load();
    // Header and PID were checked under the mutex. The leases themselves
    // are independent atomic fields and can be sampled through contention.
    return state.connected && bridge.data &&
        std::atomic_ref<u64>(bridge.data->visible_until[1]).load(std::memory_order_acquire)>now;
}

namespace {
const char* badge(Status st) {
    switch (st) {
    case Status::Applied: return "APPLIED";
    case Status::Disabled: return "DISABLED";
    case Status::Starting: return "STARTING";
    case Status::Missing: return "MISSING";
    default: return "ERROR";
    }
}
ImVec4 tone(Status st) {
    if (st==Status::Applied) return vodka::success;
    if (st==Status::Error) return vodka::danger;
    return st==Status::Starting ? vodka::warning : vodka::secondary;
}
void measurements(bool floating) {
    const auto st=status(state);
    const auto real=number(state.real)+"  ("+number(state.real>0 ? 1000.f/state.real : -1.f)+" ms)";
    const char* labels[]{"Real FPS","Generated FPS","Output FPS","Headset Hz"};
    const std::string values[]{real,number(state.generated),number(state.output),number(state.hz>0 ? state.hz : -1.f)};
    if (floating) {
        ImGui::TextColored(vodka::secondary,"PERFORMANCE");
        ImGui::SameLine(0,32);
        ImGui::TextColored(tone(st),"OFXR  %s",badge(st));
        ImGui::Separator();
    }
    const int columns=floating || ImGui::GetContentRegionAvail().x<1440 ? 2 : 4;
    if (ImGui::BeginTable("##metrics",columns,ImGuiTableFlags_SizingStretchSame)) {
        for (int i=0;i<4;++i) {
            ImGui::TableNextColumn();
            ImGui::PushFont(nullptr,30);
            ImGui::TextColored(vodka::secondary,"%s",labels[i]);
            ImGui::PopFont();
            ImGui::TextColored(i==0 ? vodka::accent : vodka::primary,"%s",values[i].c_str());
        }
        ImGui::EndTable();
    }
}
}

void draw_header(bool vr) {
    const auto st=status(state);
    vodka::begin_shell({vr,badge(st),tone(st),state.real});
}

void draw_controls() {
    const auto st=status(state);
    bool enabled=state.enabled;
    const bool waiting=request!=Request::Idle;
    ImGui::BeginDisabled(waiting || !state.connected || conflict);
    if (vodka::toggle("Frame Generation (OFXR)##fcvvr_enh_generation",&enabled,194))
        submit(Edit::Generation,enabled);
    ImGui::EndDisabled();
    vodka::pill(badge(st),tone(st));
    if (failed) ImGui::TextColored(vodka::danger,"OFXR change failed. Check the bridge or retry.");
    if (conflict && state.connected) ImGui::TextDisabled("Finish the OFXR benchmark before changing settings.");
    bool visible=hud;
    ImGui::BeginDisabled(waiting || (state.connected && conflict));
    if (vodka::toggle("Performance HUD##fcvvr_enh_hud",&visible)) {
        if (state.connected) submit(Edit::Hud,visible);
        else hud=visible; // Standalone measurements for this run, no IPC.
    }
    ImGui::EndDisabled();
    desktop::draw_controls();
    if ((enabled || state.enabled || hud) &&
        vodka::begin_drawer("##generation","Frame generation & HUD details",false)) {
        if (enabled || state.enabled) {
            bool understood=ack.acknowledged(state.runtime);
            vodka::banner(warning(state.runtime),understood);
            if (vodka::toggle("I understand##fcvvr_enh_ack",&understood)) ack={state.runtime,understood};
        }
        if (hud) measurements(false);
        vodka::end_drawer();
    }
}

bool draw_hud() {
    if (!hud) return false;
    const auto size=ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos({size.x*.5f,size.y*.12f},ImGuiCond_Always,{.5f,0});
    vodka::push();
    ImGui::PushFont(nullptr,32);
    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding,{6,4});
    ImGui::SetNextWindowSize({std::min(size.x, 780.f),0},ImGuiCond_Always);
    if (ImGui::Begin("##fcvvr_enh_hud_window",nullptr,ImGuiWindowFlags_NoDecoration |
        ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoFocusOnAppearing)) {
        vodka::hairline(3);
        measurements(true);
    }
    ImGui::End();
    ImGui::PopStyleVar();
    ImGui::PopFont();
    vodka::pop();
    return true;
}
}
