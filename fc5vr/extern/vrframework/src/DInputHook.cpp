#include "DInputHook.hpp"
#include <initguid.h>
#include "FarCry5InputFilter.h"
#include "FarCry5DesktopInput.h"
#include <MinHook.h>
#include <intrin.h>
#include <initializer_list>
#include <spdlog/spdlog.h>

namespace fc5::desktop {
bool install_input_hook(void* target, void* replacement, void** trampoline, const char* name) {
    // Capture the current entry (including a pre-existing OFXR jump) before
    // publishing the detour. Never call back through the patched export.
    // These are process hooks: removing one under a later layer would leave
    // its trampoline dangling. No unhook or thread suspension in DllMain.
    const auto init = MH_Initialize();
    if (init != MH_OK && init != MH_ERROR_ALREADY_INITIALIZED) return false;
    auto result = MH_CreateHook(target,replacement,trampoline);
    if (result == MH_OK) result = MH_EnableHook(target);
    spdlog::info("[FCVVR-ENHANCED Input] {} entry={} hook={}",name,target,MH_StatusToString(result));
    return result == MH_OK;
}

namespace {
// A and W may share code, and mouse/keyboard implementations can also
// share individual methods with controllers. Identify the live receiver,
// never infer its type from a byte count or retain a borrowed COM pointer.
Device identify(void* self) {
    using Info = HRESULT (STDMETHODCALLTYPE*)(void*,void*);
    auto info = reinterpret_cast<Info>((*static_cast<void***>(self))[15]);
    DIDEVICEINSTANCEW wide{};
    wide.dwSize = sizeof(wide);
    if (SUCCEEDED(info(self,&wide))) return classify(wide.dwDevType);
    DIDEVICEINSTANCEA ansi{};
    ansi.dwSize = sizeof(ansi);
    return SUCCEEDED(info(self,&ansi)) ? classify(ansi.dwDevType) : Device::Other;
}

void release_device(void* self) {
    using Unacquire = HRESULT (STDMETHODCALLTYPE*)(void*);
    reinterpret_cast<Unacquire>((*static_cast<void***>(self))[8])(self);
}

Source source(Device d) { return d == Device::Keyboard ? Source::Keyboard : Source::Mouse; }

enum Method { Acquire, State, Data, Cooperative, Methods };
struct Entry { void* target; void* original; };
Entry entries[Methods][4]{};

template<unsigned N>
HRESULT WINAPI acquire(void* self) {
    const auto a=current();
    const auto kind=a.allow_game_keyboard ? Device::Other : identify(self);
    if (blocked(kind,a)) {
        filtered(kind==Device::Keyboard ? Source::AcquireKeyboard : Source::AcquireMouse,_ReturnAddress());
        // This may already be acquired from before hook installation.
        release_device(self);
        return DIERR_OTHERAPPHASPRIO;
    }
    return reinterpret_cast<decltype(&acquire<N>)>(entries[Acquire][N].original)(self);
}

template<unsigned N>
HRESULT WINAPI cooperative(void* self, HWND window, DWORD mode) {
    // Keep the game's exclusive/nonexclusive choice for focused VR. Move
    // background devices to foreground lifetime so Windows also revokes
    // capture on real focus loss, independent of keeprunning.
    if ((mode & DISCL_BACKGROUND) && identify(self)!=Device::Other) {
        // A background request may have supplied no window at all.
        if (!window) window=game_window();
        mode=(mode & ~DISCL_BACKGROUND) | DISCL_FOREGROUND;
    }
    return reinterpret_cast<decltype(&cooperative<N>)>(entries[Cooperative][N].original)(self,window,mode);
}

template<unsigned N>
HRESULT WINAPI state(void* self, DWORD bytes, void* buffer) {
    const auto result=reinterpret_cast<decltype(&state<N>)>(entries[State][N].original)(self,bytes,buffer);
    if (SUCCEEDED(result) && buffer) {
        const auto a=current();
        if (!a.allow_game_keyboard) {
            const auto kind=identify(self);
            if (filter_state(kind,a,bytes,buffer)) {
                filtered(source(kind),_ReturnAddress());
                // Release existing exclusive capture even if SetCooperativeLevel
                // preceded our install. The next normal Acquire restores it.
                release_device(self);
            }
        }
    }
    return result;
}

template<unsigned N>
HRESULT WINAPI data(void* self, DWORD stride, DIDEVICEOBJECTDATA* buffer, DWORD* count, DWORD flags) {
    const auto capacity=count ? *count : 0;
    const auto result=reinterpret_cast<decltype(&data<N>)>(entries[Data][N].original)(self,stride,buffer,count,flags);
    if (SUCCEEDED(result) && count && buffer) {
        const auto a=current();
        if (!a.allow_game_keyboard) {
            const auto kind=identify(self);
            if (filter_data(kind,a,stride,buffer,*count,capacity)) filtered(source(kind),_ReturnAddress());
            // Never flush a peek, a size query or a partially drained queue.
            if (result==DI_OK && !(flags & DIGDD_PEEK) && *count < capacity && blocked(kind,a)) release_device(self);
        }
    }
    return result;
}

void attach(void** table) {
    constexpr int slots[]{7,9,10,13};
    constexpr const char* names[]{"Acquire","GetDeviceState","GetDeviceData","SetCooperativeLevel"};
    #define DETOURS(fn) {reinterpret_cast<void*>(&fn<0>),reinterpret_cast<void*>(&fn<1>), \
                         reinterpret_cast<void*>(&fn<2>),reinterpret_cast<void*>(&fn<3>)}
    static void* const hooks[Methods][4]{DETOURS(acquire),DETOURS(state),DETOURS(data),DETOURS(cooperative)};
    #undef DETOURS
    for (unsigned m=0;m<Methods;++m) {
        void* target=table[slots[m]];
        for (unsigned n=0;n<4;++n) {
            auto& e=entries[m][n];
            if (e.target==target) break;
            if (e.target) continue;
            e.target=target;
            install_input_hook(target,hooks[m][n],&e.original,names[m]);
            break;
        }
    }
}

using Factory = HRESULT (WINAPI*)(HINSTANCE,DWORD,REFIID,void**,IUnknown*);
template<class Interface, class Peripheral>
void probe(Factory factory, REFIID iid, const char* variant) {
    Interface* input{};
    if (FAILED(factory(GetModuleHandleW(nullptr),DIRECTINPUT_VERSION,iid,
                       reinterpret_cast<void**>(&input),nullptr))) {
        spdlog::warn("[FCVVR-ENHANCED Input] DirectInput8Create {} failed",variant);
        return;
    }
    for (auto id : {&GUID_SysKeyboard,&GUID_SysMouse}) {
        Peripheral* device{};
        if (SUCCEEDED(input->CreateDevice(*id,&device,nullptr))) {
            attach(*reinterpret_cast<void***>(device));
            device->Release();
        } else spdlog::warn("[FCVVR-ENHANCED Input] {} device probe failed",variant);
    }
    input->Release();
}
}

// Discover the actual shared methods rather than intercepting only future
// factory calls. This covers devices created before the first XR frame.
void discover_dinput(HMODULE module) {
    auto factory=reinterpret_cast<Factory>(GetProcAddress(module,"DirectInput8Create"));
    HMODULE pinned{};
    if (!factory || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                                        reinterpret_cast<LPCWSTR>(factory),&pinned)) return;
    probe<IDirectInput8A,IDirectInputDevice8A>(factory,IID_IDirectInput8A,"ANSI");
    probe<IDirectInput8W,IDirectInputDevice8W>(factory,IID_IDirectInput8W,"Unicode");
}
}
