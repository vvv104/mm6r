#pragma once

#include "mm6r/app/movie.h"
#include "mm6r/app/music_player.h"
#include "mm6r/app/title_flow.h"
#include "mm6r/assets/asset_catalog.h"
#include "mm6r/assets/font_atlas.h"
#include "mm6r/audio/mixer.h"
#include "mm6r/core/types.h"
#include "mm6r/platform/window.h"
#include "mm6r/render/canvas.h"
#include "mm6r/render/texture.h"

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace mm6r::app {

// The screens before the game (06): the intro's videos, the title and the
// segue, laid out by a TitleLayout in the exe's 640 x 480 scaled to the
// height and centred, black at the sides. What the player chose is its
// flow's outcome once the flow is done.
class TitleScreens {
public:
    // The pictures, the font and the story of `layout`; with `intro` its
    // videos first, their sound through `mixer` if any. A picture missing
    // is left out, not an error. `storySound` is the segue's sound, played once as
    // it opens and stopped as it is left (read from the exe). With `music`
    // the title plays its track, the segue the story's (found in the exe at
    // 0x4a6bc9, 0x45370d, 0x452fd3).
    static std::unique_ptr<TitleScreens> open(const assets::AssetCatalog& catalog, TitleLayout layout,
                                              bool intro, audio::Mixer* mixer = nullptr,
                                              audio::Wave storySound = nullptr, MusicPlayer* music = nullptr);
    ~TitleScreens();
    TitleScreens(const TitleScreens&) = delete;
    TitleScreens& operator=(const TitleScreens&) = delete;

    void update(float seconds);
    // An event, `pointer` where the pointer is in the viewport's pixels; true
    // if used.
    bool handle(const platform::Event& event, Vec2 pointer);
    void draw(render::Canvas& canvas, IVec2 viewport);

    [[nodiscard]] const TitleFlow& flow() const noexcept { return m_flow; }
    // The Load window over the title closed: the title again.
    void leaveLoad() noexcept { m_flow.escape(); }
    [[nodiscard]] const TitleLayout& layout() const noexcept { return m_layout; }

private:
    TitleScreens(const assets::AssetCatalog& catalog, TitleLayout layout, bool intro, audio::Mixer* mixer,
                 audio::Wave storySound, MusicPlayer* music);

    // The video of the stage now, opened anew when the stage or the intro's
    // video changes; none if it cannot be played.
    void followStage();
    // The point of the 640 x 480 screen at `pointer` (viewport pixels, as last drawn).
    [[nodiscard]] Vec2 onScreen(Vec2 pointer) const noexcept;
    void press(TitleFlow::Choice choice);
    void drawStory(render::Canvas& canvas) const;
    void drawPicture(render::Canvas& canvas, const render::Texture& texture, Vec2 at, Vec2 size) const;

    const assets::AssetCatalog* m_catalog;
    audio::Mixer* m_mixer;
    audio::Wave m_storySound;
    MusicPlayer* m_music;
    TitleLayout m_layout;
    TitleFlow m_flow;

    std::unique_ptr<Movie> m_movie;                      // the stage's
    TitleFlow::Stage m_playing = TitleFlow::Stage::Done; // what m_movie is of
    std::size_t m_playingVideo = 0;

    render::Texture m_title;
    std::vector<std::array<render::Texture, 4>> m_hover; // by frame, by button
    render::Texture m_segue;
    render::Texture m_scroll;
    Vec2 m_scrollSize{0.0f};
    std::array<render::Texture, 2> m_pressed;
    std::optional<std::size_t> m_held; // the segue's button pressed with the mouse
    assets::FontAtlas m_font;
    render::Texture m_fontTexture;
    std::vector<std::string> m_story; // its lines

    double m_seconds = 0.0; // since the stage opened
    TitleFlow::Stage m_timed = TitleFlow::Stage::Done;
    Vec2 m_origin{0.0f}; // of the 640 x 480 screen, as last drawn
    float m_scale = 1.0f;
    Vec2 m_pointer{-1.0f}; // on the 640 x 480 screen
};

} // namespace mm6r::app
