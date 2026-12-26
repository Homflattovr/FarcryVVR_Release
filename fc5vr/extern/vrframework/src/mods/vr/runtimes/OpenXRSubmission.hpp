#pragma once
#include <cmath>
#include <cstddef>

// FC5 uses PRIMARY_STEREO and one array slice per color swapchain. Apply
// the same submission invariants to every runtime, including SteamVR and VDXR.
namespace fc5::submission {
constexpr bool stereo(std::size_t count) { return count == 2; }

template<class Pose>
bool prepare_pose(Pose& pose) {
    const auto& p = pose.position;
    if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return false;
    auto& q = pose.orientation;
    const float norm2 = q.x*q.x + q.y*q.y + q.z*q.z + q.w*q.w;
    if (!std::isfinite(norm2) || norm2 < 1e-12f) return false;
    // Leave already unit rotations untouched, including normal float roundoff.
    if (std::abs(norm2 - 1.f) > 1e-5f) {
        const float k = 1.f / std::sqrt(norm2);
        q.x *= k; q.y *= k; q.z *= k; q.w *= k;
    }
    return true;
}

template<class Image, class Chain>
bool valid_image(const Image& image, const Chain& chain) {
    const auto& a = image.imageRect.offset;
    const auto& e = image.imageRect.extent;
    return chain.handle && image.swapchain == chain.handle && image.imageArrayIndex == 0 &&
           chain.width > 0 && chain.height > 0 && a.x >= 0 && a.y >= 0 &&
           e.width > 0 && e.height > 0 && a.x <= chain.width - e.width && a.y <= chain.height - e.height;
}

template<class Quad, class Chains>
bool prepare_quad(Quad& quad, const Chains& chains) {
    if (!quad.space || !std::isfinite(quad.size.width) || !std::isfinite(quad.size.height) ||
        quad.size.width <= 0 || quad.size.height <= 0) return false;
    for (const auto& chain : chains)
        if (valid_image(quad.subImage, chain)) return prepare_pose(quad.pose);
    return false;
}
}
