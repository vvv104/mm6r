#pragma once

#include "mm6r/app/movie.h"
#include "mm6r/assets/asset_catalog.h"
#include "mm6r/assets/font_atlas.h"
#include "mm6r/audio/mixer.h"
#include "mm6r/core/types.h"
#include "mm6r/platform/window.h"
#include "mm6r/render/canvas.h"
#include "mm6r/render/texture.h"
#include "mm6r/rules/story.h"

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace mm6r::app {

// What the end of the game is at: its videos one after another, then its
// picture, which stays at least so long (read from the exe) till a key.
class EndingFlow {
public:
    static constexpr float kLeastSeconds = 5.0f;

    explicit EndingFlow(std::size_t videos) : m_videos(videos) {}

    [[nodiscard]] bool showsVideo() const noexcept { return m_video < m_videos; }
    [[nodiscard]] std::size_t video() const noexcept { return m_video; }
    [[nodiscard]] bool done() const noexcept { return m_done; }
    void videoEnded() noexcept { m_video += showsVideo() ? 1 : 0; }
    void update(float seconds) noexcept { m_shown += showsVideo() ? 0.0f : seconds; }
    // A key or a button of the mouse.
    void press() noexcept { m_done = m_done || (!showsVideo() && m_shown >= kLeastSeconds); }

private:
    std::size_t m_videos;
    std::size_t m_video = 0;
    float m_shown = 0.0f; // the picture
    bool m_done = false;
};

// The texts over the picture of an ending besides its own: of one won.
struct EndingContent {
    std::string title;
    std::vector<std::string> people;
    std::string time;
    std::string score;
};

// The end of the game (rules::StoryRules::Ending), laid out in the exe's
// 640 x 480 scaled to the height and centred, black at the sides.
class EndingScreens {
public:
    static std::unique_ptr<EndingScreens> open(const assets::AssetCatalog& catalog,
                                               const rules::StoryRules::Ending& ending, EndingContent content,
                                               audio::Mixer* mixer);

    void update(float seconds);
    void handle(const platform::Event& event);
    void draw(render::Canvas& canvas, IVec2 viewport) const;

    [[nodiscard]] bool done() const noexcept { return m_flow.done(); }
    [[nodiscard]] bool won() const noexcept { return m_ending.won; }

private:
    EndingScreens(const assets::AssetCatalog& catalog, const rules::StoryRules::Ending& ending,
                  EndingContent content, audio::Mixer* mixer);
    // The video of the flow now; one that cannot be played ends at once.
    void followFlow();

    const assets::AssetCatalog* m_catalog;
    audio::Mixer* m_mixer;
    rules::StoryRules::Ending m_ending;
    EndingContent m_content;
    EndingFlow m_flow;
    std::unique_ptr<Movie> m_movie;
    render::Texture m_picture;
    assets::FontAtlas m_font;
    render::Texture m_fontTexture;
    std::vector<std::string> m_story; // its lines
};

} // namespace mm6r::app
