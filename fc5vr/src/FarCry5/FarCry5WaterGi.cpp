// watergi (6 Dec 2026, black blinking on the water; research\2026-11-28_waterblink\README.md, Round 13).
// The water lighting pass (#F8AF0F67 and its variants) looks its ambient light up in the light grid (GIWorldVolumeCascadesR/G/B/V)
// at the water point pushed one cell along the rippled normal, then scales it: k = (n.z * 0.95) / max(luminance(light), 0),
// light *= max(k, 1). A cell with no light at all (an emptied tile the grid update has not refilled: R, G, B and V all zero) gives
// 0 * infinity = NaN there, and the pass's last max() turns the NaN into 0.000061: a near-black water pixel. Those are the bursts
// of "far darker than the bed" pixels of 30 Nov, alike in both eyes.
// Fix: for those passes only, the visibility volume (V) is replaced by a copy in which every cell with no light at all holds the
// value the game itself uses outside the grid, (0, 0, 0.25, 0.5): open sky. Every other cell is copied as is, so lit water does
// not change. Command watergi on|off (not saved, default on).
#include "FarCry5Stereo.h"
#include "FarCry5Record.h"

#include <d3dcompiler.h>
#include <windows.h>

#include <atomic>
#include <chrono>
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
    const char* kWaterGi = R"(
Texture3D<float4>   g_r : register(t0);   // GIWorldVolumeCascadesR
Texture3D<float4>   g_g : register(t1);   // GIWorldVolumeCascadesG
Texture3D<float4>   g_b : register(t2);   // GIWorldVolumeCascadesB
Texture3D<float4>   g_v : register(t3);   // GIWorldVolumeCascadesV
RWTexture3D<float4> g_out : register(u0); // the copy of V the water pass reads
[numthreads(4, 4, 4)]
void main(uint3 c : SV_DispatchThreadID)
{
    uint w, h, d;
    g_out.GetDimensions(w, h, d);
    if (c.x >= w || c.y >= h || c.z >= d) return;
    const int4   p = int4(c, 0);
    const float4 v = g_v.Load(p);
    const float4 s = abs(g_r.Load(p)) + abs(g_g.Load(p)) + abs(g_b.Load(p)) + abs(v);
    // No light at all in the cell: the game's own value for a point outside the grid (x, y, z, w) = (0, 0, 0.25, 0.5).
    g_out[c] = (s.x + s.y + s.z + s.w) > 0.0 ? v : float4(0.0, 0.0, 0.25, 0.5);
}
)";

    constexpr int kMax = 64;
    std::atomic<ID3D11ComputeShader*> g_water[kMax]{};   // the water lighting passes
    std::atomic<UINT>                 g_slots[kMax]{};   // R | G << 8 | B << 16 | V << 24

    ID3D11ComputeShader*       g_cs = nullptr;
    bool                       g_failed = false;
    ID3D11Texture3D*           g_tex = nullptr;
    ID3D11ShaderResourceView*  g_srv = nullptr;
    ID3D11UnorderedAccessView* g_uav = nullptr;
    UINT                       g_w = 0, g_h = 0, g_d = 0;
    uint64_t                   g_runs = 0, g_no_grid = 0, g_bad_grid = 0, g_no_tex = 0;

    int find_slot(ID3D11ComputeShader* cs)
    {
        if (!cs) return -1;
        for (int i = 0; i < kMax; ++i) if (g_water[i].load(std::memory_order_relaxed) == cs) return i;
        return -1;
    }

    // The size of a bound light grid volume (a 3D texture), or false.
    bool volume_size(ID3D11ShaderResourceView* srv, UINT& w, UINT& h, UINT& d)
    {
        if (!srv) return false;
        D3D11_SHADER_RESOURCE_VIEW_DESC sd{};
        srv->GetDesc(&sd);
        if (sd.ViewDimension != D3D11_SRV_DIMENSION_TEXTURE3D) return false;
        ID3D11Resource* r = nullptr;
        srv->GetResource(&r);
        if (!r) return false;
        ID3D11Texture3D* t = nullptr;
        D3D11_TEXTURE3D_DESC td{};
        const bool ok = SUCCEEDED(r->QueryInterface(IID_PPV_ARGS(&t)));
        if (ok) { t->GetDesc(&td); t->Release(); }
        r->Release();
        w = td.Width; h = td.Height; d = td.Depth;
        return ok && w > 0 && h > 0 && d > 0;
    }
}

// At compute shader creation (with its resource list: name, 0 texture / 1 UAV / 2 structured, slot).
void FarCry5Stereo::wgi_note_cs(ID3D11ComputeShader* cs, const std::string& names, const std::vector<std::tuple<std::string, int, UINT>>& res)
{
    UINT r = 255, g = 255, b = 255, v = 255;
    for (const auto& [n, t, s] : res) {
        if (t != 0 || s > 127) continue;
        if (n == "GIWorldVolumeCascadesR") r = s;
        else if (n == "GIWorldVolumeCascadesG") g = s;
        else if (n == "GIWorldVolumeCascadesB") b = s;
        else if (n == "GIWorldVolumeCascadesV") v = s;
    }
    const bool water = r != 255 && g != 255 && b != 255 && v != 255 && names.find("WaterTileOcclusionBuffer") != std::string::npos;
    int i = find_slot(cs);
    if (!water) {
        if (i >= 0) g_water[i] = nullptr;   // the address reused by another shader
        return;
    }
    if (i < 0) for (int k = 0; k < kMax && i < 0; ++k) { ID3D11ComputeShader* e = nullptr; if (g_water[k].compare_exchange_strong(e, cs)) i = k; }
    if (i < 0) { spdlog::warn("[WaterGI] {} lights the water but the table is full ({}): not covered", names.substr(0, 9), kMax); return; }
    g_slots[i] = r | (g << 8) | (b << 16) | (v << 24);
    spdlog::info("[WaterGI] {} lights the water (light grid t{} t{} t{}, visibility t{})", names.substr(0, 9), r, g, b, v);
}

// Before a dispatch of a water lighting pass: builds the copy of V with no empty cells and binds it in V's place.
FarCry5Stereo::WgiSaved FarCry5Stereo::wgi_before(ID3D11DeviceContext* ctx)
{
    WgiSaved out{};
    const int i = find_slot(m_cur_cs);
    if (i < 0) return out;
    const UINT packed = g_slots[i].load();
    const UINT slot[4]{ packed & 255u, (packed >> 8) & 255u, (packed >> 16) & 255u, (packed >> 24) & 255u };
    ID3D11ShaderResourceView* in[4]{};
    for (int k = 0; k < 4; ++k) ctx->CSGetShaderResources(slot[k], 1, &in[k]);
    auto release_in = [&] { for (auto*& s : in) { if (s) s->Release(); s = nullptr; } };
    if (!in[0] || !in[1] || !in[2] || !in[3]) { g_no_grid++; release_in(); return out; }
    UINT w = 0, h = 0, d = 0;
    bool same = volume_size(in[3], w, h, d);
    for (int k = 0; k < 3 && same; ++k) { UINT a = 0, b = 0, c = 0; same = volume_size(in[k], a, b, c) && a == w && b == h && c == d; }
    if (!same) { g_bad_grid++; release_in(); return out; }

    ID3D11Device* dev = nullptr;
    ctx->GetDevice(&dev);
    if (!dev) { release_in(); return out; }
    if (!g_cs && !g_failed) {
        using CompileFn = HRESULT(WINAPI*)(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO*, ID3DInclude*, LPCSTR, LPCSTR, UINT, UINT, ID3DBlob**, ID3DBlob**);
        static auto compile_fn = reinterpret_cast<CompileFn>(GetProcAddress(LoadLibraryA("d3dcompiler_47.dll"), "D3DCompile"));
        ID3DBlob* code = nullptr;
        ID3DBlob* err  = nullptr;
        if (!compile_fn || FAILED(compile_fn(kWaterGi, strlen(kWaterGi), "watergi", nullptr, nullptr, "main", "cs_5_0", 0, 0, &code, &err))) {
            spdlog::error("[WaterGI] shader failed: {}", err ? static_cast<const char*>(err->GetBufferPointer()) : "no D3DCompile");
            g_failed = true;
        } else {
            dev->CreateComputeShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &g_cs);
            if (!g_cs) g_failed = true;
        }
        if (code) code->Release();
        if (err) err->Release();
    }
    if (!g_failed && (!g_tex || g_w != w || g_h != h || g_d != d)) {
        if (g_srv) g_srv->Release();
        if (g_uav) g_uav->Release();
        if (g_tex) g_tex->Release();
        g_srv = nullptr; g_uav = nullptr; g_tex = nullptr;
        D3D11_TEXTURE3D_DESC td{};
        td.Width = w; td.Height = h; td.Depth = d; td.MipLevels = 1;
        td.Format = DXGI_FORMAT_R16G16B16A16_FLOAT; td.Usage = D3D11_USAGE_DEFAULT;
        td.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;
        if (SUCCEEDED(dev->CreateTexture3D(&td, nullptr, &g_tex)) && g_tex) {
            dev->CreateShaderResourceView(g_tex, nullptr, &g_srv);
            dev->CreateUnorderedAccessView(g_tex, nullptr, &g_uav);
        }
        g_w = w; g_h = h; g_d = d;
        const bool ok = g_tex && g_srv && g_uav;
        spdlog::info("[WaterGI] light grid {}x{}x{}: copy for the water {}", w, h, d, ok ? "ready" : "not created");
        if (!ok) g_failed = true;
    }
    dev->Release();
    if (g_failed || !g_cs || !g_srv || !g_uav) { g_no_tex++; release_in(); return out; }

    // Our own dispatch: R, G, B, V at t0..t3, the copy at u0. What the game had there is put back right after.
    ID3D11ShaderResourceView*  s_srv[4]{};
    ID3D11UnorderedAccessView* s_uav = nullptr;
    ctx->CSGetShaderResources(0, 4, s_srv);
    ctx->CSGetUnorderedAccessViews(0, 1, &s_uav);
    const UINT keep = UINT(-1);
    ctx->CSSetShaderResources(0, 4, in);
    ctx->CSSetUnorderedAccessViews(0, 1, &g_uav, &keep);
    call_orig<void>(m_cs_set_hook, 69, ctx, g_cs, static_cast<ID3D11ClassInstance* const*>(nullptr), 0u);
    call_orig<void>(m_dispatch_hook, 41, ctx, (w + 3) / 4, (h + 3) / 4, (d + 3) / 4);
    call_orig<void>(m_cs_set_hook, 69, ctx, m_cur_cs, static_cast<ID3D11ClassInstance* const*>(nullptr), 0u);
    ctx->CSSetUnorderedAccessViews(0, 1, &s_uav, &keep);   // the game's output back (ours is unbound by this)
    ctx->CSSetShaderResources(0, 4, s_srv);
    if (s_uav) s_uav->Release();
    for (auto* s : s_srv) if (s) s->Release();

    // The water pass reads the copy in V's place; the game's own V goes back after its dispatch (wgi_after).
    ctx->CSSetShaderResources(slot[3], 1, &g_srv);
    out.on   = true;
    out.slot = slot[3];
    out.srv  = in[3];   // keeps the reference; released in wgi_after
    in[3]    = nullptr;
    release_in();

    const uint64_t n = ++g_runs;
    static auto last = std::chrono::steady_clock::now();
    const auto  now  = std::chrono::steady_clock::now();
    if (n == 1 || now - last >= std::chrono::seconds(30)) {
        last = now;
        spdlog::info("[WaterGI] water passes given a light grid with no empty cells: {} so far (grid {}x{}x{}); "
                     "not run: {} no grid bound, {} grid not as expected, {} no copy",
                     n, w, h, d, g_no_grid, g_bad_grid, g_no_tex);
    }
    return out;
}

void FarCry5Stereo::wgi_after(ID3D11DeviceContext* ctx, WgiSaved& s)
{
    if (!s.on) return;
    ctx->CSSetShaderResources(s.slot, 1, &s.srv);
    if (s.srv) s.srv->Release();
    s.srv = nullptr;
    s.on  = false;
}
