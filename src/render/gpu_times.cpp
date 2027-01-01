#include "mm6r/render/gpu_times.h"

#include "mm6r/render/fire_shadows.h"
#include "mm6r/render/shadow_cascades.h"

#include "views.h"

namespace mm6r::render {

GpuTimes groupViews(std::span<const ViewTime> views, u32 draws, double total) {
    GpuTimes out{.draws = draws, .total = total};
    constexpr auto kFireShadowViews = static_cast<bgfx::ViewId>(kShadowedFires * kFireShadowSides);
    for (const auto& [view, seconds] : views) {
        if (view >= kFirstShadowView && view < kFirstShadowView + kShadowCascades) {
            out.sunShadows += seconds;
        } else if (view >= kFirstFireShadowView && view < kFirstFireShadowView + kFireShadowViews) {
            out.fireShadows += seconds;
        } else if (view == kReflectionView) {
            out.reflection += seconds;
        } else if (view == kWorldView) {
            out.world += seconds;
        } else if (view == kWorldSpriteView) {
            out.sprites += seconds;
        } else if (view == kWorldFlameView) {
            out.flames += seconds;
        } else if (view == kWorldSmokeView) {
            out.smoke += seconds;
        } else if (view == kWorldBallView) {
            out.balls += seconds;
        } else if (view == kLastSceneView || (view >= kSceneCopyView && view <= kFirstBarView + 1)) {
            out.overlay += seconds;
        }
    }
    return out;
}

} // namespace mm6r::render
