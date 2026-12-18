#include "mm6r/render/shadow_cascades.h"

#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>
#include <glm/vec4.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

namespace mm6r::render {

std::array<ShadowCascade, kShadowCascades> shadowCascades(Vec3 eye, Vec3 forward, Vec3 towardsLight, Vec3 low,
                                                          Vec3 high, int resolution, bool homogeneousDepth) {
    // The light's view: from the light towards the world, turned only, so
    // that a whole texel in it stays one as the squares move.
    const Vec3 light = glm::normalize(towardsLight);
    const Vec3 up = std::abs(light.z) > 0.99f ? Vec3(0.0f, 1.0f, 0.0f) : Vec3(0.0f, 0.0f, 1.0f);
    const glm::mat4 view = glm::lookAtRH(Vec3(0.0f), -light, up);

    // The world's depth in it: every corner of its box.
    float nearest = std::numeric_limits<float>::max();
    float farthest = std::numeric_limits<float>::lowest();
    for (int corner = 0; corner < 8; ++corner) {
        const Vec3 at((corner & 1) != 0 ? high.x : low.x, (corner & 2) != 0 ? high.y : low.y,
                      (corner & 4) != 0 ? high.z : low.z);
        // The view looks along -z.
        const float depth = -(view * glm::vec4(at, 1.0f)).z;
        nearest = std::min(nearest, depth);
        farthest = std::max(farthest, depth);
    }
    constexpr float kMargin = 64.0f;
    nearest -= kMargin;
    farthest += kMargin;

    Vec3 ahead(forward.x, forward.y, 0.0f);
    ahead = glm::length(ahead) > 1.0e-4f ? glm::normalize(ahead) : Vec3(0.0f);

    std::array<ShadowCascade, kShadowCascades> out{};
    for (std::size_t i = 0; i < kShadowCascades; ++i) {
        const float reach = kShadowReach[i];
        const float texel = 2.0f * reach / static_cast<float>(resolution);
        const Vec3 centre = eye + (ahead * (reach * 0.5f));
        const glm::vec4 seen = view * glm::vec4(centre, 1.0f);
        const float x = std::round(seen.x / texel) * texel;
        const float y = std::round(seen.y / texel) * texel;
        out[i].view = view;
        out[i].projection =
            homogeneousDepth ? glm::orthoRH_NO(x - reach, x + reach, y - reach, y + reach, nearest, farthest)
                             : glm::orthoRH_ZO(x - reach, x + reach, y - reach, y + reach, nearest, farthest);
        out[i].texel = texel;
        out[i].centre = centre;
    }
    return out;
}

} // namespace mm6r::render
