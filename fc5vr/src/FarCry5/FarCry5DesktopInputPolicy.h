#pragma once

namespace fc5::desktop {
enum class Wear { Unknown, Worn, Removed };
enum class Reason { Background, Manual, Menu, Removed, Inactive, Desktop, VR };

struct Inputs {
    bool window_focused{}, xr_focused{}, should_render{};
    Wear headset_worn{Wear::Unknown};
    bool menu_open{}, manual_release{}, desktop_click{}, ofxr_cursor_override{};
};

struct Actions {
    Reason reason{Reason::Background};
    bool allow_vr_mouse_aim{}, allow_cursor_warp{}, allow_game_keyboard{}, allow_raw_input{};
    bool release_held_keys{}, release_cursor_clip{}, rebase_aim_delta{};
    constexpr bool allow_key(bool up) const { return up || allow_game_keyboard; }
};

constexpr Actions decide(Inputs s, Actions previous = {}) {
    const bool removed = s.headset_worn == Wear::Removed;
    const bool vr = s.xr_focused && s.should_render && !removed;
    Actions a;
    if (!s.window_focused) a.reason = Reason::Background;
    else if (s.manual_release) a.reason = Reason::Manual;
    else if (s.menu_open || s.ofxr_cursor_override) a.reason = Reason::Menu;
    else if (vr) a.reason = Reason::VR;
    else if (s.desktop_click) a.reason = Reason::Desktop;
    else a.reason = removed ? Reason::Removed : Reason::Inactive;
    a.allow_vr_mouse_aim = a.allow_cursor_warp = a.reason == Reason::VR;
    a.allow_game_keyboard = a.allow_raw_input = a.allow_vr_mouse_aim || a.reason == Reason::Desktop;
    a.release_held_keys = previous.allow_game_keyboard && !a.allow_game_keyboard;
    a.release_cursor_clip = previous.allow_cursor_warp && !a.allow_cursor_warp && !s.ofxr_cursor_override;
    a.rebase_aim_delta = !previous.allow_vr_mouse_aim && a.allow_vr_mouse_aim;
    return a;
}

constexpr bool focus_first_3d(bool played, bool xr, bool manual, bool foreground) {
    return !played && xr && !manual && !foreground;
}

// A pending rebase discards one mouse sample, never a controller press.
struct FireRoute {
    bool use_pad_only, fire_open, send_mouse;
};
constexpr FireRoute fire_route(bool xr, bool mouse_allowed, bool rebase, bool trigger) {
    const bool mouse = xr && mouse_allowed && !rebase;
    return {xr && !mouse, xr && !mouse && trigger, mouse};
}

// On re-entry the head may have turned far away from the last game view.
// Limit only the catch-up period. All subsequent motion uses the stock gain.
struct AimReentry {
    bool catching_up{};
    void limit(int& dx, int& dy, float degrees_per_count) {
        if (!catching_up || !(degrees_per_count > 0)) return;
        const int cap = degrees_per_count <= .005f ? 600 : int(3.f / degrees_per_count);
        const int bound = cap > 0 ? cap : 1;
        const auto clamp = [bound](int v) { return v > bound ? bound : v < -bound ? -bound : v; };
        const int x = clamp(dx), y = clamp(dy);
        catching_up = x != dx || y != dy;
        dx = x;
        dy = y;
    }
};

constexpr const char* label(Reason reason) {
    switch (reason) {
    case Reason::VR: return "Focused (VR)";
    case Reason::Desktop: return "Desktop Focused";
    case Reason::Background: return "Backgrounded";
    case Reason::Removed: return "Headset Removed";
    case Reason::Menu: return "Menu Open";
    case Reason::Manual: return "Manual Release";
    default: return "XR inactive";
    }
}
}
