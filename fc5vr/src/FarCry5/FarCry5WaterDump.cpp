// capwater (28 Nov 2026, black flicker on the water; author 21:28Z; research\2026-11-28_waterblink\README.md "capwater"). A passdump mode: during the capture's frames every compute pass
// (Dispatch and DispatchIndirect) whose bindings name water, lakes, reflections, the environment map or the depth pyramid gets
// ALL its 2D inputs (each texture once per eye, the first time it is read), ALL its 2D outputs (after every such dispatch) and all
// its constant buffers (once per shader per eye) written to probes\, in pass order:
//   pd_<tag>_<L|R>_s<NNN>_<HASH>_t<slot>_<name>.f32   input  (passdump format: int32 magic, W, H, channels, float32 texels)
//   pd_<tag>_<L|R>_s<NNN>_<HASH>_u<slot>_<name>.f32   output after pass NNN
//   pd_<tag>_<L|R>_s<NNN>_<HASH>_cb_<name>.f32        constant buffer (raw bytes)
// and one "[WaterDump]" log line per pass (order, shader, every binding with its resource), so the passes can be read in order.
// 3D textures and buffers are named in the log but not written (a 3D readback stalled the game for 2 min on 14 Nov).
// Textures 1024 px wide or more are written every capwaterstride-th texel (default 2) to keep a capture near 2-4 GB.
// tools\waterdump\wd_sheet.py turns a capture into contact sheets with black / NaN / Inf counts per layer.
#include "FarCry5Stereo.h"
#include "../ModPath.h"

#include <algorithm>
#include <filesystem>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include <spdlog/spdlog.h>

namespace
{
    // Words in a compute shader's binding names (m_cs_names) that make it a water or reflection pass.
    const char* const kWaterWords[]{ "Water", "Lake", "SSLR", "Reflection", "EnvironmentMap", "Hiz", "HiZ", "Ocean", "Underwater", "Caustic", "Flowmap",
                                     "Shoreline", "HDRColorTargetRead", "LayeredDepth", "MinMaxDepth", "GICascades", "HalfScreenEffects", "DeferredShadow" };
    constexpr uint64_t kMaxBytes = 12ull << 30;   // a capture stops writing past 12 GB (logged)

    std::string probes_dir()
    {
        std::error_code ec;
        std::string     d = "fc5vr_probes";
        if (std::filesystem::is_directory(d, ec)) return d;
        d = fc5::mod_file("probes");
        std::filesystem::create_directories(d, ec);
        return d;
    }
}

bool FarCry5Stereo::pdw_is_water(const std::string& names)
{
    for (const char* w : kWaterWords) if (names.find(w) != std::string::npos) return true;
    return false;
}

void FarCry5Stereo::pd_water(ID3D11DeviceContext* ctx, bool after, int frame, const char* eye)
{
    std::string names;
    std::vector<std::tuple<std::string, int, UINT>> res;
    std::vector<std::pair<std::string, UINT>>       cbs;
    {
        std::lock_guard _{ m_ps_mtx };
        if (auto it = m_cs_names.find(m_cur_cs); it != m_cs_names.end()) names = it->second;
        if (auto it = m_cs_res.find(m_cur_cs); it != m_cs_res.end()) res = it->second;
        if (auto it = m_cs_cbs.find(m_cur_cs); it != m_cs_cbs.end()) cbs = it->second;
    }
    if (names.empty() || !pdw_is_water(names)) return;
    if (frame != m_pdw_frame) {   // a new eye picture: the pass count and the inputs already written start again
        m_pdw_frame = frame;
        m_pdw_seq   = 0;
        m_pdw_seen.clear();
        m_pdw_cbs.clear();
    }
    std::string hash = names.substr(0, 9);   // "#XXXXXXXX"
    const std::string h = hash.size() > 1 ? hash.substr(1) : std::string{ "none" };
    const std::string dir = probes_dir() + "/";
    auto add_bytes = [&](const std::string& path) {
        std::error_code ec;
        const auto n = std::filesystem::file_size(path, ec);
        if (!ec) m_pdw_bytes += n;
    };
    if (!after) {
        const int seq = ++m_pdw_seq;
        m_pdw_cur = seq;
        std::string line;
        for (const auto& [n, type, slot] : res) {
            ID3D11Resource* r = nullptr;
            if (type == 1) { ID3D11UnorderedAccessView* v = nullptr; ctx->CSGetUnorderedAccessViews(slot, 1, &v); if (v) { v->GetResource(&r); v->Release(); } }
            else { ID3D11ShaderResourceView* v = nullptr; ctx->CSGetShaderResources(slot, 1, &v); if (v) { v->GetResource(&r); v->Release(); } }
            line += fmt::format(" {}{}:{}={}", type == 1 ? "u" : "t", slot, n, (void*)r);
            if (r) r->Release();
        }
        spdlog::info("[WaterDump] {} {} pass {:03} CS {}{}", m_pd_tag, eye, seq, hash, line);
        if (m_pdw_bytes >= kMaxBytes) {
            if (!m_pdw_full) spdlog::warn("[WaterDump] {}: {:.1f} GB written, nothing more saved for this capture", m_pd_tag, m_pdw_bytes / 1073741824.0);
            m_pdw_full = true;
            return;
        }
        if (!m_pdw_cbs.contains(h)) {
            m_pdw_cbs.insert(h);
            for (const auto& [n, slot] : cbs) {
                const std::string path = fmt::format("{}pd_{}_{}_s{:03}_{}_cb_{}.f32", dir, m_pd_tag, eye, seq, h, n);
                if (pd_write_cb(ctx, slot, path)) add_bytes(path);
            }
        }
        for (const auto& [n, type, slot] : res) {
            if (type != 0) continue;
            ID3D11ShaderResourceView* v = nullptr;
            ctx->CSGetShaderResources(slot, 1, &v);
            if (!v) continue;
            ID3D11Resource* r = nullptr;
            v->GetResource(&r);
            D3D11_SHADER_RESOURCE_VIEW_DESC vd{};
            v->GetDesc(&vd);
            m_pd_view_fmt = vd.Format;
            v->Release();
            if (!r) continue;
            D3D11_RESOURCE_DIMENSION dim{};
            r->GetType(&dim);
            if (dim == D3D11_RESOURCE_DIMENSION_TEXTURE2D && !m_pdw_seen.contains(r)) {
                m_pdw_seen.insert(r);   // pointer only, as a key
                const std::string path = fmt::format("{}pd_{}_{}_s{:03}_{}_t{}_{}.f32", dir, m_pd_tag, eye, seq, h, slot, n);
                if (pd_write_texture(ctx, r, path)) add_bytes(path);
            }
            r->Release();
        }
        return;
    }
    if (m_pdw_full) return;
    for (const auto& [n, type, slot] : res) {
        if (type != 1) continue;
        ID3D11UnorderedAccessView* v = nullptr;
        ctx->CSGetUnorderedAccessViews(slot, 1, &v);
        if (!v) continue;
        ID3D11Resource* r = nullptr;
        v->GetResource(&r);
        D3D11_UNORDERED_ACCESS_VIEW_DESC vd{};
        v->GetDesc(&vd);
        m_pd_view_fmt = vd.Format;
        v->Release();
        if (!r) continue;
        D3D11_RESOURCE_DIMENSION dim{};
        r->GetType(&dim);
        if (dim == D3D11_RESOURCE_DIMENSION_TEXTURE2D) {
            m_pdw_seen.insert(r);   // a later pass reading it gets this output, already written
            const std::string path = fmt::format("{}pd_{}_{}_s{:03}_{}_u{}_{}.f32", dir, m_pd_tag, eye, m_pdw_cur, h, slot, n);
            if (pd_write_texture(ctx, r, path)) add_bytes(path);
        }
        r->Release();
    }
}

// The capture's start (capture_tick, capwater): free space checked, the stride set, the shader's own view of its inputs.
bool FarCry5Stereo::pdw_begin()
{
    const std::string dir = probes_dir();
    std::error_code   ec;
    const auto        sp = std::filesystem::space(dir, ec);
    if (ec || sp.available < (25ull << 30)) {
        if (ec) spdlog::warn("[WaterDump] not started: could not check free space for {} ({})", dir, ec.message());
        else spdlog::warn("[WaterDump] not started: only {:.1f} GB free in {} (25 GB needed)", sp.available / 1073741824.0, dir);
        return false;
    }
    m_pdw_bytes       = 0;
    m_pdw_full        = false;
    m_pdw_frame       = -1;
    m_pd_stride       = std::clamp(m_capwater_stride.load(), 1, 8);
    m_pdw_after_saved = m_pd_after_swap.load();
    m_pd_after_swap   = true;   // inputs as the shader reads them (after the mod's per-eye swaps)
    return true;
}

void FarCry5Stereo::pdw_end()
{
    m_pd_view_fmt   = DXGI_FORMAT_UNKNOWN;
    m_pd_water      = false;
    m_pd_stride     = 1;
    m_pd_after_swap = m_pdw_after_saved;
    m_pdw_seen.clear();
    m_pdw_cbs.clear();
}
