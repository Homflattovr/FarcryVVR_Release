#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

namespace fc5::ofxr {
enum class Runtime { Unknown, VDXR, SteamVR };
enum class Status { Applied, Disabled, Starting, Missing, Error };
struct OfxrControlSnapshot {
    bool loaded{}, connected{}, enabled{}, ready{}, pending{}, error{}, generating{};
    uint64_t revision{}, applied{};
    Runtime runtime{};
    float real{-1}, generated{-1}, output{-1}, hz{-1};
};

constexpr Status status(const OfxrControlSnapshot& s) {
    if (!s.loaded) return Status::Missing;
    if (s.error) return Status::Error;
    if (!s.connected || !s.revision || s.applied != s.revision || s.pending) return Status::Starting;
    if (!s.enabled) return Status::Disabled;
    // Acknowledgement and live generation are separate bridge signals.
    return Status::Applied;
}
constexpr const char* label(Status s) {
    switch (s) {
    case Status::Applied: return "Applied";
    case Status::Disabled: return "Disabled";
    case Status::Starting: return "Starting";
    case Status::Missing: return "Bridge not loaded";
    default: return "Error";
    }
}
constexpr const char* warning(Runtime runtime) {
    switch (runtime) {
    case Runtime::VDXR: return "Turn off VD SSW in Virtual Desktop on Quest. The PC cannot check or disable it.";
    case Runtime::SteamVR: return "Turn off Motion Smoothing in SteamVR while using OFXR. Its state is unverified.";
    default: return "Turn off other runtime or headset frame generation while using OFXR. Its state is unverified.";
    }
}
struct Acknowledgement {
    Runtime runtime{};
    bool accepted{};
    bool acknowledged(Runtime r) const { return accepted && runtime == r; }
};
struct OverlayValues { int position; const wchar_t* numeric; };
constexpr OverlayValues overlay(bool visible) {
    return visible ? OverlayValues{6,L"6"} : OverlayValues{0,L"0"};
}
inline std::string number(float n) {
    if (!(n >= 0) || !std::isfinite(n)) return "N/A";
    char buffer[48];
    std::snprintf(buffer,sizeof(buffer),"%.1f",double(n));
    return buffer;
}
inline std::string metrics(const OfxrControlSnapshot& s) {
    return "Real Game FPS  " + number(s.real) + "   (" + number(s.real > 0 ? 1000.f/s.real : -1.f) + " ms)" +
        "\nOFXR Generated FPS  " + number(s.generated) + "\nOFXR Output FPS  " + number(s.output) +
        "\nHeadset Hz  " + number(s.hz > 0 ? s.hz : -1.f) + "\nFrame Gen  " + label(status(s));
}

void runtime_name(const char* name);
void refresh_rate(float hz);
void game_frame();
bool update(bool menu);
void draw_header(bool vr);
void draw_controls();
bool draw_hud();
}
