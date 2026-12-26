#include "../fc5vr/src/FarCry5/FarCry5DesktopInputPolicy.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>

using namespace fc5::desktop;

int main() {
    Inputs s{true,true,true,Wear::Worn};
    const auto vr=decide(s);
    assert(vr.reason==Reason::VR && vr.allow_game_keyboard && vr.allow_raw_input);
    assert(vr.allow_vr_mouse_aim && vr.allow_cursor_warp && vr.rebase_aim_delta);
    assert(!decide(s,vr).rebase_aim_delta);

    auto released=[&](Inputs in,Reason reason) {
        const auto a=decide(in,vr);
        assert(a.reason==reason && !a.allow_cursor_warp && !a.allow_vr_mouse_aim);
        assert(!a.allow_game_keyboard && !a.allow_raw_input && !a.allow_key(false) && a.allow_key(true));
        assert(a.release_held_keys && a.release_cursor_clip==!in.ofxr_cursor_override && !a.rebase_aim_delta);
        const auto again=decide(in,a);
        assert(!again.release_cursor_clip && !again.release_held_keys && !again.rebase_aim_delta);
        assert(decide(s,a).rebase_aim_delta);
    };
    Inputs t=s;
    t.window_focused=false;
    t.desktop_click=true;
    released(t,Reason::Background);
    t=s; t.manual_release=true;
    released(t,Reason::Manual);
    t=s; t.menu_open=true;
    released(t,Reason::Menu);
    t=s; t.ofxr_cursor_override=true;
    released(t,Reason::Menu);
    t=s; t.headset_worn=Wear::Removed;
    released(t,Reason::Removed);
    t.desktop_click=true;
    auto d=decide(t);
    assert(d.reason==Reason::Desktop && d.allow_game_keyboard && d.allow_raw_input);
    assert(!d.allow_cursor_warp && !d.allow_vr_mouse_aim && !d.rebase_aim_delta);
    assert(decide(s,d).rebase_aim_delta);
    t.manual_release=true;
    assert(decide(t,d).release_held_keys && !decide(t,d).allow_key(false));
    t=s; t.headset_worn=Wear::Unknown;
    assert(decide(t).allow_vr_mouse_aim);
    t.should_render=false;
    released(t,Reason::Inactive);
    t.should_render=true; t.xr_focused=false;
    released(t,Reason::Inactive);
    t.desktop_click=true;
    assert(decide(t).reason==Reason::Desktop);

    for (unsigned mask=0;mask<16;++mask)
        assert(focus_first_3d(mask&1,mask&2,mask&4,mask&8)==(mask==2));

    // Reproduce the live XR press with Terminal in front, then release it
    // without first reacquiring desktop input.
    for (bool pressed : {true,true,false}) {
        const auto bg=fire_route(true,false,false,pressed);
        assert(bg.use_pad_only && bg.fire_open==pressed && !bg.send_mouse);
        const auto first=fire_route(true,true,true,pressed);
        assert(first.use_pad_only && first.fire_open==pressed && !first.send_mouse);
    }
    const auto off=fire_route(false,false,false,true);
    assert(!off.use_pad_only && !off.fire_open && !off.send_mouse);
    assert(!fire_route(false,true,false,true).send_mouse);
    const auto aiming=fire_route(true,true,false,true);
    assert(!aiming.use_pad_only && aiming.send_mouse);

    AimReentry reentry{true};
    int x=600, y=-600;
    reentry.limit(x,y,.05f);
    assert(x==60 && y==-60 && reentry.catching_up);
    x=4; y=3;
    reentry.limit(x,y,.05f);
    assert(!reentry.catching_up);
    x=600;
    reentry.limit(x,y,.05f);
    assert(x==600);

    Actions a=vr;
    for (int i=0;i<1000;++i) {
        s.window_focused=(i%4)>=2;
        a=decide(s,a);
        assert(a.allow_key(true));
        assert(a.release_held_keys==(i%4==0) && a.release_cursor_clip==(i%4==0));
        assert(a.rebase_aim_delta==(i%4==2));
    }
    std::puts("desktop_input_v2_tests passed");
}
