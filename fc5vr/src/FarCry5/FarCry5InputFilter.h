#pragma once
#include "FarCry5DesktopInputPolicy.h"
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <Windows.h>
#ifndef DIRECTINPUT_VERSION
#define DIRECTINPUT_VERSION 0x0800
#endif
#include <dinput.h>

namespace fc5::desktop {
enum class Device { Other, Keyboard, Mouse };

constexpr Device classify(DWORD type) {
    switch (GET_DIDEVICE_TYPE(type)) {
    case DI8DEVTYPE_KEYBOARD: return Device::Keyboard;
    case DI8DEVTYPE_MOUSE: return Device::Mouse;
    default: return Device::Other;
    }
}

constexpr bool blocked(Device kind, Actions a) {
    return kind == Device::Keyboard ? !a.allow_game_keyboard :
           kind == Device::Mouse && !a.allow_vr_mouse_aim && a.reason != Reason::Desktop;
}

inline bool filter_state(Device kind, Actions a, DWORD bytes, void* data) {
    if (!data || !blocked(kind,a)) return false;
    if (kind == Device::Keyboard ? bytes != 256 :
        bytes != sizeof(DIMOUSESTATE) && bytes != sizeof(DIMOUSESTATE2)) return false;
    std::memset(data,0,bytes);
    return true;
}

// The original owns the queue, including PEEK and null-buffer queries.
// Edit only dwData in the returned copy. DX3 records lack uAppData and
// custom strides can place DWORD fields at unaligned addresses.
inline bool filter_data(Device kind, Actions a, DWORD stride, void* data, DWORD count, DWORD capacity) {
    if (!blocked(kind,a) || !data || !count || count > capacity || count == INFINITE ||
        stride < offsetof(DIDEVICEOBJECTDATA,dwSequence) + sizeof(DWORD) ||
        count > SIZE_MAX / stride) return false;
    auto* bytes = static_cast<BYTE*>(data);
    for (size_t i=0; i<count; ++i) {
        auto* record = bytes + i*stride;
        DWORD offset, value;
        std::memcpy(&offset,record,sizeof(offset));
        auto* field = record + offsetof(DIDEVICEOBJECTDATA,dwData);
        std::memcpy(&value,field,sizeof(value));
        const bool axis = kind == Device::Mouse &&
            (offset == DIMOFS_X || offset == DIMOFS_Y || offset == DIMOFS_Z);
        const bool button = kind == Device::Keyboard ||
            (offset >= DIMOFS_BUTTON0 && offset <= DIMOFS_BUTTON7);
        if (axis || (button && (value & 0x80))) std::memset(field,0,sizeof(value));
    }
    return true;
}

// One bounded append-only set per API. Only the frame thread drains it.
struct Callers {
    static constexpr unsigned capacity=64;
    std::atomic<void*> slots[capacity]{};
    unsigned reported{};
    void record(void* address) {
        if (!address) return;
        for (auto& slot : slots) {
            void* seen=slot.load(std::memory_order_relaxed);
            if (!seen && slot.compare_exchange_strong(seen,address,std::memory_order_relaxed)) return;
            if (seen==address) return;
        }
    }
    void* next() {
        if (reported==capacity) return nullptr;
        auto* pc=slots[reported].load(std::memory_order_relaxed);
        if (pc) ++reported;
        return pc;
    }
};
static_assert(std::atomic<void*>::is_always_lock_free);
}
