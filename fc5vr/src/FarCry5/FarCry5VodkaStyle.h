#pragma once
#include <imgui.h>

namespace fc5::vodka {
constexpr ImVec4 rgb(unsigned hex, float alpha = 1.f) {
    return {float(hex >> 16) / 255, float((hex >> 8) & 255) / 255, float(hex & 255) / 255, alpha};
}
inline constexpr auto accent = rgb(0x00F0FF), secondary = rgb(0xCBD5E1), muted = rgb(0x8E9AB0);
inline constexpr auto success = rgb(0x10B981), warning = rgb(0xF59E0B), danger = rgb(0xEF4444);
inline constexpr auto backing = rgb(0x090B10);
inline constexpr auto violet=rgb(0xA855F7), magenta=rgb(0xFF2E93), primary=rgb(0xF1F5F9);
inline constexpr auto deep=rgb(0x07090E), card=rgb(0x121622);
inline constexpr auto well=rgb(0x0D111B), keycap=rgb(0x161B29), off=rgb(0x232938);
struct Status {
    bool vr;
    const char* generation;
    ImVec4 color;
    float real;
};
float fit_height(float limit);
void begin_shell(Status status);
int section_picker(int requested, int level, float stick);
void end_shell(bool* open);
void footer_bar(bool* open);
bool footer_level(int* value, const char* const* items, int count);
void divider(const char* title);
bool begin_drawer(const char* id, const char* title, bool default_open = false);
void end_drawer();
bool combo(const char* label, int* current, const char* const* items, int count, const char* caption = nullptr);
bool combo(const char* label, int* current, const char* items, const char* caption = nullptr);
bool toggle(const char* label, bool* value, float reserve = 0);
bool segmented(const char* label, int* value, const char* const* items, int count);
bool slider(const char* id, float* value, float lo, float hi, const char* format, const char* caption = nullptr, float reserve = 0);
bool slider(const char* id, int* value, int lo, int hi, const char* format, const char* caption = nullptr);
bool slider3(const char* id, const char* label, float* values, float lo, float hi, const char* format = "%.3f");
float& font_scale();
void pill(const char* text, ImVec4 color);
void banner(const char* text, bool acknowledged);
void hairline(float height);
void push();
void pop();
}
