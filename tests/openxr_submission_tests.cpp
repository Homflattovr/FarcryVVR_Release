#include "../fc5vr/extern/vrframework/src/mods/vr/runtimes/OpenXRSubmission.hpp"
#include <cassert>
#include <climits>
#include <cstdio>
#include <initializer_list>
#include <limits>

// Only the fields used at submission. No loader, device or live runtime.
struct Chain { int handle, width, height; };
struct Pose {
    struct Rotation { float x, y, z, w; } orientation;
    struct Position { float x, y, z; } position;
};
struct Image {
    int swapchain;
    struct Rect {
        struct Offset { int x,y; } offset;
        struct Extent { int width,height; } extent;
    } imageRect;
    unsigned imageArrayIndex;
};
struct Quad {
    int space;
    struct Size { float width, height; } size;
    Image subImage;
    Pose pose;
};

int main() {
    using namespace fc5::submission;
    static_assert(!stereo(0) && !stereo(1) && stereo(2) && !stereo(4));
    constexpr Chain chains[]={{1,2160,2160},{2,2160,2160},{0,0,0},{4,1920,1080},{5,2160,2160}};
    // VDXR alternate eye set, full framework surface and the tiny keep-alive crop.
    Image eye{5,{{0,0},{2160,2160}},0};
    assert(valid_image(eye,chains[4]) && !valid_image(eye,chains[0]));
    Quad ui{3,{1.6f,.9f},{4,{{0,0},{1920,1080}},0},{{0,.6f,0,.8f},{0,0,-1}}};
    assert(prepare_quad(ui,chains) && ui.pose.orientation.w==.8f);
    ui.subImage.imageRect={{0,0},{16,16}};
    assert(prepare_quad(ui,chains));
    // Strict SteamVR-like submission. Normalize a scaled rotation without changing its direction.
    ui.pose.orientation={0,.66f,0,.88f};
    assert(prepare_quad(ui,chains) && std::abs(ui.pose.orientation.w-.8f)<1e-6f);
    ui.subImage.imageRect={{1904,1064},{16,16}};
    assert(prepare_quad(ui,chains));
    for (auto rect : {Image::Rect{{1905,1064},{16,16}}, {{-1,0},{16,16}}, {{0,-1},{16,16}},
                      {{0,0},{0,16}}, {{0,0},{16,-1}}, {{1,1},{INT_MAX,16}}, {{0,INT_MAX},{1,1}}}) {
        auto bad=ui;
        bad.subImage.imageRect=rect;
        assert(!prepare_quad(bad,chains));
    }
    auto bad=ui;
    bad.subImage.imageArrayIndex=1; assert(!prepare_quad(bad,chains));
    bad=ui; bad.subImage.swapchain=0; assert(!prepare_quad(bad,chains));
    bad=ui; bad.subImage.swapchain=99; assert(!prepare_quad(bad,chains));
    bad=ui; bad.space=0; assert(!prepare_quad(bad,chains));
    bad=ui; bad.size.width=0; assert(!prepare_quad(bad,chains));
    bad=ui; bad.size.height=std::numeric_limits<float>::infinity(); assert(!prepare_quad(bad,chains));
    bad=ui; bad.pose.orientation={}; assert(!prepare_quad(bad,chains));
    bad=ui; bad.pose.orientation.x=std::numeric_limits<float>::quiet_NaN(); assert(!prepare_quad(bad,chains));
    bad=ui; bad.pose.position.z=std::numeric_limits<float>::infinity(); assert(!prepare_quad(bad,chains));
    std::puts("OpenXR submission checks passed (VDXR and SteamVR cases)");
}
