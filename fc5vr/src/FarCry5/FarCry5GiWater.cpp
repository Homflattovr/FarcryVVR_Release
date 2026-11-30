// giwater (28 Nov 2026, black blinking on the water; research\2026-11-28_waterblink\README.md).
// The light grid update (#FE73E265) refreshes an emptied tile only when the hidden-tile mask (LayeredDepthMask, built by #890DA7DC
// from MinMaxDepth of the MAIN depth) says a surface is there and nothing nearer hides it. The lake surface writes the main depth
// before that (pass order: CopyResource main depth -> the lighting pass's Depth, then the lake draw, then MinMax, mask, GI update),
// so the river bed seen through the water lies behind the water's layers in every mask cell: its tiles are judged hidden and stay
// empty (black) until the slow time-of-day refresh. The author's river capture of 28 Nov 12:57: 23-28 % of the visible tiles, all
// on the river, in all six dumps (gitiles.py).
// Fix: right after the game builds mip 0 of the mask (before its own mip reductions), each cell also gets the layers of the depth
// WITHOUT the water (the copy the lighting pass reads) at the samples where it lies farther than the main depth (the bed seen
// through the water). Land samples (the same depth in both) add nothing. Command giwater on|off (saved, default on); F11 Debug > Water.
#include "FarCry5Stereo.h"
#include "FarCry5Record.h"

#include <d3dcompiler.h>
#include <windows.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>

#include <spdlog/spdlog.h>

template <typename R, typename... A>
static R call_orig(safetyhook::InlineHook& h, int idx, ID3D11DeviceContext* ctx, A... a)
{
    if (fc5::rec::is_deferred(ctx)) return reinterpret_cast<R(STDMETHODCALLTYPE*)(ID3D11DeviceContext*, A...)>(fc5::rec::deferred_method(idx))(ctx, a...);
    return h.unsafe_call<R>(ctx, a...);
}

namespace
{
    const char* kGiWater = R"(
Texture2D<float>  g_depth : register(t0);   // the depth before the water (the lighting pass's Depth)
Texture2D<float>  g_main  : register(t1);   // the main depth, water included (what the mask was built from)
RWTexture2D<uint> g_mask  : register(u0);   // LayeredDepthMask, mip 0, as the game just built it
cbuffer P : register(b0) { float4 r2; float4 r3; float start; float stop; uint mw; uint mh; uint dw; uint dh; float cell; float pad; };
uint layer_bit(float d)
{
    // As #FE73E265 and #890DA7DC: nothing nearer than the start, bit 31 at or past the end, else 32 * t^0.588235.
    if (d < start) return 0u;
    if (d >= stop) return 0x80000000u;
    const uint n = (uint)(32.0 * pow(saturate((d - start) / (stop - start)), 0.588235));
    return 1u << min(n, 31u);
}
float view_dist(float2 ndc, float z)
{
    const float4 n4 = float4(ndc, z, 1.0);
    const float  w  = dot(r3, n4);
    return abs(w) < 1e-20 ? 1e30 : -dot(r2, n4) / w;   // the view distance (forward is -z)
}
[numthreads(8, 8, 1)]
void main(uint2 c : SV_DispatchThreadID)
{
    if (c.x >= mw || c.y >= mh) return;
    const uint m = g_mask[c];
    uint add = 0u;
    [loop] for (uint j = 0; j < 8; ++j) {
        [loop] for (uint i = 0; i < 8; ++i) {
            const float2 p = (float2(c) + (float2(i, j) + 0.5) / 8.0) * cell;
            if (p.x >= dw || p.y >= dh) continue;
            const float2 ndc = float2(p.x / dw * 2.0 - 1.0, 1.0 - p.y / dh * 2.0);
            const float  d   = view_dist(ndc, g_depth.Load(int3(int2(p), 0)));
            const float  dm  = view_dist(ndc, g_main.Load(int3(int2(p), 0)));
            if (d > dm * 1.02 + 0.1) add |= layer_bit(d);   // something (the water) drawn in front of this sample after the copy
        }
    }
    if (add != 0u) g_mask[c] = m | add;
}
)";

    struct Cb { float r2[4]; float r3[4]; float start, stop; UINT mw, mh, dw, dh; float cell, pad; };

    std::atomic<ID3D11ComputeShader*> g_build[8]{};    // #890DA7DC: binds CLayeredDepthBuildProvider and CLayeredDepthProvider
    std::atomic<UINT>                 g_build_slot[8]{};
    std::atomic<ID3D11ComputeShader*> g_light[8]{};    // the lighting pass (#A1D69939 and its variants): GI volumes, the sun shadow mask, Depth
    std::atomic<UINT>                 g_light_slot[8]{};
    std::atomic<ID3D11ComputeShader*> g_minmax[8]{};   // #AD2F8051: the main depth (water included) -> MinMaxDepth, the mask's input
    std::atomic<UINT>                 g_minmax_slot[8]{};
    std::atomic<float>                g_start{ 0.0f }, g_stop{ 0.0f };   // CLayeredDepthProvider c18 (layer depth range)

    ID3D11Resource*            g_depth_res = nullptr;   // held
    ID3D11ShaderResourceView*  g_depth_srv = nullptr;
    UINT                       g_dw = 0, g_dh = 0;
    ID3D11Resource*            g_main_res = nullptr;    // held
    ID3D11ShaderResourceView*  g_main_srv = nullptr;
    UINT                       g_main_w = 0, g_main_h = 0;
    ID3D11Resource*            g_mask_res  = nullptr;   // not held: the game's mask (its UAV below holds it)
    ID3D11UnorderedAccessView* g_mask_uav  = nullptr;
    UINT                       g_mw = 0, g_mh = 0;
    ID3D11ComputeShader*       g_cs = nullptr;
    ID3D11Buffer*              g_cb = nullptr;
    bool                       g_failed = false;
    uint64_t                   g_runs = 0, g_no_depth = 0, g_no_range = 0, g_no_eye = 0, g_other = 0;

    template <typename T> int find_slot(std::atomic<T*>* arr, T* cs)
    {
        for (int i = 0; i < 8; ++i) if (arr[i].load() == cs) return i;
        return -1;
    }
    template <typename T> void put(std::atomic<T*>* arr, std::atomic<UINT>* slots, T* cs, UINT slot)
    {
        int i = find_slot(arr, cs);
        if (i < 0) for (int k = 0; k < 8 && i < 0; ++k) { T* e = nullptr; if (arr[k].compare_exchange_strong(e, cs)) i = k; }
        if (i >= 0) slots[i] = slot;
    }
    template <typename T> void drop(std::atomic<T*>* arr, T* cs)
    {
        const int i = find_slot(arr, cs);
        if (i >= 0) arr[i] = nullptr;
    }
    DXGI_FORMAT depth_view(DXGI_FORMAT f)
    {
        switch (f) {
        case DXGI_FORMAT_R32G8X24_TYPELESS:
        case DXGI_FORMAT_D32_FLOAT_S8X24_UINT: return DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS;
        case DXGI_FORMAT_R32_TYPELESS:
        case DXGI_FORMAT_D32_FLOAT: return DXGI_FORMAT_R32_FLOAT;
        case DXGI_FORMAT_R24G8_TYPELESS:
        case DXGI_FORMAT_D24_UNORM_S8_UINT: return DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
        default: return DXGI_FORMAT_UNKNOWN;
        }
    }
}

// At compute shader creation (with its resource list: name, 0 texture / 1 UAV / 2 structured, slot).
void FarCry5Stereo::giw_note_cs(ID3D11ComputeShader* cs, const std::string& names, const std::vector<std::tuple<std::string, int, UINT>>& res)
{
    UINT out = 255, depth = 255, in_depth = 255, minmax = 255;
    for (const auto& [n, t, s] : res) {
        if (t == 1 && n == "outTexture") out = s;
        if (t == 0 && n == "Depth") depth = s;
        if (t == 0 && n == "inDepthBuffer") in_depth = s;
        if (t == 1 && n == "outMinMaxDepth") minmax = s;
    }
    if (in_depth != 255 && minmax != 255) put(g_minmax, g_minmax_slot, cs, in_depth);
    else drop(g_minmax, cs);
    if (out != 255 && names.find("CLayeredDepthBuildProvider") != std::string::npos && names.find("CLayeredDepthProvider") != std::string::npos) {
        put(g_build, g_build_slot, cs, out);
        spdlog::info("[GIWater] {} builds the light grid's hidden-tile mask (u{})", names.substr(0, 9), out);
    } else {
        drop(g_build, cs);
    }
    if (depth != 255 && names.find("GIWorldVolumeCascadesR") != std::string::npos && names.find("DeferredLighting_DeferredShadowTexture") != std::string::npos) {
        put(g_light, g_light_slot, cs, depth);
    } else {
        drop(g_light, cs);
    }
}

// CLayeredDepthProvider (320 B): c17 the mask viewport (W, H, 0, 0), c18 the layer depth range (start, end).
void FarCry5Stereo::giw_note_range(const float* c)
{
    if (!(c[17 * 4] >= 8.0f && c[17 * 4] <= 8192.0f && c[17 * 4 + 1] >= 8.0f && c[17 * 4 + 1] <= 8192.0f && c[17 * 4 + 2] == 0.0f && c[17 * 4 + 3] == 0.0f)) return;
    if (!(c[18 * 4] > 0.0f && c[18 * 4 + 1] > c[18 * 4] && std::isfinite(c[18 * 4 + 1]))) return;
    auto near0 = [](float a, float b) { return std::abs(a - b) < 1e-4f; };   // the projection's last rows, as gi_layered_fix checks them
    if (!(near0(c[15 * 4], 0) && near0(c[15 * 4 + 1], 0) && near0(c[15 * 4 + 2], -1) && c[15 * 4 + 3] < 0.0f)) return;
    if (!(near0(c[16 * 4], 0) && near0(c[16 * 4 + 1], 0) && near0(c[16 * 4 + 2], -1) && near0(c[16 * 4 + 3], 0))) return;
    g_start = c[18 * 4];
    g_stop  = c[18 * 4 + 1];
}

namespace
{
    // Keeps a depth texture bound at a slot of this dispatch, with its own single-channel view. Returns true when it changed.
    bool keep_depth(ID3D11DeviceContext* ctx, UINT slot, ID3D11Resource*& g_res, ID3D11ShaderResourceView*& g_srv, UINT& w, UINT& h, uint64_t& bad)
    {
    ID3D11ShaderResourceView* srv = nullptr;
    ctx->CSGetShaderResources(slot, 1, &srv);
    if (!srv) return false;
    ID3D11Resource* r = nullptr;
    srv->GetResource(&r);
    srv->Release();
    if (!r) return false;
    if (r == g_res) { r->Release(); return false; }
    D3D11_RESOURCE_DIMENSION dim{};
    r->GetType(&dim);
    ID3D11Texture2D* tex = nullptr;
    D3D11_TEXTURE2D_DESC d{};
    if (dim == D3D11_RESOURCE_DIMENSION_TEXTURE2D && SUCCEEDED(r->QueryInterface(IID_PPV_ARGS(&tex)))) { tex->GetDesc(&d); tex->Release(); }
    const DXGI_FORMAT vf = depth_view(d.Format);
    if (vf == DXGI_FORMAT_UNKNOWN || d.SampleDesc.Count != 1 || d.ArraySize != 1 || !(d.BindFlags & D3D11_BIND_SHADER_RESOURCE)) { r->Release(); bad++; return false; }
    ID3D11Device* dev = nullptr;
    ctx->GetDevice(&dev);
    ID3D11ShaderResourceView* mine = nullptr;
    D3D11_SHADER_RESOURCE_VIEW_DESC sd{};
    sd.Format = vf; sd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D; sd.Texture2D.MostDetailedMip = 0; sd.Texture2D.MipLevels = 1;
    if (dev) { dev->CreateShaderResourceView(r, &sd, &mine); dev->Release(); }
    if (!mine) { r->Release(); bad++; return false; }
    if (g_srv) g_srv->Release();
    if (g_res) g_res->Release();
    g_res = r;   // keeps the reference taken by GetResource
    g_srv = mine;
    w = d.Width; h = d.Height;
    spdlog::info("[GIWater] depth {}x{} format {} kept", d.Width, d.Height, (int)d.Format);
    return true;
    }
}

// Before a dispatch: the lighting pass's depth (the copy of the main depth made before the water was drawn) and the main depth
// itself as the MinMax pass reads it (water included).
void FarCry5Stereo::giw_note_light(ID3D11DeviceContext* ctx)
{
    if (m_scope_call) return;
    if (const int i = find_slot(g_light, m_cur_cs); i >= 0) {
        if (keep_depth(ctx, g_light_slot[i].load(), g_depth_res, g_depth_srv, g_dw, g_dh, g_other)) spdlog::info("[GIWater] (that is the lighting pass's depth, before the water)");
    }
    if (const int i = find_slot(g_minmax, m_cur_cs); i >= 0) {
        if (keep_depth(ctx, g_minmax_slot[i].load(), g_main_res, g_main_srv, g_main_w, g_main_h, g_other)) spdlog::info("[GIWater] (that is the main depth, water included)");
    }
}

// After the mask builder's dispatch (mip 0 written; the game's own reductions to the coarser mips come next).
void FarCry5Stereo::giw_after_build(ID3D11DeviceContext* ctx)
{
    if (m_scope_call) return;
    const int i = find_slot(g_build, m_cur_cs);
    if (i < 0) return;
    if (!g_depth_srv || !g_main_srv) { g_no_depth++; return; }
    if (g_main_w != g_dw || g_main_h != g_dh) { g_other++; return; }
    const float start = g_start.load(), stop = g_stop.load();
    if (!(stop > start && start > 0.0f)) { g_no_range++; return; }
    const int frame = m_frame.load();
    const auto& ms  = mats();
    if (ms.frame < frame - 2) { g_no_eye++; return; }
    const float* ip = ms.repl[0];   // the eye's InvProjection (rows)
    const UINT bslot = g_build_slot[i].load();
    ID3D11UnorderedAccessView* game_uav = nullptr;
    ctx->CSGetUnorderedAccessViews(bslot, 1, &game_uav);
    if (!game_uav) { g_other++; return; }
    D3D11_UNORDERED_ACCESS_VIEW_DESC gud{};
    game_uav->GetDesc(&gud);
    ID3D11Resource* mask = nullptr;
    game_uav->GetResource(&mask);
    game_uav->Release();
    if (!mask || gud.ViewDimension != D3D11_UAV_DIMENSION_TEXTURE2D || gud.Texture2D.MipSlice != 0) { if (mask) mask->Release(); g_other++; return; }
    ID3D11Device* dev = nullptr;
    ctx->GetDevice(&dev);
    if (!dev) { mask->Release(); return; }
    if (!g_cs && !g_failed) {
        using CompileFn = HRESULT(WINAPI*)(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO*, ID3DInclude*, LPCSTR, LPCSTR, UINT, UINT, ID3DBlob**, ID3DBlob**);
        static auto compile_fn = reinterpret_cast<CompileFn>(GetProcAddress(LoadLibraryA("d3dcompiler_47.dll"), "D3DCompile"));
        ID3DBlob* code = nullptr;
        ID3DBlob* err  = nullptr;
        if (!compile_fn || FAILED(compile_fn(kGiWater, strlen(kGiWater), "giwater", nullptr, nullptr, "main", "cs_5_0", 0, 0, &code, &err))) {
            spdlog::error("[GIWater] shader failed: {}", err ? static_cast<const char*>(err->GetBufferPointer()) : "no D3DCompile");
            g_failed = true;
        } else {
            dev->CreateComputeShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &g_cs);
            D3D11_BUFFER_DESC bd{};
            bd.ByteWidth = sizeof(Cb); bd.Usage = D3D11_USAGE_DEFAULT; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
            dev->CreateBuffer(&bd, nullptr, &g_cb);
            if (!g_cs || !g_cb) g_failed = true;
        }
        if (code) code->Release();
        if (err) err->Release();
    }
    if (g_failed) { dev->Release(); mask->Release(); return; }
    if (mask != g_mask_res || !g_mask_uav) {
        if (g_mask_uav) g_mask_uav->Release();
        g_mask_uav = nullptr;
        g_mask_res = mask;
        ID3D11Texture2D* tex = nullptr;
        D3D11_TEXTURE2D_DESC d{};
        if (SUCCEEDED(mask->QueryInterface(IID_PPV_ARGS(&tex)))) { tex->GetDesc(&d); tex->Release(); }
        g_mw = d.Width; g_mh = d.Height;
        D3D11_UNORDERED_ACCESS_VIEW_DESC ud{};
        ud.Format = DXGI_FORMAT_R32_UINT; ud.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE2D; ud.Texture2D.MipSlice = 0;
        if (d.Format == DXGI_FORMAT_R32_TYPELESS || d.Format == DXGI_FORMAT_R32_UINT) dev->CreateUnorderedAccessView(mask, &ud, &g_mask_uav);
        spdlog::info("[GIWater] hidden-tile mask {}x{} format {} mips {}: {}", d.Width, d.Height, (int)d.Format, d.MipLevels, g_mask_uav ? "ready" : "not usable");
    }
    dev->Release();
    mask->Release();
    if (!g_mask_uav || g_mw == 0 || g_mh == 0) { g_other++; return; }
    const float cell = std::round(float(g_dw) / float(g_mw));
    if (!(cell >= 4.0f && cell <= 128.0f) || std::abs(float(g_dh) / cell - float(g_mh)) > 2.0f) { g_other++; return; }   // the depth and the mask must cover the same screen

    Cb cb{};
    for (int k = 0; k < 4; ++k) { cb.r2[k] = ip[2 * 4 + k]; cb.r3[k] = ip[3 * 4 + k]; }
    cb.start = start; cb.stop = stop; cb.mw = g_mw; cb.mh = g_mh; cb.dw = g_dw; cb.dh = g_dh; cb.cell = cell;
    call_orig<void>(m_update_sub_hook, 48, ctx, static_cast<ID3D11Resource*>(g_cb), 0u, static_cast<const D3D11_BOX*>(nullptr), static_cast<const void*>(&cb), 0u, 0u);

    // Save what the game had bound at b0, t0, u0 (its next dispatch binds its own, but nothing is left changed).
    ID3D11DeviceContext1* ctx1 = nullptr;
    ctx->QueryInterface(IID_PPV_ARGS(&ctx1));
    ID3D11Buffer* s_cb = nullptr;
    UINT s_first = 0, s_num = 0;
    if (ctx1) ctx1->CSGetConstantBuffers1(0, 1, &s_cb, &s_first, &s_num);
    else ctx->CSGetConstantBuffers(0, 1, &s_cb);
    ID3D11ShaderResourceView*  s_srv[2]{};
    ID3D11UnorderedAccessView* s_uav  = nullptr;
    ID3D11UnorderedAccessView* s_uavb = nullptr;
    ctx->CSGetShaderResources(0, 2, s_srv);
    ctx->CSGetUnorderedAccessViews(0, 1, &s_uav);
    if (bslot != 0) ctx->CSGetUnorderedAccessViews(bslot, 1, &s_uavb);

    ID3D11UnorderedAccessView* null_uav = nullptr;
    const UINT keep = UINT(-1);
    ctx->CSSetUnorderedAccessViews(0, 1, &null_uav, &keep);   // the game's mip 0 UAV off before ours on the same texture
    if (bslot != 0) ctx->CSSetUnorderedAccessViews(bslot, 1, &null_uav, &keep);
    ctx->CSSetConstantBuffers(0, 1, &g_cb);
    ID3D11ShaderResourceView* both[2]{ g_depth_srv, g_main_srv };
    ctx->CSSetShaderResources(0, 2, both);
    ctx->CSSetUnorderedAccessViews(0, 1, &g_mask_uav, &keep);
    call_orig<void>(m_cs_set_hook, 69, ctx, g_cs, static_cast<ID3D11ClassInstance* const*>(nullptr), 0u);
    call_orig<void>(m_dispatch_hook, 41, ctx, (g_mw + 7) / 8, (g_mh + 7) / 8, 1u);
    call_orig<void>(m_cs_set_hook, 69, ctx, m_cur_cs, static_cast<ID3D11ClassInstance* const*>(nullptr), 0u);

    ctx->CSSetUnorderedAccessViews(0, 1, &null_uav, &keep);
    if (bslot != 0) ctx->CSSetUnorderedAccessViews(bslot, 1, &s_uavb, &keep);
    ctx->CSSetUnorderedAccessViews(0, 1, &s_uav, &keep);
    ctx->CSSetShaderResources(0, 2, s_srv);
    if (ctx1 && s_cb) ctx1->CSSetConstantBuffers1(0, 1, &s_cb, &s_first, &s_num);
    else ctx->CSSetConstantBuffers(0, 1, &s_cb);
    if (s_uavb) s_uavb->Release();
    if (s_uav) s_uav->Release();
    for (auto* v : s_srv) if (v) v->Release();
    if (s_cb) s_cb->Release();
    if (ctx1) ctx1->Release();

    const uint64_t n = ++g_runs;
    static auto last = std::chrono::steady_clock::now();
    const auto  now  = std::chrono::steady_clock::now();
    if (n == 1 || now - last >= std::chrono::seconds(30)) {
        last = now;
        spdlog::info("[GIWater] light grid mask given the depth before the water: {} masks so far (mask {}x{}, depth {}x{}, cell {:.0f} px, layers {:.2f}..{:.0f} m); "
                     "not run: {} no depth yet, {} no layer range, {} no eye camera, {} other",
                     n, g_mw, g_mh, g_dw, g_dh, cell, start, stop, g_no_depth, g_no_range, g_no_eye, g_other);
    }
}
