// waterenv (6 Dec 2026, the water losing its sky reflection for a moment; research\2026-11-28_waterblink\README.md, Round 15).
// The water lighting pass (#F8AF0F67 and its variants) takes its reflection from the screen-space reflections where a ray hit
// something on screen (SSLRTexture, by its alpha) and from cube 0 of EnvironmentMapTexture (t1) everywhere else: the sky over
// open water. The game re-renders that environment map all the time (its cube face cameras come every frame). In the one real
// catch of this blink (30 Nov 12:33:15, left eye, pair 4167) the reflections of things on screen stayed while the sky part went
// out for one picture and came back over the next ones: the environment map, not the screen-space reflections.
// Fix: the water passes read a steadied copy of cube 0: each texel follows the game's map quickly when it gets brighter and
// slowly when it gets darker, so a map that goes dark for a few pictures does not reach the water. Proof either way, in the log:
// the game's own map is measured every picture (its smallest mip, six faces) and each drop of a face under half its usual
// brightness is written as a [WaterEnv] line. Command waterenv on|off (not saved, default on).
#include "FarCry5Stereo.h"
#include "FarCry5Record.h"

#include <d3dcompiler.h>
#include <windows.h>

#include <algorithm>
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
    const char* kBlend = R"(
Texture2DArray<float4>   g_game : register(t0);   // the game's environment map, cube 0, one mip (six faces)
Texture2DArray<float4>   g_prev : register(t1);   // the steadied copy as it was, the same mip
RWTexture2DArray<float4> g_out  : register(u0);   // the steadied copy, the same mip
cbuffer P : register(b0) { float up; float down; float first; float pad; };
[numthreads(8, 8, 1)]
void main(uint3 c : SV_DispatchThreadID)
{
    uint w, h, n;
    g_out.GetDimensions(w, h, n);
    if (c.x >= w || c.y >= h || c.z >= n) return;
    const int4 p = int4(c, 0);
    float4 g = g_game.Load(p);
    const float4 o = g_prev.Load(p);
    const bool g_ok = all(g == g) && all(abs(g) < 1e30);
    const bool o_ok = all(o == o) && all(abs(o) < 1e30);
    if (!g_ok) g = o_ok ? o : float4(0.0, 0.0, 0.0, 1.0);
    if (first > 0.5 || !o_ok) { g_out[c] = g; return; }
    const float3 k = float3(0.2126, 0.7152, 0.0722);
    g_out[c] = lerp(o, g, dot(g.rgb, k) < dot(o.rgb, k) ? down : up);
}
)";
    const char* kLum = R"(
Texture2DArray<float4> g_game : register(t0);   // the game's environment map, cube 0, its smallest mip
RWTexture2D<float>     g_lum  : register(u0);   // 6 x 1: each face's brightness
[numthreads(6, 1, 1)]
void main(uint3 c : SV_DispatchThreadID)
{
    uint w, h, n, m;
    g_game.GetDimensions(0, w, h, n, m);
    float3 s = float3(0.0, 0.0, 0.0);
    [loop] for (uint y = 0; y < h; ++y) { [loop] for (uint x = 0; x < w; ++x) s += g_game.Load(int4(x, y, c.x, 0)).rgb; }
    g_lum[uint2(c.x, 0)] = dot(s, float3(0.2126, 0.7152, 0.0722)) / max(1.0, float(w * h));
}
)";

    struct Cb { float up, down, first, pad; };

    constexpr int  kMax  = 64;
    constexpr UINT kMips = 12;
    std::atomic<ID3D11ComputeShader*> g_water[kMax]{};   // the water lighting passes
    std::atomic<UINT>                 g_slot[kMax]{};    // EnvironmentMapTexture's slot

    ID3D11ComputeShader*       g_cs_blend = nullptr;
    ID3D11ComputeShader*       g_cs_lum   = nullptr;
    ID3D11Buffer*              g_cb       = nullptr;
    bool                       g_failed   = false;

    // The game's environment map, cube 0, one mip each, as 2D arrays. A few are kept: the game may swap between textures.
    struct GameViews { ID3D11Resource* res{ nullptr }; DXGI_FORMAT fmt{ DXGI_FORMAT_UNKNOWN }; UINT face0{ 0 }, mip0{ 0 }, mips{ 0 }; ID3D11ShaderResourceView* mip[kMips]{}; uint64_t used{ 0 }; };
    GameViews                  g_gv[4];                  // res held
    uint64_t                   g_gv_clock = 0;
    int                        g_gv_made = 0;
    ID3D11Texture2D*           g_tex[2]{};               // the steadied copy, two states (read one, write the other)
    ID3D11ShaderResourceView*  g_cube[2]{};              // as the water pass reads it (a cube array of one cube)
    ID3D11ShaderResourceView*  g_mip_srv[2][kMips]{};
    ID3D11UnorderedAccessView* g_mip_uav[2][kMips]{};
    UINT                       g_w = 0, g_h = 0, g_mips = 0;
    int                        g_cur = 0;                // the state holding the latest copy
    bool                       g_have = false;           // the copy holds a picture
    int                        g_last_frame = -1000;

    ID3D11Texture2D*           g_lum_tex = nullptr;      // 6 x 1 R32F, written by kLum
    ID3D11UnorderedAccessView* g_lum_uav = nullptr;
    ID3D11Texture2D*           g_stage[4]{};             // read-back copies
    int                        g_stage_frame[4]{ -1, -1, -1, -1 };
    bool                       g_stage_busy[4]{};

    // The game's map as read back: each face against its own usual brightness.
    double   g_usual[6]{};
    bool     g_usual_set = false;
    int      g_drop_start = -1, g_drop_len = 0, g_drop_face = -1;
    double   g_drop_low = 1.0;
    double   g_low30 = 1.0;
    int      g_low30_face = -1;
    float    g_now[6]{};
    uint64_t g_runs = 0, g_binds = 0, g_reads = 0, g_drops = 0, g_no_map = 0, g_bad_map = 0, g_no_copy = 0;
    int      g_drop_lines = 0;

    int find_slot(ID3D11ComputeShader* cs)
    {
        if (!cs) return -1;
        for (int i = 0; i < kMax; ++i) if (g_water[i].load(std::memory_order_relaxed) == cs) return i;
        return -1;
    }
    template <typename T> void drop_ref(T*& p) { if (p) p->Release(); p = nullptr; }

    void free_copies()
    {
        for (int k = 0; k < 2; ++k) {
            for (auto*& v : g_mip_srv[k]) drop_ref(v);
            for (auto*& v : g_mip_uav[k]) drop_ref(v);
            drop_ref(g_cube[k]);
            drop_ref(g_tex[k]);
        }
        g_have = false;
        g_mips = 0;
    }

    ID3D11ComputeShader* compile(ID3D11Device* dev, const char* src, const char* name)
    {
        using CompileFn = HRESULT(WINAPI*)(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO*, ID3DInclude*, LPCSTR, LPCSTR, UINT, UINT, ID3DBlob**, ID3DBlob**);
        static auto compile_fn = reinterpret_cast<CompileFn>(GetProcAddress(LoadLibraryA("d3dcompiler_47.dll"), "D3DCompile"));
        ID3DBlob* code = nullptr;
        ID3DBlob* err  = nullptr;
        ID3D11ComputeShader* cs = nullptr;
        if (!compile_fn || FAILED(compile_fn(src, strlen(src), name, nullptr, nullptr, "main", "cs_5_0", 0, 0, &code, &err))) {
            spdlog::error("[WaterEnv] shader {} failed: {}", name, err ? static_cast<const char*>(err->GetBufferPointer()) : "no D3DCompile");
        } else {
            dev->CreateComputeShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &cs);
        }
        if (code) code->Release();
        if (err) err->Release();
        return cs;
    }

    // The views of the game's environment map now bound, and the steadied copies of its size. Null when it is not a cube map
    // this can follow.
    GameViews* make_copies(ID3D11Device* dev, ID3D11ShaderResourceView* game)
    {
        D3D11_SHADER_RESOURCE_VIEW_DESC sd{};
        game->GetDesc(&sd);
        UINT face0 = 0, mip0 = 0, view_mips = 0;
        if (sd.ViewDimension == D3D11_SRV_DIMENSION_TEXTURECUBEARRAY) {
            face0 = sd.TextureCubeArray.First2DArrayFace; mip0 = sd.TextureCubeArray.MostDetailedMip; view_mips = sd.TextureCubeArray.MipLevels;
        } else if (sd.ViewDimension == D3D11_SRV_DIMENSION_TEXTURECUBE) {
            mip0 = sd.TextureCube.MostDetailedMip; view_mips = sd.TextureCube.MipLevels;
        } else {
            return nullptr;
        }
        ID3D11Resource* res = nullptr;
        game->GetResource(&res);
        if (!res) return nullptr;
        GameViews* gv = nullptr;
        for (auto& e : g_gv) if (e.res == res && e.fmt == sd.Format && e.face0 == face0 && e.mip0 == mip0) gv = &e;
        if (gv && gv->mips == g_mips && g_tex[0] && g_tex[1]) {
            res->Release();
            gv->used = ++g_gv_clock;
            return gv;
        }
        ID3D11Texture2D* tex = nullptr;
        D3D11_TEXTURE2D_DESC td{};
        if (SUCCEEDED(res->QueryInterface(IID_PPV_ARGS(&tex))) && tex) { tex->GetDesc(&td); tex->Release(); }
        if (td.Width == 0 || td.Height == 0 || td.SampleDesc.Count != 1 || td.ArraySize < face0 + 6 || mip0 >= td.MipLevels) { res->Release(); return nullptr; }
        const UINT mips = std::min({ view_mips == UINT(-1) ? td.MipLevels - mip0 : view_mips, td.MipLevels - mip0, kMips });
        const UINT w = std::max(1u, td.Width >> mip0), h = std::max(1u, td.Height >> mip0);
        if (mips == 0) { res->Release(); return nullptr; }
        if (!gv) {
            gv = &g_gv[0];
            for (auto& e : g_gv) if (e.used < gv->used) gv = &e;   // the one unused for longest
            for (auto*& v : gv->mip) drop_ref(v);
            drop_ref(gv->res);
            gv->res = res;   // keeps the reference taken by GetResource
            gv->fmt = sd.Format; gv->face0 = face0; gv->mip0 = mip0; gv->mips = mips;
            bool ok = true;
            for (UINT m = 0; m < mips && ok; ++m) {
                D3D11_SHADER_RESOURCE_VIEW_DESC vd{};
                vd.Format = sd.Format; vd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
                vd.Texture2DArray.MostDetailedMip = mip0 + m; vd.Texture2DArray.MipLevels = 1; vd.Texture2DArray.FirstArraySlice = face0; vd.Texture2DArray.ArraySize = 6;
                ok = SUCCEEDED(dev->CreateShaderResourceView(res, &vd, &gv->mip[m])) && gv->mip[m];
            }
            if (++g_gv_made <= 12) {
                spdlog::info("[WaterEnv] the game's environment map {}: {}x{}, {} mips from mip {}, format {}, {} faces in the texture, first face {}: views {}",
                             (void*)res, w, h, mips, mip0, (int)sd.Format, td.ArraySize, face0, ok ? "ready" : "not created");
            }
            if (!ok) {
                for (auto*& v : gv->mip) drop_ref(v);
                drop_ref(gv->res);
                gv->mips = 0;
                return nullptr;
            }
        } else {
            res->Release();
        }
        gv->used = ++g_gv_clock;
        if (g_tex[0] && g_tex[1] && w == g_w && h == g_h && mips == g_mips) return gv;
        free_copies();
        g_w = w; g_h = h; g_mips = mips;
        bool ok = true;
        for (int k = 0; k < 2 && ok; ++k) {
            D3D11_TEXTURE2D_DESC cd{};
            cd.Width = w; cd.Height = h; cd.MipLevels = mips; cd.ArraySize = 6; cd.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
            cd.SampleDesc.Count = 1; cd.Usage = D3D11_USAGE_DEFAULT; cd.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;
            cd.MiscFlags = D3D11_RESOURCE_MISC_TEXTURECUBE;
            ok = SUCCEEDED(dev->CreateTexture2D(&cd, nullptr, &g_tex[k])) && g_tex[k];
            if (!ok) break;
            D3D11_SHADER_RESOURCE_VIEW_DESC cv{};
            cv.Format = cd.Format; cv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBEARRAY;
            cv.TextureCubeArray.MostDetailedMip = 0; cv.TextureCubeArray.MipLevels = mips; cv.TextureCubeArray.First2DArrayFace = 0; cv.TextureCubeArray.NumCubes = 1;
            ok = SUCCEEDED(dev->CreateShaderResourceView(g_tex[k], &cv, &g_cube[k])) && g_cube[k];
            for (UINT m = 0; m < mips && ok; ++m) {
                D3D11_SHADER_RESOURCE_VIEW_DESC vd{};
                vd.Format = cd.Format; vd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
                vd.Texture2DArray.MostDetailedMip = m; vd.Texture2DArray.MipLevels = 1; vd.Texture2DArray.FirstArraySlice = 0; vd.Texture2DArray.ArraySize = 6;
                D3D11_UNORDERED_ACCESS_VIEW_DESC ud{};
                ud.Format = cd.Format; ud.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE2DARRAY;
                ud.Texture2DArray.MipSlice = m; ud.Texture2DArray.FirstArraySlice = 0; ud.Texture2DArray.ArraySize = 6;
                ok = SUCCEEDED(dev->CreateShaderResourceView(g_tex[k], &vd, &g_mip_srv[k][m])) && g_mip_srv[k][m] &&
                     SUCCEEDED(dev->CreateUnorderedAccessView(g_tex[k], &ud, &g_mip_uav[k][m])) && g_mip_uav[k][m];
            }
        }
        spdlog::info("[WaterEnv] steadied copy for the water, {}x{} with {} mips: {}", w, h, mips, ok ? "ready" : "not created");
        if (!ok) { free_copies(); return nullptr; }
        g_cur = 0;
        return gv;
    }

    // One read-back of the game's map (six faces' brightness) against each face's usual brightness.
    void note_faces(const float* f, int frame)
    {
        g_reads++;
        double low = 1.0;
        int    low_face = -1;
        bool   finite = true;
        for (int k = 0; k < 6; ++k) {
            g_now[k] = f[k];
            if (!std::isfinite(f[k])) { finite = false; continue; }
            if (!g_usual_set) g_usual[k] = f[k];
            const double r = g_usual[k] > 1e-9 ? double(f[k]) / g_usual[k] : 1.0;
            if (r < low) { low = r; low_face = k; }
        }
        g_usual_set = true;
        if (!finite) { low = 0.0; low_face = -1; }
        if (low < g_low30) { g_low30 = low; g_low30_face = low_face; }
        if (low < 0.5) {
            if (g_drop_len == 0) { g_drop_start = frame; g_drop_low = low; g_drop_face = low_face; }
            if (low < g_drop_low) { g_drop_low = low; g_drop_face = low_face; }
            g_drop_len++;
            if (g_drop_len == 600) for (int k = 0; k < 6; ++k) if (std::isfinite(f[k])) g_usual[k] = f[k];   // a lasting change (a new place, night): the new usual
        } else {
            if (g_drop_len > 0 && g_drop_len < 600) {
                g_drops++;
                if (g_drop_lines < 200) {
                    g_drop_lines++;
                    spdlog::info("[WaterEnv] the game's environment map dropped: face {} down to {:.0f} % of its usual brightness, {} pictures read from frame {} (eye {}){}",
                                 g_drop_face, g_drop_low * 100.0, g_drop_len, g_drop_start, g_drop_start & 1, g_drop_face < 0 ? " (a value not finite)" : "");
                }
            }
            g_drop_len = 0;
            for (int k = 0; k < 6; ++k) g_usual[k] += 0.02 * (double(f[k]) - g_usual[k]);
        }
    }
}

// At compute shader creation (with its resource list: name, 0 texture / 1 UAV / 2 structured, slot).
void FarCry5Stereo::wev_note_cs(ID3D11ComputeShader* cs, const std::string& names, const std::vector<std::tuple<std::string, int, UINT>>& res)
{
    UINT env = 255;
    for (const auto& [n, t, s] : res) if (t == 0 && s < 128 && n == "EnvironmentMapTexture") env = s;
    const bool water = env != 255 && names.find("WaterTileOcclusionBuffer") != std::string::npos;
    int i = find_slot(cs);
    if (!water) {
        if (i >= 0) g_water[i] = nullptr;   // the address reused by another shader
        return;
    }
    if (i < 0) for (int k = 0; k < kMax && i < 0; ++k) { ID3D11ComputeShader* e = nullptr; if (g_water[k].compare_exchange_strong(e, cs)) i = k; }
    if (i < 0) return;
    g_slot[i] = env;
}

// Before a dispatch of a water lighting pass: brings the steadied copy up to date (once a frame) and binds it in the map's place.
FarCry5Stereo::WgiSaved FarCry5Stereo::wev_before(ID3D11DeviceContext* ctx)
{
    WgiSaved out{};
    const int i = find_slot(m_cur_cs);
    if (i < 0) return out;
    const UINT slot = g_slot[i].load();
    ID3D11ShaderResourceView* game = nullptr;
    ctx->CSGetShaderResources(slot, 1, &game);
    if (!game) { g_no_map++; return out; }
    ID3D11Device* dev = nullptr;
    ctx->GetDevice(&dev);
    if (!dev) { game->Release(); return out; }
    if (!g_failed && (!g_cs_blend || !g_cs_lum || !g_cb)) {
        if (!g_cs_blend) g_cs_blend = compile(dev, kBlend, "waterenv");
        if (!g_cs_lum) g_cs_lum = compile(dev, kLum, "waterenvlum");
        if (!g_cb) {
            D3D11_BUFFER_DESC bd{};
            bd.ByteWidth = sizeof(Cb); bd.Usage = D3D11_USAGE_DEFAULT; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
            dev->CreateBuffer(&bd, nullptr, &g_cb);
        }
        if (!g_lum_tex) {
            D3D11_TEXTURE2D_DESC ld{};
            ld.Width = 6; ld.Height = 1; ld.MipLevels = 1; ld.ArraySize = 1; ld.Format = DXGI_FORMAT_R32_FLOAT; ld.SampleDesc.Count = 1;
            ld.Usage = D3D11_USAGE_DEFAULT; ld.BindFlags = D3D11_BIND_UNORDERED_ACCESS;
            if (SUCCEEDED(dev->CreateTexture2D(&ld, nullptr, &g_lum_tex)) && g_lum_tex) dev->CreateUnorderedAccessView(g_lum_tex, nullptr, &g_lum_uav);
            ld.Usage = D3D11_USAGE_STAGING; ld.BindFlags = 0; ld.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            for (auto*& s : g_stage) dev->CreateTexture2D(&ld, nullptr, &s);
        }
        if (!g_cs_blend || !g_cs_lum || !g_cb) g_failed = true;
    }
    GameViews* gv = g_failed ? nullptr : make_copies(dev, game);
    dev->Release();
    const bool usable = gv != nullptr && gv->mips == g_mips;
    if (!usable) { if (g_failed) g_no_copy++; else g_bad_map++; game->Release(); return out; }

    const int frame = m_frame.load();
    if (frame != g_last_frame || !g_have) {
        const bool first = !g_have || frame - g_last_frame > 20 || frame < g_last_frame;   // nothing kept, or the water was out of sight: start from the game's map
        g_last_frame = frame;
        const Cb cb{ 0.25f, 0.04f, first ? 1.0f : 0.0f, 0.0f };
        call_orig<void>(m_update_sub_hook, 48, ctx, static_cast<ID3D11Resource*>(g_cb), 0u, static_cast<const D3D11_BOX*>(nullptr), static_cast<const void*>(&cb), 0u, 0u);

        // Our own dispatches use b0, t0, t1, u0. What the game had there is put back right after.
        ID3D11DeviceContext1* ctx1 = nullptr;
        ctx->QueryInterface(IID_PPV_ARGS(&ctx1));
        ID3D11Buffer* s_cb = nullptr;
        UINT s_first = 0, s_num = 0;
        if (ctx1) ctx1->CSGetConstantBuffers1(0, 1, &s_cb, &s_first, &s_num);
        else ctx->CSGetConstantBuffers(0, 1, &s_cb);
        ID3D11ShaderResourceView*  s_srv[2]{};
        ID3D11UnorderedAccessView* s_uav = nullptr;
        ctx->CSGetShaderResources(0, 2, s_srv);
        ctx->CSGetUnorderedAccessViews(0, 1, &s_uav);
        const UINT keep = UINT(-1);
        ID3D11ShaderResourceView*  null_srv[2]{};
        ID3D11UnorderedAccessView* null_uav = nullptr;

        const int from = g_cur, to = g_cur ^ 1;
        ctx->CSSetConstantBuffers(0, 1, &g_cb);
        call_orig<void>(m_cs_set_hook, 69, ctx, g_cs_blend, static_cast<ID3D11ClassInstance* const*>(nullptr), 0u);
        for (UINT m = 0; m < g_mips; ++m) {
            ID3D11ShaderResourceView* in[2]{ gv->mip[m], g_mip_srv[from][m] };
            ctx->CSSetUnorderedAccessViews(0, 1, &null_uav, &keep);
            ctx->CSSetShaderResources(0, 2, in);
            ctx->CSSetUnorderedAccessViews(0, 1, &g_mip_uav[to][m], &keep);
            call_orig<void>(m_dispatch_hook, 41, ctx, (std::max(1u, g_w >> m) + 7) / 8, (std::max(1u, g_h >> m) + 7) / 8, 6u);
        }
        g_cur  = to;
        g_have = true;
        g_runs++;

        // The game's own map, measured: its smallest mip's six faces into a 6 x 1 texture, read back a frame or more later.
        const bool immediate = !fc5::rec::is_deferred(ctx) && ctx->GetType() == D3D11_DEVICE_CONTEXT_IMMEDIATE;
        if (immediate && g_lum_uav && g_mips > 0) {
            ID3D11ShaderResourceView* in[2]{ gv->mip[g_mips - 1], nullptr };
            ctx->CSSetUnorderedAccessViews(0, 1, &null_uav, &keep);
            ctx->CSSetShaderResources(0, 2, in);
            ctx->CSSetUnorderedAccessViews(0, 1, &g_lum_uav, &keep);
            call_orig<void>(m_cs_set_hook, 69, ctx, g_cs_lum, static_cast<ID3D11ClassInstance* const*>(nullptr), 0u);
            call_orig<void>(m_dispatch_hook, 41, ctx, 1u, 1u, 1u);
        }
        call_orig<void>(m_cs_set_hook, 69, ctx, m_cur_cs, static_cast<ID3D11ClassInstance* const*>(nullptr), 0u);
        ctx->CSSetUnorderedAccessViews(0, 1, &null_uav, &keep);
        ctx->CSSetShaderResources(0, 2, null_srv);
        ctx->CSSetUnorderedAccessViews(0, 1, &s_uav, &keep);
        ctx->CSSetShaderResources(0, 2, s_srv);
        if (ctx1 && s_cb) ctx1->CSSetConstantBuffers1(0, 1, &s_cb, &s_first, &s_num);
        else ctx->CSSetConstantBuffers(0, 1, &s_cb);
        if (s_uav) s_uav->Release();
        for (auto* s : s_srv) if (s) s->Release();
        if (s_cb) s_cb->Release();
        if (ctx1) ctx1->Release();

        if (immediate && g_lum_uav) {
            // Read-backs that are done (oldest first), then this frame's copy into a free one.
            for (int pass = 0; pass < 4; ++pass) {
                int k = -1;
                for (int j = 0; j < 4; ++j) if (g_stage_busy[j] && g_stage[j] && g_stage_frame[j] != frame && (k < 0 || g_stage_frame[j] < g_stage_frame[k])) k = j;
                if (k < 0) break;
                D3D11_MAPPED_SUBRESOURCE mp{};
                const HRESULT hr = call_orig<HRESULT>(m_map_hook, 14, ctx, static_cast<ID3D11Resource*>(g_stage[k]), 0u, D3D11_MAP_READ, UINT(D3D11_MAP_FLAG_DO_NOT_WAIT), &mp);
                if (hr == DXGI_ERROR_WAS_STILL_DRAWING) break;
                g_stage_busy[k] = false;
                if (FAILED(hr) || !mp.pData) continue;
                float f[6];
                std::memcpy(f, mp.pData, sizeof(f));
                call_orig<void>(m_unmap_hook, 15, ctx, static_cast<ID3D11Resource*>(g_stage[k]), 0u);
                note_faces(f, g_stage_frame[k]);
            }
            for (int j = 0; j < 4; ++j) {
                if (g_stage_busy[j] || !g_stage[j]) continue;
                ctx->CopyResource(g_stage[j], g_lum_tex);
                g_stage_busy[j]  = true;
                g_stage_frame[j] = frame;
                break;
            }
        }
    }

    // The water pass reads the steadied copy in the map's place; the game's own goes back after its dispatch (wgi_after).
    ctx->CSSetShaderResources(slot, 1, &g_cube[g_cur]);
    out.on   = true;
    out.slot = slot;
    out.srv  = game;   // keeps the reference; released in wgi_after

    const uint64_t n = ++g_binds;
    static auto last = std::chrono::steady_clock::now();
    const auto  now  = std::chrono::steady_clock::now();
    if (n == 1 || now - last >= std::chrono::seconds(30)) {
        last = now;
        spdlog::info("[WaterEnv] water passes given the steadied environment map: {} so far ({} updates); the game's map read back {} times, {} drops so far (a face under 50 % of "
                     "its usual brightness, each also a line above); lowest since the last line {:.0f} % (face {}); faces now {:.4g} {:.4g} {:.4g} {:.4g} {:.4g} {:.4g}; "
                     "not run: {} no map bound, {} map not a cube this follows, {} no copy",
                     n, g_runs, g_reads, g_drops, g_low30 * 100.0, g_low30_face, g_now[0], g_now[1], g_now[2], g_now[3], g_now[4], g_now[5], g_no_map, g_bad_map, g_no_copy);
        g_low30 = 1.0;
        g_low30_face = -1;
    }
    return out;
}
