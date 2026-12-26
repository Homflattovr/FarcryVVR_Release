// No game, headset, profile or live USER32 detours. Only patch a local
// test function and exercise the real adapters with controlled receivers.
#include <Windows.h>
#include <ShlObj.h>
#include "../fc5vr/extern/vrframework/src/DInputHook.cpp"
#include "../fc5vr/src/FarCry5/FarCry5DesktopInput.cpp"
#include "../fc5vr/src/FarCry5/FarCry5OfxrControl.cpp"
#include <imgui_internal.h>
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <regex>

namespace fc5::desktop {
static int calls, releases;
static DWORD type=DI8DEVTYPE_KEYBOARD;
static HRESULT WINAPI info(void*,DIDEVICEINSTANCEW* object) {
    object->dwDevType=type;
    return DI_OK;
}
static HRESULT WINAPI unacquire(void*) { ++releases; return DI_OK; }
static HRESULT WINAPI read_queue(void*,DWORD stride,DIDEVICEOBJECTDATA* out,DWORD* count,DWORD mode) {
    ++calls;
    assert(stride==sizeof(*out) && *count==3 && (mode==DIGDD_PEEK || mode==0));
    out[0]={33,0x80,321,42,567};
    out[1]={33,0,322,43,568};
    *count=2;
    return DI_BUFFEROVERFLOW;
}
static int forwarded,layer_calls;
extern "C" BOOL WINAPI fixture_entry(int,int);
extern "C" BOOL WINAPI fixture_layer(int x,int y) { ++layer_calls; return x+y; }
static HRESULT WINAPI read_state(void*,DWORD bytes,void* out) {
    std::memset(out,0x55,bytes);
    return DI_OK;
}
static DWORD cooperation;
static HRESULT WINAPI set_level(void*, HWND, DWORD mode) { cooperation=mode; return DI_OK; }
static HRESULT WINAPI take(void*) { return DI_NOEFFECT; }
static BOOL WINAPI pass_clip(const RECT*) { ++forwarded; return TRUE; }
__declspec(noinline) static BOOL WINAPI inner(int x,int y) { ++forwarded; return x+y; }
static void hooks() {
    int creations=0;
    int pos{},phys{};
    auto fake=[&](void* target,void*,void** original,const char*) {
        ++creations;
        *original=target;
        return true;
    };
    install_positions(&pos,&pos,fake);
    assert(creations==1 && originals[1]==&pos && originals[1]==originals[0]);
    install_positions(&pos,&phys,fake);
    assert(creations==3 && originals[0]==&pos && originals[1]==&phys);
    // OFXR owns its pointer. Only the game imports honor upstream's cursor hold switch.
    flags=F10;
    assert(game_warp(Source::Position,nullptr));
    flags=F10 | HoldCursor;
    assert(!game_warp(Source::Position,nullptr));
    assert(!suppress(Source::Position,nullptr));
    flags=Manual;
    assert(manual_release());
    game = reinterpret_cast<HWND>(1);
    for (bool menu : {false,true}) {
        for (auto msg : {WM_CLOSE,WM_SYSCOMMAND,WM_DESTROY,WM_NCDESTROY,WM_QUIT,WM_QUERYENDSESSION,WM_ENDSESSION})
            assert(message(game.load(),msg,SC_CLOSE,0,menu)==Route::Pass);
        assert(message(game.load(),WM_SYSKEYDOWN,VK_F4,0,menu)==Route::Pass);
    }
    game = nullptr;
    void* table[16]{};
    table[8]=reinterpret_cast<void*>(&unacquire);
    table[15]=reinterpret_cast<void*>(&info);
    auto self=table;
    entries[Data][0].original=reinterpret_cast<void*>(&read_queue);
    flags=Focus | Render | F11;
    assert(xr_active());
    flags=Focus | Render | Absent;
    assert(!xr_active());
    flags=0;
    for (DWORD mode:{DWORD(DIGDD_PEEK),DWORD(DIGDD_PEEK),DWORD(0)}) {
        DWORD n=3;
        DIDEVICEOBJECTDATA out[3]{};
        assert(data<0>(&self,sizeof(out[0]),out,&n,mode)==DI_BUFFEROVERFLOW);
        assert(n==2 && !out[0].dwData && !out[1].dwData && out[0].uAppData==567 && out[1].dwSequence==43);
        if (mode==DIGDD_PEEK) assert(!releases);
    }
    assert(calls==3 && !releases);
    entries[State][0].original=reinterpret_cast<void*>(&read_state);
    entries[Cooperative][0].original=reinterpret_cast<void*>(&set_level);
    entries[Acquire][0].original=reinterpret_cast<void*>(&take);
    BYTE buffer[256]{};
    for (auto dev : {DI8DEVTYPE_MOUSE,DI8DEVTYPE_KEYBOARD,DI8DEVTYPE_GAMEPAD,DI8DEVTYPE_JOYSTICK}) {
        type=dev;
        const bool gate=dev==DI8DEVTYPE_MOUSE || dev==DI8DEVTYPE_KEYBOARD;
        const DWORD size=dev==DI8DEVTYPE_MOUSE ? sizeof(DIMOUSESTATE2) : 256;
        int previous=releases;
        assert(state<0>(&self,size,buffer)==DI_OK);
        assert(buffer[0]==(gate ? 0 : 0x55));
        assert(acquire<0>(&self)==(gate ? DIERR_OTHERAPPHASPRIO : DI_NOEFFECT));
        assert(cooperative<0>(&self,nullptr,DISCL_EXCLUSIVE|DISCL_BACKGROUND)==DI_OK);
        assert(cooperation==DWORD(DISCL_EXCLUSIVE|(gate ? DISCL_FOREGROUND : DISCL_BACKGROUND)));
        assert(gate || previous==releases);
    }
    // A prior layer's relative jump is relocated into our trampoline.
    assert(*reinterpret_cast<BYTE*>(&fixture_entry)==0xe9);
    assert(install_input_hook(reinterpret_cast<void*>(&fixture_entry),reinterpret_cast<void*>(&set_physical),&originals[1],"existing jump"));
    assert(fixture_entry(3,4)==TRUE && layer_calls==0);
    flags=F10;
    assert(fixture_entry(3,4)==7 && layer_calls==1);
    flags=0;
    originals[2]=reinterpret_cast<void*>(&pass_clip);
    RECT rectangle{10,10,90,90};
    assert(clip(&rectangle) && !forwarded);
    assert(clip(nullptr) && forwarded==1);
    flags=F10;
    assert(clip(&rectangle) && forwarded==2);
    forwarded=0;
    flags=0;
    // In the opposite order an outer layer may consume, or forward once.
    assert(install_input_hook(reinterpret_cast<void*>(&inner),reinterpret_cast<void*>(&set_pos),&originals[0],"fixture"));
    auto volatile call=&inner;
    auto outer=[&](bool consume) { return consume ? TRUE : call(2,3); };
    assert(outer(false)==TRUE && forwarded==0);
    flags=F10;
    assert(outer(true)==TRUE && forwarded==0);
    assert(outer(false)==5 && forwarded==1);
    flags=0;
}
}

int main() {
    _set_error_mode(_OUT_TO_STDERR);
    fc5::desktop::hooks();
    namespace ui=fc5::vodka;
    namespace xr=fc5::ofxr;
    auto* ctx=ImGui::CreateContext();
    auto& io=ImGui::GetIO();
    io.IniFilename=nullptr;
    io.LogFilename=nullptr;
    io.DisplaySize={2560,1440};
    io.ConfigInputTrickleEventQueue=false;
    io.BackendFlags|=ImGuiBackendFlags_RendererHasTextures;
    // The production menu cannot be linked into this game-free fixture.
    // Check its actual page declarations in addition to exercising the widgets.
    const auto src=std::filesystem::absolute(__FILE__).parent_path().parent_path()/"fc5vr/src/FarCry5";
    auto file=[](const std::filesystem::path& path) {
        std::ifstream stream(path);
        assert(stream);
        return std::string(std::istreambuf_iterator<char>(stream),{});
    };
    auto menu=file(src/"FarCry5Stereo.cpp");
    const auto motion=menu.find("void FarCry5Stereo::motion_post_present(");
    const auto padOnly=menu.find("if (route.use_pad_only)",motion);
    assert(padOnly!=std::string::npos && menu.find("if (m_ofxr_menu_open.load()",motion)<padOnly);
    assert(menu.find("mounted || fish_rod || m_fire_open",padOnly)!=std::string::npos);
    const auto pad=file(src.parent_path()/"ModConfig.cpp");
    assert(pad.find("ofxr_menu_pad(")<pad.find("fc5::grapple::poll("));
    assert(pad.find("if (!in_vehicle && !rope.active) pXinputGamepad->bRightTrigger")!=std::string::npos);
    assert(pad.find("if (fish.rt) pXinputGamepad->bRightTrigger")!=std::string::npos);
    menu=menu.substr(menu.find("void FarCry5Stereo::draw_menu("));
    menu.resize(menu.find("\n}"));
    auto style=file(src/"FarCry5VodkaStyle.cpp");
    for (auto obsolete : {"begin_grid(", "next_col(", "end_grid(", "begin_card(", "##previous", "##next", "< / >"})
        assert(menu.find(obsolete)==std::string::npos && style.find(obsolete)==std::string::npos);
    assert(style.find("BeginTable(")==std::string::npos);
    for (auto pos=menu.find("BeginTable(");pos!=std::string::npos;pos=menu.find("BeginTable(",pos+1))
        assert(menu.compare(pos,18,"BeginTable(id, 3, ")==0); // existing control reference table
    for (auto arrow : {"Button(\"<", "Button(\">", "ArrowButton(", "Columns("})
        assert(style.find(arrow)==std::string::npos && menu.find(arrow)==std::string::npos);
    const auto fonts_source=menu+style+file(src/"FarCry5OfxrControl.cpp");
    const std::regex font_call(R"(PushFont\([^,]+,\s*(\d+))");
    int explicit_fonts=0;
    for (std::sregex_iterator it(fonts_source.begin(),fonts_source.end(),font_call),end;it!=end;++it) {
        ++explicit_fonts;
        assert(std::stoi((*it)[1])>=20);
    }
    assert(explicit_fonts>=12 && style.find("PushFont(bold_font(),46)")!=std::string::npos);
    assert(style.find("PushFont(bold_font(),34)")!=std::string::npos);
    const auto picker_call=menu.find("ui::section_picker(");
    assert(picker_call!=std::string::npos && menu.find("section_picker(",picker_call+5)==std::string::npos);
    int drawers=0;
    for (auto pos=menu.find("ui::begin_drawer(");pos!=std::string::npos;pos=menu.find("ui::begin_drawer(",pos+1)) {
        const auto line=menu.substr(pos,menu.find('\n',pos)-pos);
        assert(line.find(", false)")!=std::string::npos);
        ++drawers;
    }
    assert(drawers==94);
    for (auto item : {"shoulder_slot_choice(0,", "shoulder_slot_choice(1,", "shoulder_slot_choice(right,",
                      "##ofxrmenu", "fc5::fishing::draw_menu", "fc5::grapple::draw_menu", "##quadviews",
                      "clampbias", "stoprock", "cullnear", "glowfix", "giwater", "pistolsupportwrap", "capf6water"})
        assert(menu.find(item)!=std::string::npos);
    assert(menu.find("std::min(1960.0f, disp.x * 0.88f)")!=std::string::npos);
    assert(menu.find("std::min(780.0f, disp.y * 0.58f)")!=std::string::npos);
    assert(menu.find("ui::begin_drawer(")!=std::string::npos);
    assert(file(src/"FarCry5VodkaStyle.h").find("default_open = false")!=std::string::npos);
    const auto framework=src.parent_path().parent_path()/"extern/vrframework/src";
    assert(file(framework/"Framework.hpp").find("m_ui_option_transparent{false}")!=std::string::npos);
    assert(file(framework/"Framework.cpp").find("m_ui_option_transparent && !m_custom_menu")!=std::string::npos);
    static_assert(ui::backing.w==1 && ui::deep.w==1 && ui::card.w==1 && ui::well.w==1);
    assert(std::string_view(xr::badge(xr::Status::Applied))=="APPLIED");
    assert(ImGui::ColorConvertFloat4ToU32(xr::tone(xr::Status::Applied))==IM_COL32(16,185,129,255));
    ImFontConfig cfg{};
    cfg.OversampleH=3;
    cfg.OversampleV=2;
    if (GetFileAttributesA(R"(C:\Windows\Fonts\segoeui.ttf)")!=INVALID_FILE_ATTRIBUTES)
        assert(io.Fonts->AddFontFromFileTTF(R"(C:\Windows\Fonts\segoeui.ttf)",38,&cfg));

    if (GetFileAttributesA(R"(C:\Windows\Fonts\segoeuib.ttf)")!=INVALID_FILE_ATTRIBUTES) {
        strcpy_s(cfg.Name,"Vice Glass Bold");
        assert(io.Fonts->AddFontFromFileTTF(R"(C:\Windows\Fonts\segoeuib.ttf)",38,&cfg));
    }
    // Inspect submitted geometry instead of a second copy of the layout math.
    auto bounds=[](ImDrawList* list,ImU32 color,float top,float bottom,int from=0) {
        ImRect r{FLT_MAX,FLT_MAX,-FLT_MAX,-FLT_MAX};
        for (int i=from;i<list->VtxBuffer.Size;++i) {
            const auto& v=list->VtxBuffer[i];
            if (v.col==color && v.pos.y>=top && v.pos.y<=bottom) r.Add(v.pos);
        }
        return r;
    };
    auto rounded_glass=[](ImGuiWindow* window) {
        const auto* list=window->DrawList;
        // Test actual opaque backing triangles, away from antialiased edge pixels.
        auto covered=[&](float x,float y) {
            ImVec2 point{window->Pos.x+x,window->Pos.y+y};
            for (int i=0;i+2<list->IdxBuffer.Size;i+=3) {
                const auto& a=list->VtxBuffer[list->IdxBuffer[i]];
                const auto& b=list->VtxBuffer[list->IdxBuffer[i+1]];
                const auto& c=list->VtxBuffer[list->IdxBuffer[i+2]];
                if (a.col==IM_COL32(9,11,16,255) && b.col==a.col && c.col==a.col &&
                    ImTriangleContainsPoint(a.pos,b.pos,c.pos,point)) return true;
            }
            return false;
        };
        const auto size=window->Size;
        assert(covered(size.x*.45f,size.y*.52f));
        for (auto x : {1.f,size.x-1}) for (auto y : {1.f,size.y-1}) assert(!covered(x,y));
    };
    auto gradient=[&](ImGuiWindow* window,float height) {
        const float y=window->Pos.y+1;
        auto band=[&](ImVec4 color) {
            auto r=bounds(window->DrawList,ImGui::ColorConvertFloat4ToU32(color),y,y+height);
            assert(!r.IsInverted() && r.GetHeight()==height);
            return r.Min.x;
        };
        assert(band(ui::accent)<band(ui::violet) && band(ui::violet)<band(ui::magenta));
    };
    auto check_switch=[&](ImDrawList* list,ImVec2 p,float width) {
        ImRect thumb{FLT_MAX,FLT_MAX,-FLT_MAX,-FLT_MAX}, label=thumb, track=thumb;
        for (const auto& v:list->VtxBuffer) {
            if (v.pos.y<p.y+4 || v.pos.y>p.y+76 || !(v.col & IM_COL32_A_MASK)) continue;
            const auto rgb=v.col & ~IM_COL32_A_MASK;
            if (rgb==(IM_COL32(248,252,255,0))) thumb.Add(v.pos);
            // The track interpolates between off and emerald. Ignore the
            // translucent row highlight and the animated thumb glow.
            if (v.pos.x>=p.x+width-115 && v.pos.x<=p.x+width-17 &&
                (v.col >> IM_COL32_A_SHIFT)>100 && v.pos.y>=p.y+10 && v.pos.y<=p.y+66)
                track.Add(v.pos);
            if ((rgb==IM_COL32(203,213,225,0) || rgb==IM_COL32(241,245,249,0)) &&
                v.pos.x<p.x+width*.6f) label.Add(v.pos);
        }
        assert(!thumb.IsInverted() && !label.IsInverted());
        assert(thumb.Min.x>label.Max.x && thumb.Min.x>=p.x+width-114 && thumb.Max.x<=p.x+width-18);
        assert(thumb.GetWidth()>=36 && thumb.GetWidth()<=39);
        assert(track.GetWidth()>=94 && track.GetHeight()>=46 && track.Contains(thumb));
    };
    bool saw_hover=false, details=false;
    ImVec2 details_row{};
    bool open=true, enabled=true, checked=false, expanded=false, nested=false;
    int lv=2, choice=0, page=-1;
    float value=.5f;
    ImVec2 size{1960,780}, knob{}, drawer{}, child{}, select{}, segment{}, close{}, picker{}, track{};
    const char* levels[]{"Basic","Advanced","Debug"};
    const char* options[]{"First","Second","Third","Fourth","Fifth"};
    auto center=[] { auto p=ImGui::GetItemRectMin(), s=ImGui::GetItemRectSize(); return ImVec2{p.x+s.x*.5f,p.y+s.y*.5f}; };
    auto frame=[&](int requested=-1) {
        ImGui::NewFrame();
        int windows=ctx->CurrentWindowStack.Size, styles=ctx->StyleVarStack.Size;
        int colors=ctx->ColorStack.Size, fonts=ctx->FontStack.Size, groups=ctx->GroupStack.Size;
        const int popups=ctx->BeginPopupStack.Size, tables=ctx->TablesTempDataStacked;
        xr::state.enabled=enabled;
        xr::state.runtime=xr::Runtime::VDXR;
        xr::state.real=120.0f;
        xr::state.generated=60.0f;
        xr::state.output=180.0f;
        xr::state.hz=120.0f;
        xr::hud=enabled;
        ImGui::GetStyle().Alpha=.8f; // stale framework alpha must never dim the custom panel or HUD
        ui::push();
        assert(ImGui::GetStyle().Alpha==1 && ImGui::GetFontSize()==38);
        assert(ImGui::GetStyle().ItemSpacing.y==10);
        ImGui::SetNextWindowPos({40,40});
        ImGui::SetNextWindowSize(size);
        ImGui::Begin("FAR CRY 5 VR###fc5vr_menu",&open,ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoScrollbar);
        auto* root=ImGui::GetCurrentWindow();
        const int root_ids=root->IDStack.Size;
        xr::draw_header(true);
        gradient(root,3);
        rounded_glass(root);
        picker=ImGui::GetCursorScreenPos();
        assert(root->WindowPadding.x==22 && root->WindowRounding==12);
        const auto bg=bounds(root->DrawList,IM_COL32(9,11,16,255),40,40+size.y);
        assert(bg.GetHeight()>size.y-4 && bg.GetWidth()>size.x-4);
        const auto title=bounds(root->DrawList,IM_COL32(241,245,249,255),40,110);
        const auto status=bounds(root->DrawList,IM_COL32(16,185,129,255),45,280);
        const float pick_width=ImGui::CalcItemWidth();
        assert(!title.IsInverted() && title.GetHeight()>=17 && (title.Max.x<picker.x || title.Max.y<picker.y));
        assert(status.Min.x>=root->Pos.x && status.Max.x<=root->Pos.x+size.x);
        assert(!status.IsInverted() && (status.Min.x>=picker.x+pick_width || status.Min.y>=picker.y+74));
        assert(picker.x+pick_width<=root->Pos.x+root->Size.x-20);
        for (auto name : {"HUD and menus","Motion control","Experimental"})
            assert(ImGui::CalcTextSize(name).x+66<=pick_width);
        picker.x+=30;
        picker.y+=37;
        assert(picker.y>40 && picker.y<182);
        page=ui::section_picker(requested,lv,0);
        auto* body=ImGui::GetCurrentWindow();
        const auto drop=bounds(root->DrawList,IM_COL32(13,17,27,255),40,body->Pos.y-1);
        assert(drop.GetHeight()>=72 && drop.Max.y<body->Pos.y);
        assert(body->Pos.y+body->Size.y<=40+size.y-(size.x<1160 ? 134 : 90));
        assert(!ctx->CurrentTable && root->IDStack.Size==root_ids+2);
        assert(root->IDStack[root_ids]==ImHashStr("fc5tabs",0,root->IDStack[root_ids-1]));
        if (page==11) {
            assert(root->IDStack.back()==ImHashStr("Main",0,root->IDStack[root_ids]));
            auto p=ImGui::GetCursorScreenPos();
            const auto width=ImGui::GetContentRegionAvail().x;
            xr::draw_controls();
            assert(ui::font_scale()==1 && ImGui::GetFontSize()==38);
            if (size.x>=1040 && body->Size.y>=270) {
                for (int j=0;j<3;++j) check_switch(body->DrawList,{p.x,p.y+90*j},width);
                // The desktop input pill must clear both the label and the track.
                const float y=p.y+180;
                const auto badge=bounds(body->DrawList,IM_COL32(0,240,255,31),y+16,y+64);
                if (!badge.IsInverted() && badge.GetWidth()<width*.5f) {
                    assert(badge.Min.x>p.x+20+ImGui::CalcTextSize("Release desktop input").x);
                    assert(badge.Max.x<p.x+width-114);
                }
                details_row={p.x+50,p.y+3*90+40};
                details=ImGui::GetStateStorage()->GetBool(ImGui::GetID("##generation"));
                if (!details) assert(ImGui::GetCursorScreenPos().y==p.y+(enabled ? 4 : 3)*90);
                else assert(ImGui::GetCursorScreenPos().y>p.y+4*90);
                const auto stripes=bounds(body->DrawList,IM_COL32(255,255,255,7),p.y+90,p.y+170);
                assert(stripes.GetWidth()>width-4);
            }
        }
        const auto id=ImGui::GetID("Test##id");
        const auto p=ImGui::GetCursorScreenPos();
        const float width=ImGui::GetContentRegionAvail().x;
        assert(width>=size.x-70);
        drawer={p.x+40,p.y+28};
        expanded=ui::begin_drawer("##visuals","Display & Sights");
        if (expanded) {
            auto* panel=ImGui::GetCurrentWindow();
            assert(panel!=body && panel->WindowPadding.x==18 && panel->WindowRounding==10);
            const auto start=ImGui::GetCursorScreenPos();
            const float available=ImGui::GetContentRegionAvail().x;
            ui::toggle("Test##id",&checked);
            assert(ImGui::GetItemID()==id && ImGui::GetItemRectSize().y>=52);
            knob={start.x+available-38,start.y+40};
            if (ImGui::IsItemVisible() && panel->ClipRect.Max.y>=start.y+80) {
                check_switch(panel->DrawList,start,available);
                if (ImGui::IsItemHovered()) {
                    saw_hover=true;
                    auto bar=bounds(panel->DrawList,IM_COL32(0,240,255,255),start.y,start.y+80);
                    assert(!bar.IsInverted() && bar.Max.x<=start.x+5 && bar.GetHeight()>30);
                    assert(bounds(panel->DrawList,IM_COL32(0,240,255,31),start.y,start.y+80).GetWidth()>available-4);
                }
            }
            const auto before=ImGui::GetCursorScreenPos();
            assert(before.y>=start.y+90);
            const auto first=panel->DrawList->VtxBuffer.Size;
            ui::slider("##test",&value,0.f,1.f,"%.2f","Test value");
            if (ImGui::IsItemVisible()) {
                auto* list=panel->DrawList;
                const auto gradient=bounds(list,IM_COL32(168,85,247,255),before.y,before.y+80,first);
                const auto grab=bounds(list,IM_COL32(246,250,255,255),before.y,before.y+80,first);
                assert(gradient.GetHeight()>=10 && grab.GetWidth()>=24 && grab.GetHeight()>=24);
                assert(grab.Max.x<ImGui::GetItemRectMax().x && ImGui::GetItemRectSize().y>=52);
            }
            assert(ImGui::GetItemID()==ImGui::GetID("##test"));
            track=center();
            track.x+=ImGui::GetItemRectSize().x*.25f;
            ui::combo("##choice",&choice,options,5,"Choice");
            select=center();
            assert(ImGui::GetItemRectSize().y>=48 && ImGui::GetItemRectMin().y>=before.y+90);
            assert(ImGui::GetItemRectMax().x<=start.x+available);
            ui::segmented("Level",&lv,levels,3);
            assert(ImGui::GetItemRectSize().y>=48 && ImGui::GetItemRectMin().y>select.y+25);
            child=ImGui::GetCursorScreenPos();
            child.x+=32; child.y+=28;
            nested=ui::begin_drawer("##nested","Nested",false);
            if (nested) {
                ui::divider("Controls");
                ui::toggle("Nested toggle",&checked);
                ui::end_drawer();
            }
            ui::end_drawer();
        }
        const auto second=ImGui::GetCursorScreenPos();
        assert(second.x==p.x && second.y>=p.y+90);
        assert(!ui::begin_drawer("##play","Movement & Gameplay",false));
        assert(ImGui::GetItemRectSize().x==width && ImGui::GetItemRectSize().y>=52);
        assert(body->IDStack.Size==1 && !ctx->CurrentTable);
        ui::end_shell(&open);
        close=center();
        assert(ImGui::GetItemRectSize().x==62 && ImGui::GetItemRectSize().y==62);
        assert(close.x==40+size.x-49 && close.y==89);
        assert(picker.y>close.y+31 || picker.x-30+pick_width<=close.x-31);
        assert(root->IDStack.Size==root_ids && root->DC.ItemWidthStack.empty());
        const float y=40+size.y-(size.x<1160 ? 134 : 90);
        const auto caps=bounds(root->DrawList,IM_COL32(22,27,41,255),y,y+64);
        assert(caps.Min.x<70 && caps.Max.x<390);
        ImGui::PushFont(nullptr,26);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,{14,18});
        ui::footer_level(&lv,levels,3);
        segment=center();
        assert(ImGui::GetItemRectSize().y>=48 && ImGui::GetItemRectMin().y>=y);
        auto level_end=ImGui::GetItemRectMax();
        assert(level_end.y<=40+size.y);
        ImGui::Button("Recenter (F9)");
        assert(ImGui::GetItemRectMin().x>level_end.x && ImGui::GetItemRectMax().x<40+size.x-8);
        assert(ImGui::GetItemRectMin().y>=y && ImGui::GetItemRectMax().y<40+size.y);
        ImGui::PopStyleVar();
        ImGui::PopFont();
        ImGui::End();
        ui::pop();
        assert(ImGui::GetStyle().Alpha==.8f);
        assert(xr::draw_hud()==enabled);
        assert(ImGui::GetStyle().Alpha==.8f);
        ImGui::GetStyle().Alpha=1;
        if (enabled) {
            auto* hud=ImGui::FindWindowByName("##fcvvr_enh_hud_window");
            assert(hud && hud->IDStack.Size==1 && hud->WindowRounding==12);
            gradient(hud,3);
            auto glass=bounds(hud->DrawList,IM_COL32(9,11,16,255),hud->Pos.y,hud->Pos.y+hud->Size.y);
            assert(glass.GetWidth()>=hud->Size.x-3);
            if (!hud->Hidden && !hud->Appearing) {
                rounded_glass(hud);
                assert(hud->ContentSize.x<=hud->Size.x-2*hud->WindowPadding.x+1);
                assert(hud->ContentSize.y<=hud->Size.y-2*hud->WindowPadding.y+1);
                assert(hud->Pos.x>=0 && hud->Pos.y+hud->Size.y<=io.DisplaySize.y);
            }
        }
        assert(ctx->CurrentWindowStack.Size==windows && ctx->GroupStack.Size==groups);
        assert(ctx->ColorStack.Size==colors && ctx->StyleVarStack.Size==styles && ctx->FontStack.Size==fonts);
        assert(ctx->BeginPopupStack.Size==popups && ctx->TablesTempDataStacked==tables);
        ImGui::Render();
        assert(ImGui::GetDrawData()->TotalVtxCount>0);
    };
    auto click=[&](ImVec2 p) {
        io.AddMousePosEvent(p.x,p.y);
        frame();
        io.AddMouseButtonEvent(0,true);
        frame();
        io.AddMouseButtonEvent(0,false);
        frame();
        frame();
    };
    for (auto footprint : {ImVec2{1440,900},ImVec2{624,456},ImVec2{800,480},ImVec2{840,547},
                            ImVec2{900,530},ImVec2{1040,604},ImVec2{1120,700},ImVec2{1600,780},ImVec2{1960,780}}) {
        size=footprint;
        for (int requested:{11,0,8,9,2,3,1,4,10,5}) {
            frame(requested);
            frame();
            assert(page==requested && !expanded);
            if (drawer.y>=40+size.y-(size.x<1160 ? 144 : 100)) {
                assert(page==11 && size.y<720);
                continue; // compact Main scrolls, exercised at full size below
            }
            click(drawer);
            assert(expanded && !nested);
            click(drawer);
            assert(!expanded);
            enabled=!enabled;
        }
    }
    frame(0); frame();
    for (int i=0;i<60;++i) ui::fit_height(780);
    assert(ui::fit_height(780)==420);
    enabled=true;
    frame(11);
    const auto growing=ui::fit_height(780);
    assert(growing>420 && growing<780);
    for (int i=0;i<60;++i) ui::fit_height(780);
    assert(ui::fit_height(780)==738);
    assert(ui::fit_height(360)==360);
    frame(11); frame();
    assert(!details);
    click(details_row);
    assert(details);
    click(details_row);
    assert(!details);
    lv=1;
    frame(11); frame(5);
    assert(page==11);
    click(segment);
    assert(lv==2);
    click(picker);
    assert(ctx->OpenPopupStack.Size==1);
    auto popup=ctx->OpenPopupStack.back().Window;
    assert(popup->Pos.x>=0 && popup->Pos.x+popup->Size.x<=io.DisplaySize.x);
    assert(popup->ContentSize.y>=10*72 && popup->ScrollMax.y==0);
    assert(popup->Pos.y+popup->Size.y<=io.DisplaySize.y);
    click({popup->Pos.x+40,popup->Pos.y+10+76*2+36});
    assert(page==8 && ctx->OpenPopupStack.empty());
    frame(); frame();
    click(drawer);
    assert(expanded);
    click(knob);
    assert(checked && saw_hover);
    click(track);
    assert(value>.65f && value<.85f);
    click(select);
    assert(ctx->OpenPopupStack.Size==1);
    popup=ctx->OpenPopupStack.back().Window;
    assert(popup->Pos.x>=0 && popup->Pos.x+popup->Size.x<=io.DisplaySize.x);
    assert(popup->Pos.y>=0 && popup->Pos.y+popup->Size.y<=io.DisplaySize.y);
    click({popup->Pos.x+40,popup->Pos.y+22+82+36});
    assert(choice==1 && ctx->OpenPopupStack.empty());
    click(child);
    assert(nested);
    click(child);
    assert(!nested);
    click(drawer);
    assert(!expanded);
    click(close);
    assert(!open);
    ImGui::DestroyContext();
    std::puts("Detour, DirectInput PEEK, single-column Vice Glass interaction, geometry and HUD passed");
}
