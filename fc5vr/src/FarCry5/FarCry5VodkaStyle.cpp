#include "FarCry5VodkaStyle.h"
#include <imgui_internal.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <vector>
#include <string>
#include <type_traits>

namespace fc5::vodka {
namespace {
constexpr auto tint=rgb(0x00F0FF,.12f), pressed=rgb(0x00F0FF,.28f);
constexpr auto hover=rgb(0x00F0FF,.34f);
constexpr auto border=rgb(0xFFFFFF,.08f), rim=rgb(0xFFFFFF,.13f);
struct Color { ImGuiCol key; ImVec4 value; };
constexpr Color colors[] = {
    {ImGuiCol_WindowBg, backing}, {ImGuiCol_ChildBg, ImVec4{}}, {ImGuiCol_PopupBg, rgb(0x090B10)},
    {ImGuiCol_Text, rgb(0xF1F5F9)}, {ImGuiCol_TextDisabled, muted},
    {ImGuiCol_Border, border}, {ImGuiCol_Separator, rim},
    {ImGuiCol_TitleBg, deep}, {ImGuiCol_TitleBgActive, card},
    {ImGuiCol_FrameBg, well}, {ImGuiCol_FrameBgHovered, tint}, {ImGuiCol_FrameBgActive, pressed},
    {ImGuiCol_CheckMark, accent}, {ImGuiCol_SliderGrab, accent}, {ImGuiCol_SliderGrabActive, secondary},
    {ImGuiCol_Button, off}, {ImGuiCol_ButtonHovered, tint}, {ImGuiCol_ButtonActive, pressed},
    {ImGuiCol_Header, tint}, {ImGuiCol_HeaderHovered, tint}, {ImGuiCol_HeaderActive, pressed},
    {ImGuiCol_Tab, card}, {ImGuiCol_TabHovered, tint}, {ImGuiCol_TabSelected, tint},
    {ImGuiCol_TabSelectedOverline, accent}, {ImGuiCol_TextSelectedBg, pressed},
    {ImGuiCol_ScrollbarBg, well}, {ImGuiCol_ScrollbarGrab, rgb(0x344256)},
    {ImGuiCol_ScrollbarGrabHovered, muted}, {ImGuiCol_ScrollbarGrabActive, secondary}
};
struct Scalar { ImGuiStyleVar key; float value; };
constexpr Scalar scalars[] = {
    {ImGuiStyleVar_Alpha,1.f},
    {ImGuiStyleVar_WindowRounding,12}, {ImGuiStyleVar_ChildRounding,10},
    {ImGuiStyleVar_FrameRounding,8}, {ImGuiStyleVar_TabRounding,8}, {ImGuiStyleVar_GrabRounding,8},
    {ImGuiStyleVar_GrabMinSize,26}, {ImGuiStyleVar_ScrollbarSize,24}, {ImGuiStyleVar_WindowBorderSize,1},
    {ImGuiStyleVar_ChildBorderSize,1}, {ImGuiStyleVar_PopupRounding,10}, {ImGuiStyleVar_PopupBorderSize,1}
};
struct Vector { ImGuiStyleVar key; ImVec2 value; };
constexpr Vector vectors[] = {
    {ImGuiStyleVar_WindowPadding,{22,22}}, {ImGuiStyleVar_FramePadding,{14,19}}, {ImGuiStyleVar_ItemSpacing,{12,10}}
};
}

// The framework calls phase 2 after End even when phase 1 exits early.
void push() {
    ImGui::PushFont(nullptr,38.f);
    for (auto c : colors) ImGui::PushStyleColor(c.key,c.value);
    for (auto v : vectors) ImGui::PushStyleVar(v.key,v.value);
    for (auto s : scalars) ImGui::PushStyleVar(s.key,s.value);
}
void pop() {
    ImGui::PopStyleVar(int(std::size(scalars)+std::size(vectors)));
    ImGui::PopStyleColor(int(std::size(colors)));
    ImGui::PopFont();
}

namespace {
ImU32 ink(ImVec4 c) { return ImGui::GetColorU32(c); }
ImDrawList* draw() { return ImGui::GetWindowDrawList(); }
void gradient(ImVec2 a, ImVec2 b) {
    const float mid=(a.x+b.x)*.5f;
    const auto c=ink(accent), v=ink(violet), m=ink(magenta);
    draw()->AddRectFilledMultiColor(a,{mid,b.y},c,v,v,c);
    draw()->AddRectFilledMultiColor({mid,a.y},b,v,m,m,v);
}
void capsule(ImVec2 a, ImVec2 b, ImVec4 fill, ImVec4 edge) {
    draw()->AddRectFilled(a,b,ink(fill),999);
    draw()->AddRect(a,b,ink(edge),999);
}
constexpr float footer=90;
float header_height() {
    const auto w=ImGui::GetWindowWidth();
    return w<900 ? 232.f : w<1600 ? 152.f : 98.f;
}
float measured_height{}, displayed_height{};
bool compact_footer() { return ImGui::GetWindowWidth()<1160; }
float footer_height() { return compact_footer() ? 134.f : footer; }
ImFont* bold_font() {
    for (auto* font : ImGui::GetIO().Fonts->Fonts)
        if (std::strcmp(font->GetDebugName(),"Vice Glass Bold")==0) return font;
    return nullptr;
}
struct Page { int index; const char* name; };
constexpr Page pages[]={{11,"Main"},{0,"Display"},{8,"HUD and menus"},{9,"Gestures"},
    {2,"Motion control"},{3,"Weapon"},{1,"Comfort"},{4,"Layout"},{10,"Experimental"},{5,"Debug"}};

void dot(ImVec2 c, ImVec4 color) {
    draw()->AddCircleFilled(c,7,ink({color.x,color.y,color.z,.14f}));
    draw()->AddCircleFilled(c,3.5f,ink(color));
}
void badge(ImVec2 p, const char* text, ImVec4 color, float w) {
    capsule(p,{p.x+w,p.y+44},{color.x,color.y,color.z,.12f},{color.x,color.y,color.z,.28f});
    dot({p.x+14,p.y+22},color);
    draw()->AddText({p.x+25,p.y+22-ImGui::GetFontSize()*.5f},ink(color),text);
}
const char* visible_end(const char* text) {
    return ImGui::FindRenderedTextEnd(text);
}
void chevron(ImVec2 c, ImVec4 color, bool down) {
    const ImVec2 points[] = {{c.x-5,c.y-2.5f},{c.x,c.y+2.5f},{c.x+5,c.y-2.5f}};
    const ImVec2 right[] = {{c.x-2.5f,c.y-5},{c.x+2.5f,c.y},{c.x-2.5f,c.y+5}};
    draw()->AddPolyline(down ? points : right,3,ink(color),0,2);
}
void reset_rows() {
    ImGui::GetStateStorage()->SetInt(ImGui::GetID("##vice-row"),0);
}
bool focused() {
    return ImGui::IsItemFocused() && GImGui->NavCursorVisible;
}

// Each page and each open drawer has its own row sequence. Keep long translated
// labels inside their lane without changing the hit target of the control.
struct Row {
    ImVec2 p=ImGui::GetCursorScreenPos();
    float width=ImGui::GetContentRegionAvail().x, right=p.x+width-18;
    float height, cy, control;
    bool hot;
    Row(const char* label, float reserve, ImGuiID id, bool active=false, float minimum=80) {
        control=right-reserve;
        const float wrap=std::max(32.f,control-p.x-32);
        const char* end=visible_end(label);
        const auto sz=ImGui::CalcTextSize(label,end,false,wrap);
        height=std::max(minimum,sz.y+12);
        cy=p.y+height*.5f;
        const ImVec2 b{p.x+width,p.y+height};
        auto* index=ImGui::GetStateStorage()->GetIntRef(ImGui::GetID("##vice-row"),0);
        const bool odd=((*index)++ & 1)!=0;
        hot=active || (id && (ImGui::GetActiveID()==id ||
            (GImGui->NavCursorVisible && GImGui->NavId==id))) ||
            (ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(p,b));
        if (!ImGui::IsRectVisible(p,b)) return;
        const ImVec2 a{p.x,p.y+2}, z{b.x,b.y-2};
        if (odd) draw()->AddRectFilled(a,z,ink(rgb(0xFFFFFF,7.f/255)),8);
        if (hot) {
            draw()->AddRectFilled(a,z,ink(tint),8);
            draw()->AddRect(a,z,ink(pressed),8);
            const float x=a.x+1;
            for (int i=0;i<11;++i) {
                const float f=1-i/11.f;
                draw()->AddRectFilled({x+3+i,a.y+2},{x+4+i,z.y-2},ink(rgb(0x00F0FF,.22f*f*f)));
            }
            draw()->AddRectFilled({x,a.y+3},{x+3,z.y-3},ink(accent),1.5f);
        }
        draw()->AddText(ImGui::GetFont(),ImGui::GetFontSize(),{p.x+20,cy-sz.y*.5f},
                        ink(hot ? primary : secondary),label,end,wrap);
    }
    void finish(float reserve=0) const {
        // Preserve LastItemData for stick nudging, tooltips and edit detection.
        ImGui::SetCursorScreenPos(p);
        ImGui::ItemSize({width-reserve,height});
    }
};

float control_width() {
    return std::min(720.f,ImGui::GetContentRegionAvail().x*.51f);
}
}

void hairline(float height) {
    const auto p=ImGui::GetWindowPos();
    const float r=ImGui::GetStyle().WindowRounding;
    const float w=ImGui::GetWindowWidth();
    if (w>2*r) gradient({p.x+r,p.y+1},{p.x+w-r,p.y+1+height});
}

float& font_scale() {
#if IMGUI_VERSION_NUM >= 19200
    return ImGui::GetStyle().FontScaleMain;
#else
    return ImGui::GetIO().FontGlobalScale;
#endif
}

// Status belongs inside the switch row, just before the right-hand track.
void pill(const char* text, ImVec4 color) {
    ImGui::PushFont(nullptr,26/font_scale());
    const auto b=ImGui::GetItemRectMax();
    const float w=ImGui::CalcTextSize(text).x+36;
    badge({b.x-128-w,b.y-ImGui::GetItemRectSize().y*.5f-22},text,color,w);
    ImGui::PopFont();
}

float fit_height(float limit) {
    const float minimum=std::min(420.f,limit);
    const float target=std::clamp(measured_height>0 ? measured_height : limit,minimum,limit);
    if (!displayed_height) displayed_height=target;
    const float delta=target-displayed_height;
    displayed_height+=std::abs(delta)<1 ? delta : delta*(1-std::exp(-20.f*ImGui::GetIO().DeltaTime));
    displayed_height=std::clamp(displayed_height,minimum,limit);
    return std::round(displayed_height);
}

void begin_shell(Status st) {
    const auto p=ImGui::GetWindowPos();
    const float w=ImGui::GetWindowWidth(), header=header_height(), cy=p.y+49;
    const bool stacked=header>98;
    draw()->AddRectFilled({p.x+1,p.y+1},{p.x+w-1,p.y+header},ink(deep),11,ImDrawFlags_RoundCornersTop);
    draw()->AddRectFilled({p.x+1,p.y+header},{p.x+w-1,p.y+header+1},ink(border));
    hairline(3);

    ImGui::PushFont(bold_font(),46);
    float x=p.x+22;
    draw()->AddText({x,cy-ImGui::GetFontSize()*.5f},ink(primary),"FAR CRY 5 VR");
    x+=ImGui::CalcTextSize("FAR CRY 5 VR").x+10;
    ImGui::PopFont();
    ImGui::PushFont(nullptr,26);
    const float ver=ImGui::CalcTextSize("v1.1.4").x+16;
    capsule({x,cy-21},{x+ver,cy+21},card,rim);
    draw()->AddText({x+8,cy-13},ink(muted),"v1.1.4");
    x+=ver+18;
    char fps[48]="REAL FPS  N/A", gen[48]{};
    if (st.real>=0) std::snprintf(fps,sizeof(fps),"REAL FPS  %.1f",double(st.real));
    std::snprintf(gen,sizeof(gen),"OFXR %s",st.generation);
    const float close_left=p.x+w-80;
    float right=stacked ? p.x+w-22 : close_left-18;
    auto status=[&](const char* text, ImVec4 color) {
        const float width=ImGui::CalcTextSize(text).x+36;
        right-=width;
        badge({right,stacked ? p.y+header-54 : cy-22},text,color,width);
        right-=10;
    };
    status(fps,accent);
    status(gen,st.color);
    status(st.vr ? "VR LIVE" : "IDLE",st.vr ? success : muted);
    ImGui::PopFont();
    const bool separate=w<900;
    if (separate) x=p.x+22;
    ImGui::SetCursorScreenPos({x,separate ? p.y+94 : cy-37});
    // A brand tooltip may consume NextItemData before section_picker runs.
    ImGui::PushItemWidth(std::min(460.f,(separate ? p.x+w-22 : stacked ? close_left-16 : right)-x));
}

int section_picker(int requested, int level, float stick) {
    static const Page* selected=pages;
    const int count=int(std::size(pages))-(level<2);
    if (selected>=pages+count) selected=pages;
    for (int i=0;i<count;++i)
        if (pages[i].index==requested) selected=pages+i;

    const auto p=ImGui::GetCursorScreenPos();
    const float w=ImGui::CalcItemWidth();
    ImGui::PopItemWidth();
    if (ImGui::InvisibleButton("##sections",{w,74},ImGuiButtonFlags_EnableNav))
        ImGui::OpenPopup("##section-list");
    const bool expanded=ImGui::IsPopupOpen("##section-list");
    capsule(p,{p.x+w,p.y+74},well,expanded || focused() || ImGui::IsItemHovered() ? hover : rim);
    dot({p.x+19,p.y+37},accent);
    draw()->AddText({p.x+34,p.y+37-ImGui::GetFontSize()*.5f},ink(primary),selected->name);
    chevron({p.x+w-22,p.y+37},accent,true);
    const float h_popup=std::max(1.f,std::min(count*76.f+18,ImGui::GetIO().DisplaySize.y-20));
    const float top=std::max(10.f,std::min(p.y+80,ImGui::GetIO().DisplaySize.y-h_popup-10));
    const float max_width=std::max(1.f,ImGui::GetIO().DisplaySize.x-20);
    const float popup_width=std::min(max_width,std::max(w,400.f));
    ImGui::SetNextWindowPos({std::clamp(p.x,10.f,10+max_width-popup_width),top});
    ImGui::SetNextWindowSize({popup_width,h_popup});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{10,10});
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,{0,4});
    ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign,{0,.5f});
    if (ImGui::BeginPopup("##section-list")) {
        for (int i=0;i<count;++i) {
            const bool active=selected==pages+i;
            if (ImGui::Selectable(pages[i].name,active,0,{0,72})) selected=pages+i;
            if (active) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar(3);
    const float header=header_height();
    ImGui::SetCursorPos({22,header+10});
    const float h=std::max(1.f,ImGui::GetWindowHeight()-header-footer_height()-20);
    ImGui::PushID("fc5tabs");
    ImGui::PushID(selected->name);
    ImGui::BeginChild("tabbody",{ImGui::GetWindowWidth()-44,h});
    ImGui::PushTextWrapPos(0);
    reset_rows();
    if (!expanded && std::abs(stick)>.25f) ImGui::SetScrollY(ImGui::GetScrollY()-stick*ImGui::GetIO().DeltaTime*900);
    return selected->index;
}

void footer_bar(bool* open) {
    const auto p=ImGui::GetWindowPos(), size=ImGui::GetWindowSize();
    const float y=p.y+size.y-footer_height();
    draw()->AddRectFilled({p.x+1,y},{p.x+size.x-1,p.y+size.y-1},ink(deep),11,ImDrawFlags_RoundCornersBottom);
    draw()->AddRectFilled({p.x+1,y},{p.x+size.x-1,y+1},ink(border));
    ImGui::PushFont(nullptr,26);
    const bool compact=compact_footer();
    float x=p.x+18;
    auto key=[&](const char* name,const char* text) {
        const float w=ImGui::CalcTextSize(name).x+16;
        const float ty=y+(compact ? 8 : 24);
        draw()->AddRectFilled({x,ty},{x+w,ty+42},ink(keycap),7);
        draw()->AddRect({x,ty},{x+w,ty+42},ink(rim),7);
        draw()->AddText({x+8,ty+8},ink(primary),name);
        draw()->AddText({x+w+8,ty+8},ink(secondary),text);
        x+=w+ImGui::CalcTextSize(text).x+28;
    };
    key("F11","Menu");
    key("F10","OFXR");
    ImGui::PopFont();

    // Submit after the child so the close control keeps the root ID.
    const ImVec2 a{p.x+size.x-80,p.y+18}, b{a.x+62,a.y+62};
    ImGui::SetCursorScreenPos(a);
    if (ImGui::InvisibleButton("##close-menu",{62,62},ImGuiButtonFlags_EnableNav)) *open=false;
    const bool hot=ImGui::IsItemHovered() || focused() || ImGui::IsItemActive();
    if (hot) draw()->AddRectFilled({a.x-4,a.y-4},{b.x+4,b.y+4},ink(rgb(0xEF4444,.2f)),18);
    draw()->AddRectFilled(a,b,ink(hot ? danger : card),14);
    draw()->AddRect(a,b,ink(rgb(0x293144)),14);
    draw()->AddLine({a.x+19,a.y+19},{b.x-19,b.y-19},ink(primary),4);
    draw()->AddLine({b.x-19,a.y+19},{a.x+19,b.y-19},ink(primary),4);
}

void end_shell(bool* open) {
    auto* body=ImGui::GetCurrentWindow();
    const float content=body->DC.CursorMaxPos.y-body->DC.CursorStartPos.y;
    ImGui::PopTextWrapPos();
    ImGui::EndChild();
    measured_height=header_height()+content+footer_height()+20;
    ImGui::PopID();
    ImGui::PopID();
    footer_bar(open);
}

bool begin_drawer(const char* id,const char* title,bool default_open) {
    auto* storage=ImGui::GetStateStorage();
    const auto key=ImGui::GetID(id);
    bool open=storage->GetBool(key,default_open);
    ImGui::PushFont(nullptr,34);
    Row row(title,24,key,open);
    ImGui::PopFont();
    if (ImGui::InvisibleButton(id,{row.width,row.height},ImGuiButtonFlags_EnableNav)) {
        open=!open;
        storage->SetBool(key,open);
    }
    chevron({row.right-6,row.cy},open || row.hot ? accent : muted,open);
    if (!open) return false;

    // Give the panel a distinct child ID, but keep the original page seed for
    // controls inside it. Auto-height lets the page own all vertical scrolling.
    const auto seed=ImGui::GetCurrentWindow()->IDStack.back();
    ImGui::SetCursorPosX(ImGui::GetCursorPosX()+12);
    ImGui::PushStyleColor(ImGuiCol_ChildBg,card);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{18,18});
    ImGui::BeginChild(ImHashStr("##panel",0,key),{row.width-12,0},
        ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysAutoResize,
        ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoScrollbar);
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
    ImGui::PushOverrideID(seed);
    ImGui::PushTextWrapPos(0);
    reset_rows();
    return true;
}
void end_drawer() {
    ImGui::PopTextWrapPos();
    ImGui::PopID();
    ImGui::EndChild();
}

void divider(const char* title) {
    std::string text(title);
    for (auto& ch:text) if (ch>='a' && ch<='z') ch=char(ch-'a'+'A');
    ImGui::PushFont(nullptr,26);
    auto p=ImGui::GetCursorScreenPos();
    const float right=p.x+ImGui::GetContentRegionAvail().x;
    draw()->AddText({p.x+20,p.y+9},ink(muted),text.c_str());
    const float x=p.x+30+ImGui::CalcTextSize(text.c_str()).x;
    if (x<right) draw()->AddRectFilled({x,p.y+17},{right,p.y+18},ink(border));
    ImGui::Dummy({0,40});
    ImGui::PopFont();
}

bool combo(const char* label,int* current,const char* const* items,int count,const char* caption) {
    const char* preview=*current>=0 && *current<count ? items[*current] : "";
    const float w=control_width();
    const auto id=ImGui::GetID(label);
    const auto popup=ImHashStr("##ComboPopup",0,id);
    const float wrap=std::max(32.f,w-46);
    const auto text=ImGui::CalcTextSize(preview,visible_end(preview),false,wrap);
    const float height=std::max(74.f,text.y+12);
    Row row(caption ? caption : label,w,id,ImGui::IsPopupOpen(popup,ImGuiPopupFlags_None),height+6);
    const ImVec2 p{row.control,row.cy-height*.5f}, b{row.right,row.cy+height*.5f};
    ImGui::SetCursorScreenPos(p);
    if (ImGui::InvisibleButton(label,{w,height},ImGuiButtonFlags_EnableNav)) ImGui::OpenPopup(popup);
    draw()->AddRectFilled(p,b,ink(well),8);
    draw()->AddRect(p,b,ink(row.hot ? hover : rim),8);
    draw()->AddText(ImGui::GetFont(),ImGui::GetFontSize(),{p.x+12,row.cy-text.y*.5f},
                    ink(primary),preview,visible_end(preview),wrap);
    chevron({b.x-18,row.cy},row.hot ? accent : muted,true);
    bool changed=false;
    if (ImGui::IsPopupOpen(popup,ImGuiPopupFlags_None)) {
        float longest=w;
        for (int i=0;i<count;++i) longest=std::max(longest,ImGui::CalcTextSize(items[i],nullptr,true).x+64);
        // The default combo placer can run out of space on both sides of
        // a tall list. Measure wrapped entries, then clamp the entire popup.
        const auto display=ImGui::GetIO().DisplaySize;
        longest=std::max(1.f,std::min(longest,display.x-32));
        const auto& style=ImGui::GetStyle();
        const float lane=std::max(1.f,longest-2*style.WindowPadding.x-style.ScrollbarSize);
        float extent_y=2*style.WindowPadding.y+2;
        for (int i=0;i<count;++i) {
            const auto sz=ImGui::CalcTextSize(items[i],visible_end(items[i]),false,lane);
            extent_y+=std::max(72.f,sz.y+12)+(i ? style.ItemSpacing.y : 0);
        }
        const float h=std::min(extent_y,display.y*.65f);
        const float top=b.y+h+16<=display.y ? b.y : p.y-h;
        ImGui::SetNextWindowPos({std::clamp(p.x,16.f,std::max(16.f,display.x-longest-16)),
                                 std::clamp(top,16.f,std::max(16.f,display.y-h-16))});
        ImGui::SetNextWindowSize({longest,h});
        ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign,{0,.5f});
        if (ImGui::BeginPopupEx(popup,ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings)) {
            for (int i=0;i<count;++i) {
                ImGui::PushID(i);
                const auto pos=ImGui::GetCursorScreenPos();
                const float width=ImGui::GetContentRegionAvail().x;
                const auto extent=ImGui::CalcTextSize(items[i],visible_end(items[i]),false,width);
                const float target=std::max(72.f,extent.y+12);
                if (ImGui::Selectable("##item",*current==i,0,{0,target})) {
                    changed=*current!=i;
                    *current=i;
                }
                if (ImGui::IsItemVisible())
                    draw()->AddText(ImGui::GetFont(),ImGui::GetFontSize(),{pos.x,pos.y+(target-extent.y)*.5f},
                                    ink(primary),items[i],visible_end(items[i]),width);
                if (*current==i) ImGui::SetItemDefaultFocus();
                ImGui::PopID();
            }
            ImGui::EndPopup();
        }
        ImGui::PopStyleVar();
    }
    row.finish();
    return changed;
}

bool combo(const char* label,int* current,const char* items,const char* caption) {
    static thread_local std::vector<const char*> entries;
    entries.clear();
    for (auto it=items;*it;it+=std::strlen(it)+1) entries.push_back(it);
    return combo(label,current,entries.data(),int(entries.size()),caption);
}

bool toggle(const char* label,bool* value,float reserve) {
    const auto id=ImGui::GetID(label);
    Row row(label,96+(reserve>0 ? reserve+24 : 0),id);
    const bool clicked=ImGui::InvisibleButton(label,{row.width,row.height},ImGuiButtonFlags_EnableNav);
    if (clicked) *value=!*value;
    if (!ImGui::IsItemVisible()) return clicked;
    auto* storage=ImGui::GetStateStorage();
    const float goal=*value ? 1.f : 0.f;
    float t=storage->GetFloat(id,clicked ? 1-goal : goal);
    const float step=ImGui::GetIO().DeltaTime*9;
    t+=std::clamp(goal-t,-step,step);
    storage->SetFloat(id,t);
    const float x=row.right-96;
    capsule({x,row.cy-24},{row.right,row.cy+24},ImLerp(off,success,t),
            ImLerp(rgb(0xFFFFFF,36.f/255),rgb(0x10B981,180.f/255),t));
    const ImVec2 thumb{x+24+48*t,row.cy};
    if (t>.1f) draw()->AddCircleFilled(thumb,23.f,ink(rgb(0x10B981,.28f*t)));
    draw()->AddCircleFilled(thumb,19,ink(rgb(0xF8FCFF)));
    return clicked;
}

namespace {
float segment_width(const char* const* items,int count,float padding) {
    float total=0;
    for (int i=0;i<count;++i) total+=ImGui::CalcTextSize(items[i],nullptr,true).x+padding;
    return total;
}
bool segments(ImVec2 p,float width,float height,int* value,const char* const* items,int count,float padding,bool hot) {
    draw()->AddRectFilled(p,{p.x+width,p.y+height},ink(well),8);
    draw()->AddRect(p,{p.x+width,p.y+height},ink(hot ? hover : rim),8);
    bool changed=false;
    for (int i=0;i<count;++i) {
        const float w=ImGui::CalcTextSize(items[i],nullptr,true).x+padding;
        ImGui::SetCursorScreenPos(p);
        if (ImGui::InvisibleButton(items[i],{w,height},ImGuiButtonFlags_EnableNav)) {
            *value=i;
            changed=true;
        }
        const bool active=*value==i;
        if (active || ImGui::IsItemHovered() || focused()) {
            const ImVec2 a{p.x+2,p.y+2}, b{p.x+w-2,p.y+height-2};
            draw()->AddRectFilled(a,b,ink(tint),6);
            draw()->AddRect(a,b,ink(active ? hover : pressed),6);
        }
        draw()->AddText({p.x+padding*.5f,p.y+(height-ImGui::GetFontSize())*.5f},
            ink(active ? accent : secondary),items[i],visible_end(items[i]));
        p.x+=w;
    }
    return changed;
}
}

bool segmented(const char* label,int* value,const char* const* items,int count) {
    const float total=segment_width(items,count,28);
    if (count>4 || total+48+ImGui::CalcTextSize(label).x>ImGui::GetContentRegionAvail().x) {
        ImGui::PushID(label);
        const bool changed=combo("##options",value,items,count,label);
        ImGui::PopID();
        return changed;
    }
    Row row(label,total,0);
    const bool changed=segments({row.control,row.cy-37},total,74,value,items,count,28,row.hot);
    row.finish();
    return changed;
}

// Global controls stay in the root window so their IDs survive page switches.
bool footer_level(int* value,const char* const* items,int count) {
    const auto size=ImGui::GetWindowSize();
    const bool compact=compact_footer();
    const float gap=14;
    const float padding=compact ? 12.f : 22.f;
    const float width=segment_width(items,count,padding);
    const float left=compact ? 18.f : 350.f;
    const float recenter=ImGui::CalcTextSize("Recenter (F9)").x+2*ImGui::GetStyle().FramePadding.x;
    const float room=size.x-18-left-width-gap-recenter;
    const float label=ImGui::CalcTextSize("Settings shown").x+16;
    const bool inline_label=room>=label;
    const float offset=inline_label ? (room+label)*.5f : std::max(0.f,room*.5f);
    ImGui::SetCursorPos({left+offset,size.y-76});
    const auto p=ImGui::GetCursorScreenPos();
    if (inline_label) draw()->AddText({p.x-label,p.y+18},ink(muted),"Settings shown");
    else if (compact) draw()->AddText({ImGui::GetWindowPos().x+size.x-label,p.y-42},ink(muted),"Settings shown");
    const bool changed=segments(p,width,62,value,items,count,padding,false);
    ImGui::SameLine(0,gap);
    return changed;
}

namespace {
void slider_fill(ImVec2 p,float width,float fraction,float right,const char* text,bool hot) {
    const float left=p.x+15, end=p.x+width-15;
    const float x=left+(end-left)*std::clamp(fraction,0.f,1.f);
    draw()->AddRectFilled({left,p.y-5},{end,p.y+5},ink(off),5);
    if (x-left>=3) gradient({left,p.y-5},{x,p.y+5});
    if (hot) draw()->AddCircleFilled({x,p.y},17,ink(rgb(0x00F0FF,.30f)));
    draw()->AddCircleFilled({x,p.y},13,ink(rgb(0xF6FAFF)));
    ImGui::PushFont(bold_font(),34);
    draw()->AddText({right-ImGui::CalcTextSize(text).x,p.y-ImGui::GetFontSize()*.5f},
                    ink(hot ? accent : secondary),text);
    ImGui::PopFont();
}

template<class T>
bool slider_row(const char* id,T* value,T lo,T hi,const char* format,const char* caption,float reserve) {
    constexpr auto type=std::is_same_v<T,int> ? ImGuiDataType_S32 : ImGuiDataType_Float;
    const auto key=ImGui::GetID(id);
    // Reserve the widest endpoint, so dragging through zero never moves the track.
    char text[96]{};
    float lane=100;
    ImGui::PushFont(bold_font(),34);
    for (T n : {lo,hi,*value}) {
        ImGui::DataTypeFormatString(text,sizeof(text),type,&n,format);
        lane=std::max(lane,ImGui::CalcTextSize(text).x+20);
    }
    ImGui::PopFont();
    const float width=std::max(90.f,control_width()-lane-reserve);
    Row row(caption ? caption : id,width+lane+reserve,key);
    ImGui::SetCursorScreenPos({row.control,row.cy-ImGui::GetFrameHeight()*.5f});
    ImGui::SetNextItemWidth(width);
    // Keep ImGui's slider behavior (including Ctrl+click text input) and ID.
    // The empty label hashes to the overridden seed and draws no trailing text.
    ImGui::PushOverrideID(key);
    const bool editing=ImGui::TempInputIsActive(key);
    if (!editing) {
        for (auto col : {ImGuiCol_FrameBg,ImGuiCol_FrameBgHovered,ImGuiCol_FrameBgActive,
                         ImGuiCol_SliderGrab,ImGuiCol_SliderGrabActive,ImGuiCol_Text})
            ImGui::PushStyleColor(col,ImVec4{});
    }
    const bool changed=ImGui::SliderScalar("",type,value,&lo,&hi,format);
    if (!editing) ImGui::PopStyleColor(6);
    ImGui::PopID();
    if (!ImGui::TempInputIsActive(key) && ImGui::IsItemVisible()) {
        ImGui::DataTypeFormatString(text,sizeof(text),type,value,format);
        slider_fill({row.control,row.cy},width,hi>lo ? float(*value-lo)/float(hi-lo) : 0,row.right-reserve,text,row.hot);
    }
    row.finish(reserve);
    return changed;
}
}
bool slider(const char* id,float* value,float lo,float hi,const char* format,const char* caption,float reserve) {
    return slider_row(id,value,lo,hi,format,caption,reserve);
}
bool slider(const char* id,int* value,int lo,int hi,const char* format,const char* caption) {
    return slider_row(id,value,lo,hi,format,caption,0);
}
bool slider3(const char* id,const char* label,float* values,float lo,float hi,const char* format) {
    bool changed=false;
    ImGui::PushID(id);
    for (int i=0;i<3;++i) {
        ImGui::PushID(i);
        const auto caption=std::string(label)+"  "+"XYZ"[i];
        changed|=slider("",values+i,lo,hi,format,caption.c_str());
        ImGui::PopID();
    }
    ImGui::PopID();
    return changed;
}
void banner(const char* text,bool acknowledged) {
    auto p=ImGui::GetCursorScreenPos();
    ImGui::PushFont(nullptr,34);
    const float width=ImGui::GetContentRegionAvail().x;
    const float h=ImGui::CalcTextSize(text,nullptr,false,width-32).y+20;
    const auto color=acknowledged ? success : warning;
    draw()->AddRectFilled(p,{p.x+width,p.y+h},ink(rgb(acknowledged ? 0x10332D : 0x352A1C)),8);
    draw()->AddRectFilled({p.x+3,p.y+6},{p.x+7,p.y+h-6},ink(color),2);
    draw()->AddText(ImGui::GetFont(),ImGui::GetFontSize(),{p.x+18,p.y+10},ink(secondary),text,nullptr,width-32);
    ImGui::Dummy({width,h});
    ImGui::PopFont();
}
}
