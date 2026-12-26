#pragma once
#include "FarCry5DesktopInputPolicy.h"
#include <Windows.h>

namespace fc5::desktop {
// OpenXR-SDK in stock VVR predates EXT_user_presence. Wire types from the
// Khronos openxr.h bundled with v681. Both begin with XrStructureType, next.
inline constexpr char presence_extension[] = "XR_EXT_user_presence";
struct PresenceProperties { int type{1000470001}; void* next{}; unsigned supported{}; };
struct PresenceEvent { int type; const void* next; void* session; unsigned present; };
inline constexpr int presence_changed = 1000470000;

void xr_reset(bool presence_supported);
void xr_focus(bool focused);
void xr_render(bool rendering);
void xr_presence(bool present);
void frame(HWND window, bool menu, bool ofxr_menu, bool always_show, bool hold_cursor);
enum class Route { Pass, Block, Release };
Route message(HWND window, UINT msg, WPARAM key, LPARAM param, bool menu);
Actions current();
HWND game_window();
enum class Source { Position, Physical, Clip, Keyboard, Mouse, AcquireKeyboard, AcquireMouse, Count };
void filtered(Source source, void* caller);
bool xr_active();
bool manual_release();
bool mouse_aim();
bool keyboard();
bool take_rebase();
void draw_controls();
inline constexpr ULONG_PTR synthetic_mouse = 0x56465232;
}
