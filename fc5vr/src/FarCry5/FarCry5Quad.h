#pragma once

#include <d3d11.h>

#include <cstdint>
#include <string>

// quadviews stage 2 (research 2026-11-27_quadviews): the centre view of each eye, drawn by an extra call of the game's frame after
// the pair's eye calls (FarCry5Stereo::quad_call_begin/end, FarCry5Quad.cpp), laid into that eye's kept image before the headset
// gets it. RENDER thread only. eye: 0 left, 1 right.
namespace fc5::quad
{
    // At the eye's DLSS output (DLAA: where DLSS writes the SMAA target; upscaling: at present, fc5::dlss::eye_hi): the eye's image
    // before the HUD and the overlays, kept for the compose.
    bool keep_pre(ID3D11DeviceContext* ctx, ID3D11Texture2D* hi, int eye);
    // In an eye's centre view call, at its SMAA draw (before the HUD): the centre view's picture, kept. w x h > 0: only the top-left
    // w x h pixels (stage 3a, quadcorner).
    bool capture(ID3D11DeviceContext* ctx, ID3D11Resource* src, int eye, UINT w = 0, UINT h = 0);
    // The centre view into the kept eye image (unordered access): inside rect (u0 v0 u1 v1, shares of the image) the image gets
    // (centre view - pre-overlay image), so what the HUD and overlays added stays; band = the feathered edge as a share of the
    // rectangle's half size; show = tint the centre view (a test).
    bool compose(ID3D11DeviceContext* ctx, int eye, ID3D11Texture2D* image, const float rect[4], float band, bool show);
    void forget(int eye);   // no centre view for this eye this pair: its kept pictures are not used
    // The eye call (0 left, 1 right; -1 none) whose DLAA output keep_pre takes (set by hk_frame around the eye calls).
    void set_want_pre(int eye);
    int  wants_pre();
    std::string stats();
}
