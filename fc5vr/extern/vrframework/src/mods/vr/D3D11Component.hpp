#pragma once
#include <atomic>
#include <map>
#include <vector>

#include <d3d11.h>
#include <dxgi.h>
#include <openvr.h>
#include <wrl.h>

#include <directxtk-src/Inc/SpriteBatch.h>
#include <directxtk-src/Inc/PostProcess.h>


#define XR_USE_PLATFORM_WIN32
#define XR_USE_GRAPHICS_API_D3D11
#define XR_USE_GRAPHICS_API_D3D12
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

class VR;

namespace vrmod {
class D3D11Component {
public:
    vr::EVRCompositorError on_frame(VR* vr);
    void on_reset(VR* vr);

    auto& openxr() { return m_openxr; }
    const auto& get_backbuffer_size() const { return m_backbuffer_size; }

    // Far Cry 5 quadviews stage 1 (VR::m_fc5_defer_submit): the kept eye images go to the swapchains, then xrEndFrame.
    bool fc5_finish_deferred(VR* vr);
    bool fc5_deferred_right() const { return m_fc5_held_pending[1]; }
    // quadviews stage 2: the kept image of an eye while its pair waits (null when none), for the centre view to be drawn into it.
    // It has UAV binding when fc5_held_uav(eye).
    ID3D11Texture2D* fc5_held_image(int eye) const { return (eye == 0 || eye == 1) && m_fc5_held_pending[eye] ? m_fc5_held[eye].Get() : nullptr; }
    bool fc5_held_uav(int eye) const { return (eye == 0 || eye == 1) && m_fc5_held_uav[eye]; }
    // Counters for the mod's [Quad] line: pairs deferred and ended later, pairs whose left eye was sent at the right present instead,
    // eye images that could not be kept (sent at once).
    static inline std::atomic<uint64_t> s_fc5_deferred_pairs{0}, s_fc5_deferred_left_only{0}, s_fc5_hold_failed{0};

private:
    template <typename T> using ComPtr = Microsoft::WRL::ComPtr<T>;

    void fc5_end_headset_frame(VR* vr, ID3D11DeviceContext* ctx, bool fc5_menu_proj_frame, bool fc5_menu_vr_on, ID3D11Texture2D* scene_depth_tex, int frame);
    bool fc5_hold(int eye, ID3D11DeviceContext* ctx, ID3D11Texture2D* src);
    Microsoft::WRL::ComPtr<ID3D11Texture2D> m_fc5_held[2]{};
    bool m_fc5_held_pending[2]{};
    bool m_fc5_held_uav[2]{};
    int  m_fc5_held_frame{0};
    bool m_fc5_held_menu_vr{false};

    struct TextureContext {
        ComPtr<ID3D11Resource> tex{};
        ComPtr<ID3D11RenderTargetView> rtv{};
        ComPtr<ID3D11ShaderResourceView> srv{};

        TextureContext(ID3D11Resource* in_tex, std::optional<DXGI_FORMAT> rtv_format = std::nullopt, std::optional<DXGI_FORMAT> srv_format = std::nullopt);
        TextureContext() = default;

        virtual ~TextureContext() {
            reset();
        }

        bool set(ID3D11Resource* in_tex, std::optional<DXGI_FORMAT> rtv_format = std::nullopt, std::optional<DXGI_FORMAT> srv_format = std::nullopt);
        bool clear_rtv(float* color);

        void reset() {
            tex.Reset();
            rtv.Reset();
            srv.Reset();
        }

        bool has_texture() const {
            return tex != nullptr;
        }

        bool has_rtv() const {
            return rtv != nullptr;
        }

        bool has_srv() const {
            return srv != nullptr;
        }

        operator bool() const {
            return tex != nullptr;
        }

        operator ID3D11Resource*() const {
            return tex.Get();
        }

        operator ID3D11Texture2D*() const {
            return (ID3D11Texture2D*)tex.Get();
        }

        operator ID3D11RenderTargetView*() const {
            return rtv.Get();
        }

        operator ID3D11ShaderResourceView*() const {
            return srv.Get();
        }
    };

    uint32_t m_backbuffer_size[2]{};

    ComPtr<ID3D11Texture2D> m_left_eye_tex{};
    ComPtr<ID3D11Texture2D> m_right_eye_tex{};
    ComPtr<ID3D11Texture2D> m_left_eye_depthstencil{};
    ComPtr<ID3D11Texture2D> m_right_eye_depthstencil{};
    vr::HmdMatrix44_t m_left_eye_proj{};
    vr::HmdMatrix44_t m_right_eye_proj{};

    ComPtr<ID3D11Texture2D> m_backbuffer_copy_tex{};
    TextureContext m_backbuffer_copy_rt{};

    ComPtr<ID3D11RenderTargetView> m_backbuffer_rtv{};

    TextureContext m_left_eye_rt{};
    TextureContext m_right_eye_rt{};
    std::unique_ptr<DirectX::DX11::SpriteBatch> m_sprite_batch{};
    std::unique_ptr<DirectX::DX11::ToneMapPostProcess> m_toneMap{};

    bool m_backbuffer_is_8bit{false};

    struct OpenXR {
        void initialize(XrSessionCreateInfo& session_info);
        std::optional<std::string> create_swapchains();
        void destroy_swapchains();
        void copy(uint32_t swapchain_idx, ID3D11Texture2D* resource);
        // Far Cry 5: one image of the swapchain made fully transparent (a copy from a zeroed texture of its size).
        void clear(uint32_t swapchain_idx);
        std::map<uint32_t, ComPtr<ID3D11Texture2D>> zero_textures{};


        inline bool ever_acquired(uint32_t swapchain_idx) {
            std::scoped_lock _{this->mtx};

            for(auto& ctx : contexts) {
                if (ctx.swapchain_index == swapchain_idx) {
                    return ctx.ever_acquired;
                }
            }
            return false;
        }

        XrGraphicsBindingD3D11KHR binding = {XR_TYPE_GRAPHICS_BINDING_D3D11_KHR};

        struct SwapchainContext {
            std::vector<XrSwapchainImageD3D11KHR> textures{};
            uint32_t num_textures_acquired{0};
            int swapchain_index{-1};
            bool ever_acquired{false};
        };

        std::vector<SwapchainContext> contexts{};
        std::recursive_mutex mtx{};
        std::array<uint32_t, 2> last_resolution{};
        // Far Cry 5: images given to each eye swapchain since the last xrEndFrame (one per headset frame; see copy()).
        std::array<uint32_t, 2> fc5_eye_images{};
    } m_openxr;

    bool setup();
};
} // namespace vrmod
