#pragma once
#include <windows.h>
#include <cstdint>

namespace fc5::shutdown {
constexpr bool passthrough(UINT msg, WPARAM key) {
    switch (msg) {
    case WM_CLOSE: case WM_SYSCOMMAND: case WM_DESTROY: case WM_NCDESTROY:
    case WM_QUIT: case WM_QUERYENDSESSION: case WM_ENDSESSION: return true;
    default: return msg == WM_SYSKEYDOWN && key == VK_F4;
    }
}

constexpr ULONGLONG grace_ms = 2500;
enum class Action { Wait, Cancel, Exit };

// Times are monotonic milliseconds. WM_CLOSE may just open a confirmation
// dialog. The first destroy starts a fresh grace period, NCDESTROY never resets it.
struct Watch {
    HWND main{};
    ULONGLONG since{};
    uint64_t generation{};
    bool armed{}, destroyed{};

    void cancel() {
        ++generation;
        armed = destroyed = false;
    }
    void track(HWND wnd) {
        if (wnd != main) {
            cancel();
            main = wnd;
        }
    }
    bool observe(HWND wnd, UINT msg, ULONGLONG now) {
        if (!wnd || wnd != main) return false;
        const bool destroy = msg == WM_DESTROY || msg == WM_NCDESTROY;
        if (!destroy && msg != WM_CLOSE) return false;
        if (destroyed || (armed && !destroy)) return false;
        since = now;
        destroyed = destroy;
        if (armed) return false;
        ++generation;
        armed = true;
        return true;
    }
    // A chain above us can forward CLOSE but omit both destroy messages.
    // In that case the grace period begins at the first confirmed loss.
    void check_close(ULONGLONG now, bool valid) {
        if (armed && !destroyed && !valid) {
            since = now;
            destroyed = true;
        }
    }
    Action evaluate(uint64_t ticket, ULONGLONG now, bool valid, bool replacement) const {
        if (!armed || generation != ticket) return Action::Cancel;
        if (now - since < grace_ms) return Action::Wait;
        return !destroyed || valid || replacement ? Action::Cancel : Action::Exit;
    }
};
}
