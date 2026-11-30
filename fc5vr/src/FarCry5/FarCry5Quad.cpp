#include "FarCry5Quad.h"

#include <windows.h>
#include <d3dcompiler.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>

#include <spdlog/spdlog.h>

// quadviews stage 2: keeping the pictures and laying the centre view into the kept eye image (see FarCry5Quad.h).
namespace fc5::quad
{
    namespace
    {
        struct Tex
        {
            ID3D11Texture2D*          tex{ nullptr };
            ID3D11ShaderResourceView* srv{ nullptr };
            UINT                      w{ 0 }, h{ 0 };
            DXGI_FORMAT               fmt{ DXGI_FORMAT_UNKNOWN };
            void release()
            {
                if (srv) srv->Release();
                if (tex) tex->Release();
                srv = nullptr;
                tex = nullptr;
                w = h = 0;
                fmt = DXGI_FORMAT_UNKNOWN;
            }
        };
        Tex                       g_pre[2], g_pic[2], g_tmp;   // [eye]
        bool                      g_pre_ok[2]{}, g_pic_ok[2]{};
        ID3D11ComputeShader*      g_cs     = nullptr;
        ID3D11Buffer*             g_cb     = nullptr;
        ID3D11SamplerState*       g_lin    = nullptr;
        bool                      g_failed = false;
        ID3D11UnorderedAccessView* g_uav[2]{};
        ID3D11Texture2D*          g_uav_of[2]{};
        uint64_t                  g_composes = 0, g_skipped = 0, g_captures = 0;

        DXGI_FORMAT typed(DXGI_FORMAT f)
        {
            switch (f) {
            case DXGI_FORMAT_R8G8B8A8_TYPELESS: return DXGI_FORMAT_R8G8B8A8_UNORM;
            case DXGI_FORMAT_B8G8R8A8_TYPELESS: return DXGI_FORMAT_B8G8R8A8_UNORM;
            case DXGI_FORMAT_R10G10B10A2_TYPELESS: return DXGI_FORMAT_R10G10B10A2_UNORM;
            case DXGI_FORMAT_R16G16B16A16_TYPELESS: return DXGI_FORMAT_R16G16B16A16_FLOAT;
            default: return f;
            }
        }

        // A copy target of src's size (or w x h, a corner of it) and format, with a view to sample it.
        bool fit(ID3D11Device* dev, Tex& t, ID3D11Texture2D* src, UINT w = 0, UINT h = 0)
        {
            D3D11_TEXTURE2D_DESC d{};
            src->GetDesc(&d);
            if (d.SampleDesc.Count != 1 || d.ArraySize != 1) return false;
            if (w > 0 && h > 0 && w <= d.Width && h <= d.Height) {
                d.Width     = w;
                d.Height    = h;
                d.MipLevels = 1;
            }
            if (t.tex && t.w == d.Width && t.h == d.Height && t.fmt == d.Format) return true;
            t.release();
            D3D11_TEXTURE2D_DESC n = d;
            n.MipLevels      = 1;
            n.Usage          = D3D11_USAGE_DEFAULT;
            n.BindFlags      = D3D11_BIND_SHADER_RESOURCE;
            n.CPUAccessFlags = 0;
            n.MiscFlags      = 0;
            if (d.MipLevels != 1) return false;   // CopyResource needs the same mip count
            if (FAILED(dev->CreateTexture2D(&n, nullptr, &t.tex))) { t.tex = nullptr; return false; }
            D3D11_SHADER_RESOURCE_VIEW_DESC vd{};
            vd.Format              = typed(d.Format);
            vd.ViewDimension       = D3D11_SRV_DIMENSION_TEXTURE2D;
            vd.Texture2D.MipLevels = 1;
            if (FAILED(dev->CreateShaderResourceView(t.tex, &vd, &t.srv))) { t.release(); return false; }
            t.w   = d.Width;
            t.h   = d.Height;
            t.fmt = d.Format;
            spdlog::info("[Quad] picture {}x{} format {} kept", d.Width, d.Height, (int)d.Format);
            return true;
        }

        const char* kSrc = R"(
Texture2D<float4> g_f : register(t0);
Texture2D<float4> g_p : register(t1);
Texture2D<float4> g_i : register(t2);
SamplerState      g_s : register(s0);
RWTexture2D<unorm float4> g_o : register(u0);
cbuffer C : register(b0) { float4 g_rect; float4 g_prm; float4 g_px; };
[numthreads(8, 8, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
    uint2  p  = id.xy + uint2(g_px.xy);
    float2 uv = (float2(p) + 0.5) * g_px.zw;
    float2 sz = g_rect.zw - g_rect.xy;
    float2 q  = (uv - g_rect.xy) / sz;
    if (any(q < 0.0) || any(q > 1.0)) return;
    float  e  = 2.0 * min(min(q.x, 1.0 - q.x), min(q.y, 1.0 - q.y));
    float  w  = saturate(e / max(g_prm.x, 1e-4));
    float4 f  = g_f[p];
    float4 pr = g_p.SampleLevel(g_s, uv, 0);
    float2 d  = 0.25 * g_px.zw / sz;
    float4 c  = 0.25 * (g_i.SampleLevel(g_s, q + float2(-d.x, -d.y), 0) + g_i.SampleLevel(g_s, q + float2(d.x, -d.y), 0) +
                        g_i.SampleLevel(g_s, q + float2(-d.x, d.y), 0) + g_i.SampleLevel(g_s, q + float2(d.x, d.y), 0));
    float3 hud = f.rgb - pr.rgb;
    float  hud_amt = saturate(max(max(abs(hud.r), abs(hud.g)), abs(hud.b)) * 4.0);
    float3 o = lerp(f.rgb, hud_amt < 0.05 ? c.rgb : lerp(c.rgb + hud, f.rgb, hud_amt), w);
    if (g_prm.y > 0.5) o = lerp(o, float3(0.1, 0.9, 0.1), 0.15 * w);
    g_o[p] = float4(saturate(o), f.a);
}
)";

        bool init(ID3D11Device* dev)
        {
            if (g_cs || g_failed) return g_cs != nullptr;
            using CompileFn = HRESULT(WINAPI*)(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO*, ID3DInclude*, LPCSTR, LPCSTR, UINT, UINT, ID3DBlob**, ID3DBlob**);
            auto      fn  = reinterpret_cast<CompileFn>(GetProcAddress(LoadLibraryA("d3dcompiler_47.dll"), "D3DCompile"));
            ID3DBlob *cs = nullptr, *err = nullptr;
            bool      ok  = fn && SUCCEEDED(fn(kSrc, std::strlen(kSrc), "fc5quad", nullptr, nullptr, "main", "cs_5_0", 0, 0, &cs, &err));
            if (!ok && err) spdlog::error("[Quad] compose shader: {}", static_cast<const char*>(err->GetBufferPointer()));
            ok = ok && SUCCEEDED(dev->CreateComputeShader(cs->GetBufferPointer(), cs->GetBufferSize(), nullptr, &g_cs));
            if (cs) cs->Release();
            if (err) err->Release();
            D3D11_BUFFER_DESC bd{};
            bd.ByteWidth = 48;
            bd.Usage     = D3D11_USAGE_DEFAULT;
            bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
            ok           = ok && SUCCEEDED(dev->CreateBuffer(&bd, nullptr, &g_cb));
            D3D11_SAMPLER_DESC sd{};
            sd.Filter   = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
            sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
            sd.MaxLOD   = D3D11_FLOAT32_MAX;
            ok          = ok && SUCCEEDED(dev->CreateSamplerState(&sd, &g_lin));
            if (!ok) {
                g_failed = true;
                spdlog::error("[Quad] the centre view's compose could not be made: no centre views this run");
            }
            return ok;
        }
    }

    bool keep_pre(ID3D11DeviceContext* ctx, ID3D11Texture2D* hi, int eye)
    {
        if (eye < 0 || eye > 1) return false;
        g_pre_ok[eye] = false;
        if (!ctx || !hi) return false;
        ID3D11Device* dev = nullptr;
        ctx->GetDevice(&dev);
        if (!dev) return false;
        const bool ok = fit(dev, g_pre[eye], hi);
        dev->Release();
        if (!ok) return false;
        ctx->CopyResource(g_pre[eye].tex, hi);
        g_pre_ok[eye] = true;
        return true;
    }

    bool capture(ID3D11DeviceContext* ctx, ID3D11Resource* src, int eye, UINT w, UINT h)
    {
        if (eye < 0 || eye > 1) return false;
        g_pic_ok[eye] = false;
        if (!ctx || !src) return false;
        D3D11_RESOURCE_DIMENSION dim{};
        src->GetType(&dim);
        if (dim != D3D11_RESOURCE_DIMENSION_TEXTURE2D) return false;
        D3D11_TEXTURE2D_DESC sd{};
        static_cast<ID3D11Texture2D*>(src)->GetDesc(&sd);
        const bool corner = w > 0 && h > 0 && w <= sd.Width && h <= sd.Height;
        ID3D11Device* dev = nullptr;
        ctx->GetDevice(&dev);
        if (!dev) return false;
        const bool ok = fit(dev, g_pic[eye], static_cast<ID3D11Texture2D*>(src), corner ? w : 0, corner ? h : 0);
        dev->Release();
        if (!ok) return false;
        if (corner) {
            const D3D11_BOX box{ 0, 0, 0, w, h, 1 };
            ctx->CopySubresourceRegion(g_pic[eye].tex, 0, 0, 0, 0, src, 0, &box);
        } else {
            ctx->CopyResource(g_pic[eye].tex, src);
        }
        g_pic_ok[eye] = true;
        g_captures++;
        return true;
    }

    bool compose(ID3D11DeviceContext* ctx, int e, ID3D11Texture2D* eye, const float rect[4], float band, bool show)
    {
        if (e < 0 || e > 1) return false;
        const bool have = g_pre_ok[e] && g_pic_ok[e];
        g_pre_ok[e] = g_pic_ok[e] = false;   // used once
        if (!ctx || !eye || !have) { g_skipped++; return false; }
        ID3D11Device* dev = nullptr;
        ctx->GetDevice(&dev);
        if (!dev) { g_skipped++; return false; }
        bool ok = init(dev) && fit(dev, g_tmp, eye);
        if (ok && g_uav_of[e] != eye) {
            if (g_uav[e]) g_uav[e]->Release();
            g_uav[e]    = nullptr;
            g_uav_of[e] = nullptr;
            D3D11_TEXTURE2D_DESC d{};
            eye->GetDesc(&d);
            D3D11_UNORDERED_ACCESS_VIEW_DESC ud{};
            ud.Format        = typed(d.Format);
            ud.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE2D;
            ok               = SUCCEEDED(dev->CreateUnorderedAccessView(eye, &ud, &g_uav[e]));
            if (ok) g_uav_of[e] = eye;   // the kept image lives as long as its size (D3D11Component), so its address names it
        }
        dev->Release();
        if (!ok) { g_skipped++; return false; }
        const UINT W = g_tmp.w, H = g_tmp.h;
        const UINT x0 = UINT(std::clamp(rect[0], 0.0f, 1.0f) * W), y0 = UINT(std::clamp(rect[1], 0.0f, 1.0f) * H);
        const UINT x1 = UINT(std::ceil(std::clamp(rect[2], 0.0f, 1.0f) * W)), y1 = UINT(std::ceil(std::clamp(rect[3], 0.0f, 1.0f) * H));
        if (x1 <= x0 + 8 || y1 <= y0 + 8) { g_skipped++; return false; }
        ctx->CopyResource(g_tmp.tex, eye);
        const float cb[12]{ rect[0], rect[1], rect[2], rect[3], std::clamp(band, 0.01f, 1.0f), show ? 1.0f : 0.0f, 0.0f, 0.0f, float(x0), float(y0), 1.0f / float(W), 1.0f / float(H) };
        ctx->UpdateSubresource(g_cb, 0, nullptr, cb, 0, 0);
        ID3D11ComputeShader*       prev_cs = nullptr;
        ID3D11ShaderResourceView*  prev_srv[3]{};
        ID3D11UnorderedAccessView* prev_uav = nullptr;
        ID3D11Buffer*              prev_cb  = nullptr;
        ID3D11SamplerState*        prev_s   = nullptr;
        ctx->CSGetShader(&prev_cs, nullptr, nullptr);
        ctx->CSGetShaderResources(0, 3, prev_srv);
        ctx->CSGetUnorderedAccessViews(0, 1, &prev_uav);
        ctx->CSGetConstantBuffers(0, 1, &prev_cb);
        ctx->CSGetSamplers(0, 1, &prev_s);
        ID3D11ShaderResourceView* srv[3]{ g_tmp.srv, g_pre[e].srv, g_pic[e].srv };
        ctx->CSSetShader(g_cs, nullptr, 0);
        ctx->CSSetShaderResources(0, 3, srv);
        ctx->CSSetUnorderedAccessViews(0, 1, &g_uav[e], nullptr);
        ctx->CSSetConstantBuffers(0, 1, &g_cb);
        ctx->CSSetSamplers(0, 1, &g_lin);
        ctx->Dispatch((x1 - x0 + 7) / 8, (y1 - y0 + 7) / 8, 1);
        ID3D11UnorderedAccessView* none_uav = nullptr;
        ctx->CSSetUnorderedAccessViews(0, 1, &none_uav, nullptr);
        ctx->CSSetShader(prev_cs, nullptr, 0);
        ctx->CSSetShaderResources(0, 3, prev_srv);
        ctx->CSSetUnorderedAccessViews(0, 1, &prev_uav, nullptr);
        ctx->CSSetConstantBuffers(0, 1, &prev_cb);
        ctx->CSSetSamplers(0, 1, &prev_s);
        for (auto* p : prev_srv) if (p) p->Release();
        if (prev_cs) prev_cs->Release();
        if (prev_uav) prev_uav->Release();
        if (prev_cb) prev_cb->Release();
        if (prev_s) prev_s->Release();
        g_composes++;
        return true;
    }

    void forget(int eye)
    {
        if (eye == 0 || eye == 1) g_pre_ok[eye] = g_pic_ok[eye] = false;
    }

    namespace { std::atomic<int> g_want_pre{ -1 }; }
    void set_want_pre(int eye) { g_want_pre = eye; }
    int  wants_pre() { return g_want_pre.load(); }

    std::string stats()
    {
        return "centre views composed " + std::to_string(g_composes) + ", skipped " + std::to_string(g_skipped) + ", captured " + std::to_string(g_captures);
    }
}
