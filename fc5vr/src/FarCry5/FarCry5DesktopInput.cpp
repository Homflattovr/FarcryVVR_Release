#include "FarCry5DesktopInput.h"
#include "FarCry5Shutdown.h"
#include "FarCry5InputFilter.h"
#include "FarCry5VodkaStyle.h"
#include "../../extern/vrframework/src/DInputHook.hpp"
#include <intrin.h>
#include <iterator>
#include <atomic>
#include <cstring>
#include <string>
#include <imgui.h>
#include <spdlog/spdlog.h>

namespace fc5::desktop {
namespace {
enum Flag : unsigned {
    Front=1, Focus=2, Render=4, Present=8, Absent=16, F11=32, Manual=64,
    Click=128, F10=256, AlwaysShow=512, PresenceSupported=1024, HoldCursor=2048
};
std::atomic<unsigned> flags{};
std::atomic<HWND> game{};
std::atomic<bool> rebase{}, owns_clip{};
std::atomic<LONG> clip_left{}, clip_right{}, clip_top{}, clip_bottom{};
std::atomic<LPARAM> held[256]{};
struct Diagnostic {
    Callers callers;
    std::atomic<unsigned> count{};
};
Diagnostic diagnostics[unsigned(Source::Count)]{};
constexpr const char* names[]{"SetCursorPos","SetPhysicalCursorPos","ClipCursor","DirectInput keyboard",
                              "DirectInput mouse","Acquire keyboard","Acquire mouse"};
static_assert(std::size(names)==unsigned(Source::Count));
std::atomic<unsigned> polls{}, packets{}, messages{}, transitions{};
static_assert(std::atomic<unsigned>::is_always_lock_free && std::atomic<HWND>::is_always_lock_free);

Inputs inputs(unsigned f) {
    return {bool(f & Front), bool(f & Focus), bool(f & Render),
        f & Absent ? Wear::Removed : f & Present ? Wear::Worn : Wear::Unknown,
        bool(f & F11), bool(f & Manual), bool(f & Click), bool(f & F10)};
}

Actions snapshot(unsigned f) {
    if (GetForegroundWindow() != game.load()) f &= ~Front;
    return decide(inputs(f));
}
}

Actions current() { return snapshot(flags.load()); }
HWND game_window() { return game.load(); }

void filtered(Source source, void* caller) {
    auto& d=diagnostics[unsigned(source)];
    d.count.fetch_add(1,std::memory_order_relaxed);
    d.callers.record(caller);
}

namespace {
void report_callers() {
    for (unsigned i=0;i<unsigned(Source::Count);++i) {
        while (auto pc=diagnostics[i].callers.next()) {
            HMODULE module{};
            char path[MAX_PATH]{};
            const char* name="unknown";
            if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                   static_cast<LPCWSTR>(pc),&module) &&
                GetModuleFileNameA(module,path,MAX_PATH)) {
                if (auto slash=std::strrchr(path,'\\')) name=slash+1;
                else name=path;
            }
            spdlog::info("[FCVVR-ENHANCED Input] blocked {} caller={}+0x{:X}",names[i],name,
                         reinterpret_cast<uintptr_t>(pc)-reinterpret_cast<uintptr_t>(module));
        }
    }
}

// Never send synthetic key-ups to the system or to the newly focused app.
void release(HWND w) {
    for (unsigned vk = 1; vk < 256; ++vk) {
        const auto bits = held[vk].exchange(0);
        if (!bits) continue;
        UINT msg = WM_KEYUP;
        switch (vk) {
        case VK_LBUTTON: msg = WM_LBUTTONUP; break;
        case VK_RBUTTON: msg = WM_RBUTTONUP; break;
        case VK_MBUTTON: msg = WM_MBUTTONUP; break;
        case VK_XBUTTON1: case VK_XBUTTON2: msg = WM_XBUTTONUP; break;
        default: if (bits & (1u << 29)) msg = WM_SYSKEYUP;
        }
        if (msg == WM_KEYUP || msg == WM_SYSKEYUP)
            PostMessageW(w, msg, vk, (bits & 0x3fff0000) | 0xc0000001u);
        else
            PostMessageW(w, msg, msg == WM_XBUTTONUP ? MAKEWPARAM(0, vk == VK_XBUTTON1 ? 1 : 2) : 0, 0);
    }
}

void change(unsigned mask, unsigned value) {
    unsigned before = flags.load(), after;
    do {
        after = (before & ~mask) | value;
        const auto a = decide(inputs(after));
        // A click belongs to one inactive period. Never carry it through VR,
        // a real removal event, a menu, or a switch to another application.
        if (a.reason != Reason::Desktop || ((before ^ after) & Absent)) after &= ~Click;
        if (before == after) return;
    } while (!flags.compare_exchange_weak(before, after));

    ++transitions;
    const auto action = decide(inputs(after), decide(inputs(before)));
    if (action.rebase_aim_delta) rebase = true;
    const auto w = game.load();
    if (w && action.release_held_keys && !keyboard()) release(w);
    // F10 owns clip restoration. Recheck on the falling edge in case it
    // restored a stale game rectangle while the headset was off.
    const bool restored = (before & F10) && !(after & F10) && !action.allow_cursor_warp;
    if (w && (action.release_cursor_clip || restored) && !(flags.load() & F10) && !current().allow_cursor_warp) {
        RECT rect{};
        const bool ours = owns_clip.exchange(false) && GetClipCursor(&rect) &&
            rect.left==clip_left && rect.right==clip_right && rect.top==clip_top && rect.bottom==clip_bottom;
        // Never clear a different foreground application's replacement clip.
        if (GetForegroundWindow()==w || ours)
            ClipCursor(nullptr);
    }
}

void* originals[3]{};
bool suppress(Source api, void* caller) {
    const auto f=flags.load();
    if ((f & F10) || snapshot(f).allow_cursor_warp) return false;
    filtered(api,caller);
    return true;
}
BOOL WINAPI set_pos(int x, int y) {
    if (suppress(Source::Position,_ReturnAddress())) return TRUE;
    return reinterpret_cast<decltype(&SetCursorPos)>(originals[0])(x,y);
}
BOOL WINAPI set_physical(int x, int y) {
    if (suppress(Source::Physical,_ReturnAddress())) return TRUE;
    return reinterpret_cast<decltype(&SetPhysicalCursorPos)>(originals[1])(x,y);
}
BOOL WINAPI clip(const RECT* rect) {
    if (rect && suppress(Source::Clip,_ReturnAddress())) return TRUE;
    auto original=reinterpret_cast<decltype(&ClipCursor)>(originals[2]);
    const auto ok=original(rect);
    if (ok && !(flags.load() & F10)) {
        owns_clip=false;
        if (rect) {
            clip_left=rect->left; clip_right=rect->right;
            clip_top=rect->top; clip_bottom=rect->bottom;
            owns_clip=true;
            const auto f=flags.load();
            if (!(f & F10) && !snapshot(f).allow_cursor_warp && owns_clip.exchange(false))
                original(nullptr);
        }
    }
    return ok;
}

// Keep game import guards as fallback and for original caller attribution
// if OFXR chains outside us. Allowed calls enter USER32 exactly once.
// Always Show Cursor is a game-only preference, never an OFXR restriction.
bool game_warp(Source api, void* pc) {
    const auto f=flags.load();
    if (!(f & HoldCursor) && ((f & F10) || (!(f & AlwaysShow) && snapshot(f).allow_cursor_warp))) return true;
    filtered(api,pc);
    return false;
}
BOOL WINAPI game_pos(int x,int y) {
    return game_warp(Source::Position,_ReturnAddress()) ? SetCursorPos(x,y) : TRUE;
}
BOOL WINAPI game_physical(int x,int y) {
    return game_warp(Source::Physical,_ReturnAddress()) ? SetPhysicalCursorPos(x,y) : TRUE;
}
BOOL WINAPI game_clip(const RECT* rect) {
    return rect && ((flags.load() & HoldCursor) || suppress(Source::Clip,_ReturnAddress())) ? TRUE : ClipCursor(rect);
}

// Only the two position exports share a signature. ClipCursor is independent.
template<class Install>
void install_positions(void* logical, void* physical, Install install) {
    const bool hooked = logical && install(logical,reinterpret_cast<void*>(&set_pos),&originals[0],names[0]);
    if (hooked && physical == logical) {
        originals[1] = originals[0];
        spdlog::info("[FCVVR-ENHANCED Input] SetPhysicalCursorPos entry={} same target as SetCursorPos - skipped duplicate",physical);
    } else if (physical) {
        install(physical,reinterpret_cast<void*>(&set_physical),&originals[1],names[1]);
    }
}
void install_cursor() {
    const auto user=GetModuleHandleW(L"user32.dll");
    auto entry=[user](unsigned i) { return reinterpret_cast<void*>(GetProcAddress(user,names[i])); };
    install_positions(entry(0),entry(1),install_input_hook);
    if (auto target=entry(2)) install_input_hook(target,reinterpret_cast<void*>(&clip),&originals[2],names[2]);
}
SHORT WINAPI async_key(int key) {
    const auto result = GetAsyncKeyState(key); // consume stale pressed-since bit too
    if (!keyboard()) { ++polls; return 0; }
    return result;
}
SHORT WINAPI key_state(int key) {
    if (!keyboard()) { ++polls; return 0; }
    return GetKeyState(key);
}
BOOL WINAPI key_array(PBYTE keys) {
    const BOOL ok = GetKeyboardState(keys);
    if (ok && keys && !keyboard()) { ++polls; std::memset(keys, 0, 256); }
    return ok;
}

void neutralize(RAWINPUT* raw, size_t bytes) {
    if (bytes < sizeof(RAWINPUTHEADER) || raw->header.dwSize > bytes) return;
    if (raw->header.dwType == RIM_TYPEKEYBOARD && raw->header.dwSize >= offsetof(RAWINPUT,data)+sizeof(RAWKEYBOARD)) {
        auto& k = raw->data.keyboard;
        if (k.Flags & RI_KEY_BREAK) return;
        k.Flags |= RI_KEY_BREAK;
        k.Message = k.Message == WM_SYSKEYDOWN ? WM_SYSKEYUP : WM_KEYUP;
    } else if (raw->header.dwType == RIM_TYPEMOUSE && raw->header.dwSize >= offsetof(RAWINPUT,data)+sizeof(RAWMOUSE)) {
        auto& m = raw->data.mouse;
        const USHORT up = m.usButtonFlags & (RI_MOUSE_LEFT_BUTTON_UP | RI_MOUSE_RIGHT_BUTTON_UP |
            RI_MOUSE_MIDDLE_BUTTON_UP | RI_MOUSE_BUTTON_4_UP | RI_MOUSE_BUTTON_5_UP);
        m = {};
        m.usButtonFlags = up;
    } else return; // HID, including controllers
    ++packets;
}

UINT WINAPI raw_data(HRAWINPUT handle, UINT cmd, LPVOID data, PUINT size, UINT header) {
    const auto n = GetRawInputData(handle,cmd,data,size,header);
    if (data && cmd == RID_INPUT && n != UINT(-1) && !current().allow_raw_input)
        neutralize(static_cast<RAWINPUT*>(data), n);
    return n;
}
UINT WINAPI raw_buffer(PRAWINPUT raw, PUINT size, UINT header) {
    size_t left = raw && size ? *size : 0;
    const auto n = GetRawInputBuffer(raw,size,header);
    if (n != UINT(-1) && raw && !current().allow_raw_input) {
        for (UINT i=0; i<n && left >= sizeof(RAWINPUTHEADER); ++i) {
            const size_t bytes = raw->header.dwSize;
            if (bytes < sizeof(RAWINPUTHEADER) || bytes > left) break;
            neutralize(raw,bytes);
            const size_t step = (bytes + 7) & ~size_t(7);
            if (step > left) break;
            left -= step;
            raw = reinterpret_cast<RAWINPUT*>(reinterpret_cast<BYTE*>(raw) + step);
        }
    }
    return n;
}

// Never overwrite an already redirected game import.
void install(HMODULE image, const char* name) {
    if (!image) return;
    const auto base = reinterpret_cast<BYTE*>(image);
    const auto nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    const auto directory = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!directory.VirtualAddress) return;
    struct Entry { const char* name; FARPROC original, replacement; };
    const auto user = GetModuleHandleW(L"user32.dll");
    #define ROUTE(api, fn) {#api, GetProcAddress(user, #api), reinterpret_cast<FARPROC>(&fn)}
    const Entry table[] = {
        ROUTE(SetCursorPos,game_pos), ROUTE(SetPhysicalCursorPos,game_physical), ROUTE(ClipCursor,game_clip),
        ROUTE(GetAsyncKeyState,async_key), ROUTE(GetKeyState,key_state), ROUTE(GetKeyboardState,key_array),
        ROUTE(GetRawInputData,raw_data), ROUTE(GetRawInputBuffer,raw_buffer)
    };
    #undef ROUTE
    std::string installed;
    for (auto d = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + directory.VirtualAddress); d->Name; ++d) {
        for (auto slot = reinterpret_cast<FARPROC*>(base + d->FirstThunk); *slot; ++slot) {
            for (const auto& entry : table) {
                if (*slot != entry.original) continue;
                DWORD old{}, unused{};
                if (!VirtualProtect(slot,sizeof(*slot),PAGE_READWRITE,&old)) continue;
                auto prev = InterlockedCompareExchangePointer(reinterpret_cast<void* volatile*>(slot),
                    reinterpret_cast<void*>(entry.replacement),reinterpret_cast<void*>(entry.original));
                VirtualProtect(slot,sizeof(*slot),old,&unused);
                if (prev == reinterpret_cast<void*>(entry.original)) installed += std::string(" ") + entry.name;
                break;
            }
        }
    }
    spdlog::info("[FCVVR-ENHANCED Input] {} imports:{}", name, installed.empty() ? " none" : installed);
}
}

void xr_reset(bool supported) {
    change(PresenceSupported|Present|Absent|Focus|Render|Click, supported ? PresenceSupported : 0);
    spdlog::info("[FCVVR-ENHANCED Input] system user presence supported={}", supported);
}
void xr_presence(bool present) {
    if (flags.load() & PresenceSupported) change(Present|Absent, present ? Present : Absent);
}
void xr_focus(bool focused) { change(Focus, focused ? Focus : 0); }
void xr_render(bool rendering) { change(Render, rendering ? Render : 0); }
bool xr_active() {
    // Menu ownership and the desktop foreground do not change XR session status.
    const auto i=inputs(flags.load());
    return i.xr_focused && i.should_render && i.headset_worn!=Wear::Removed;
}
bool manual_release() { return (flags.load() & Manual) != 0; }
bool keyboard() { return current().allow_game_keyboard; }
bool mouse_aim() { return current().allow_vr_mouse_aim; }
bool take_rebase() { return rebase.exchange(false); }

void frame(HWND w, bool menu, bool ofxr_menu, bool always_show, bool hold_cursor) {
    if (!w) return;
    static HMODULE pinned{};
    if (!pinned && !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                                       reinterpret_cast<LPCWSTR>(&frame),&pinned)) return;
    const auto old = game.exchange(w);
    change(Front|F11|F10|AlwaysShow|HoldCursor, (hold_cursor ? HoldCursor : 0) | (GetForegroundWindow() == w ? Front : 0) |
        (menu ? F11 : 0) | (ofxr_menu ? F10 : 0) | (always_show ? AlwaysShow : 0));
    if (!old) {
        install_cursor();
        install(GetModuleHandleW(nullptr), "FarCry5.exe");
        if (!ofxr_menu && GetForegroundWindow()==w && !current().allow_cursor_warp) ClipCursor(nullptr);
    }
    static bool engine_installed{};
    static ULONGLONG retry_engine{}, next{}, report{};
    const auto now = GetTickCount64();
    static bool discovered{};
    static ULONGLONG retry_input{};
    if (!discovered && now>=retry_input) {
        retry_input=now+500;
        HMODULE module{};
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN,L"dinput8.dll",&module)) {
            discover_dinput(module);
            discovered=true;
        }
    }
    if (!engine_installed && now >= retry_engine) {
        retry_engine = now + 250;
        if (const auto engine = GetModuleHandleW(L"FC_m64.dll")) {
            install(engine, "FC_m64.dll");
            engine_installed = true;
        }
    }
    if (now < next || (!transitions.load() && now < report)) return;
    const auto f = flags.load();
    report_callers();
    const auto take=[](Source api) { return diagnostics[unsigned(api)].count.exchange(0); };
    const auto i = inputs(f);
    spdlog::info("[FCVVR-ENHANCED Input] {} changes={} front={} xrFocus={} render={} wear={} F11={} F10={} blocked warp={} clip={} polls={} raw={} messages={} dinput_kb={} dinput_ms={} acquire_kb={} acquire_ms={}",
        label(decide(i).reason), transitions.exchange(0), i.window_focused, i.xr_focused, i.should_render,
        f & Absent ? "Removed" : f & Present ? "Worn" : "Unknown", menu, ofxr_menu,
        take(Source::Position)+take(Source::Physical), take(Source::Clip), polls.exchange(0), packets.exchange(0),
        messages.exchange(0), take(Source::Keyboard), take(Source::Mouse),
        take(Source::AcquireKeyboard), take(Source::AcquireMouse));
    next = now + 250;
    report = now + 10000;
}

// Pass raw releases even if the framework would otherwise consume them.
// Reading the message here also covers unbuffered users that resolve the
// raw API dynamically instead of going through an ordinary import.
Route message(HWND w, UINT msg, WPARAM key, LPARAM param, bool menu) {
    if (fc5::shutdown::passthrough(msg, key)) return Route::Pass;
    if (!w || w != game.load()) return Route::Pass;
    const bool lost = msg == WM_KILLFOCUS || (msg == WM_ACTIVATEAPP && !key) ||
        (msg == WM_ACTIVATE && LOWORD(key) == WA_INACTIVE);
    if (lost) change(Front|Click,0);
    else if (msg == WM_SETFOCUS || msg == WM_ACTIVATE || msg == WM_ACTIVATEAPP)
        change(Front, GetForegroundWindow()==w ? Front : 0);
    if (menu != bool(flags.load() & F11)) change(F11, menu ? F11 : 0);

    unsigned vk{};
    bool up = false, click = false;
    switch (msg) {
    case WM_INPUT: {
        if (keyboard()) return Route::Pass;
        RAWINPUT raw{};
        UINT bytes=sizeof(raw);
        if (GetRawInputData(reinterpret_cast<HRAWINPUT>(param),RID_INPUT,&raw,&bytes,sizeof(RAWINPUTHEADER))==UINT(-1))
            return Route::Pass; // variable-length HID
        if (raw.header.dwType==RIM_TYPEHID) return Route::Release;
        if (raw.header.dwType==RIM_TYPEKEYBOARD && (raw.data.keyboard.Flags & RI_KEY_BREAK)) return Route::Release;
        if (raw.header.dwType==RIM_TYPEMOUSE) {
            const auto& m=raw.data.mouse;
            if (m.usButtonFlags & (RI_MOUSE_LEFT_BUTTON_UP|RI_MOUSE_RIGHT_BUTTON_UP|RI_MOUSE_MIDDLE_BUTTON_UP|
                                   RI_MOUSE_BUTTON_4_UP|RI_MOUSE_BUTTON_5_UP)) return Route::Release;
            // RIDEV_NOLEGACY can suppress WM_LBUTTONDOWN. Require the actual
            // pointer over this game's window before treating raw down as intent.
            POINT pt{};
            if ((m.usButtonFlags & (RI_MOUSE_LEFT_BUTTON_DOWN|RI_MOUSE_RIGHT_BUTTON_DOWN)) &&
                m.ulExtraInformation!=synthetic_mouse && GetForegroundWindow()==w &&
                GetCursorPos(&pt)) {
                const auto hit=WindowFromPoint(pt);
                if (hit==w || IsChild(w,hit)) {
                    change(Front|Click, Front|Click);
                    if (keyboard()) return Route::Pass;
                }
            }
        }
        ++packets;
        return Route::Block;
    }
    case WM_KEYUP: case WM_SYSKEYUP: up = true; [[fallthrough]];
    case WM_KEYDOWN: case WM_SYSKEYDOWN: if (key < 256) vk = unsigned(key); break;
    case WM_LBUTTONUP: up = true; [[fallthrough]];
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: vk = VK_LBUTTON; click = !up; break;
    case WM_RBUTTONUP: up = true; [[fallthrough]];
    case WM_RBUTTONDOWN: case WM_RBUTTONDBLCLK: vk = VK_RBUTTON; click = !up; break;
    case WM_MBUTTONUP: up = true; [[fallthrough]];
    case WM_MBUTTONDOWN: case WM_MBUTTONDBLCLK: vk = VK_MBUTTON; break;
    case WM_XBUTTONUP: up = true; [[fallthrough]];
    case WM_XBUTTONDOWN: case WM_XBUTTONDBLCLK: vk = HIWORD(key)==XBUTTON1 ? VK_XBUTTON1 : VK_XBUTTON2; break;
    case WM_CHAR: case WM_SYSCHAR: case WM_DEADCHAR: case WM_SYSDEADCHAR: case WM_UNICHAR:
    case WM_MOUSEMOVE: case WM_MOUSEWHEEL: case WM_MOUSEHWHEEL: break;
    default: return Route::Pass;
    }
    if (up) { if (vk) held[vk] = 0; return Route::Release; }
    if (click && GetForegroundWindow()==w && GetMessageExtraInfo()!=synthetic_mouse)
        change(Front|Click, Front|Click);
    if (!keyboard()) { ++messages; return Route::Block; }
    if (vk) {
        held[vk] = param | 1;
        if (!keyboard()) { held[vk] = 0; return Route::Block; }
    }
    return Route::Pass;
}

void draw_controls() {
    bool manual=(flags.load() & Manual)!=0;
    if (vodka::toggle("Release desktop input##fcvvr_enh_release",&manual,262))
        change(Manual,manual ? Manual : 0);
    const auto reason=current().reason;
    vodka::pill(label(reason),reason==Reason::VR ? vodka::success : vodka::accent);
    const auto after=snapshot(flags.load() & ~F11);
    if (ImGui::BeginItemTooltip()) {
        ImGui::PushFont(nullptr,26);
        ImGui::TextColored(vodka::secondary,"After F11 closes: %s. Click the game for desktop play with XR off.",label(after.reason));
        ImGui::PopFont();
        ImGui::EndTooltip();
    }
}
}
