#pragma once

#include "mm6r/assets/asset_catalog.h"
#include "mm6r/assets/smacker_video.h"
#include "mm6r/audio/mixer.h"
#include "mm6r/core/types.h"
#include "mm6r/render/canvas.h"
#include "mm6r/render/texture.h"

#include <memory>
#include <string_view>

namespace mm6r::app {

// A video of anims/*.vid over the whole screen, once, with its sound: the
// intro's, the credits, the party's death. The exe's 640 x 480 scaled to the
// height and centred, black at the sides.
class Movie {
public:
    // None, with a warning, if it cannot be played. Its sound through `mixer`
    // if any.
    static std::unique_ptr<Movie> open(const assets::AssetCatalog& catalog, std::string_view name,
                                       audio::Mixer* mixer);
    ~Movie();
    Movie(const Movie&) = delete;
    Movie& operator=(const Movie&) = delete;

    // Plays it on by `seconds`; false once it has ended.
    [[nodiscard]] bool update(float seconds);
    void draw(render::Canvas& canvas, IVec2 viewport) const;

private:
    Movie(assets::SmackerVideo video, audio::Mixer* mixer);

    assets::SmackerVideo m_video;
    audio::Mixer* m_mixer;
    render::Texture m_frame;
    double m_frameTime = 0.0;
};

} // namespace mm6r::app
