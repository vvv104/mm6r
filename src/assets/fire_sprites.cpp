#include "mm6r/assets/fire_sprites.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <format>
#include <utility>
#include <vector>

namespace mm6r::assets {

namespace {

// How many rows from the shaft's top its head is measured over.
constexpr u32 kHeadRows = 8;

// Whether `c` is in the colours of fire: bright and warm, red over blue.
bool fiery(core::Rgba8 c) {
    constexpr int kBright = 150;
    constexpr int kWarm = 60;
    return c.r >= kBright && c.r >= c.b + kWarm;
}

float brightness(core::Rgba8 c) {
    return (0.299f * static_cast<float>(c.r)) + (0.587f * static_cast<float>(c.g)) +
           (0.114f * static_cast<float>(c.b));
}

bool sameSize(std::span<const core::Image> frames) {
    if (frames.empty() || frames.front().empty()) {
        return false;
    }
    return std::ranges::all_of(frames, [&](const core::Image& frame) {
        return frame.width() == frames.front().width() && frame.height() == frames.front().height();
    });
}

// What each pixel of `frames` is: 0 never seen, 1 seen and the same in every
// frame, 2 seen in some and different among them.
enum class Kind : std::uint8_t { Empty, Still, Changing };

std::vector<Kind> kinds(std::span<const core::Image> frames) {
    const auto& first = frames.front();
    std::vector<Kind> out(std::size_t{first.width()} * first.height(), Kind::Empty);
    for (u32 y = 0; y < first.height(); ++y) {
        for (u32 x = 0; x < first.width(); ++x) {
            const auto& pixel = first.at(x, y);
            bool seen = pixel.a != 0;
            bool differs = false;
            for (const auto& frame : frames.subspan(1)) {
                seen = seen || frame.at(x, y).a != 0;
                differs = differs || frame.at(x, y) != pixel;
            }
            auto& kind = out[(std::size_t{y} * first.width()) + x];
            if (!seen) {
                kind = Kind::Empty;
            } else {
                kind = differs ? Kind::Changing : Kind::Still;
            }
        }
    }
    return out;
}

} // namespace

std::optional<FlameSeat> flameSeat(std::span<const core::Image> frames) {
    if (!sameSize(frames)) {
        return std::nullopt;
    }
    const u32 w = frames.front().width();
    const u32 h = frames.front().height();
    const auto kind = kinds(frames);
    const auto at = [&](u32 x, u32 y) { return kind[(std::size_t{y} * w) + x]; };
    // The flame's highest row and the columns it spans.
    std::optional<u32> highest;
    u32 left = w;
    u32 right = 0;
    for (u32 y = 0; y < h; ++y) {
        for (u32 x = 0; x < w; ++x) {
            if (at(x, y) == Kind::Changing) {
                highest = highest.value_or(y);
                left = std::min(left, x);
                right = std::max(right, x);
            }
        }
    }
    if (!highest) {
        return std::nullopt;
    }
    // The first and last unchanging pixels of a row between two columns.
    const auto span = [&](u32 y, u32 from, u32 to) {
        std::optional<std::pair<u32, u32>> out;
        for (u32 x = from; x <= to; ++x) {
            if (at(x, y) == Kind::Still) {
                out = out ? std::pair(out->first, x) : std::pair(x, x);
            }
        }
        return out;
    };
    // The shaft's top: the first row under it with unchanging pixels within
    // the flame's columns; its width over the whole row.
    const auto width = [&](u32 y) {
        const auto s = span(y, 0, w - 1);
        return s ? s->second + 1 - s->first : 0;
    };
    for (u32 first = *highest; first < h; ++first) {
        if (!span(first, left, right)) {
            continue;
        }
        u32 widest = 0;
        float middle = 0.0f;
        for (u32 y = first; y < std::min(h, first + kHeadRows); ++y) {
            if (const auto s = span(y, 0, w - 1); s && width(y) > widest) {
                widest = width(y);
                middle = static_cast<float>(s->first + s->second + 1) / 2.0f;
            }
        }
        // Its top the first row at least half as wide: not a pixel or two of
        // a round head's crown (the iron torch's ball).
        u32 top = first;
        while (top + 1 < h && 2 * width(top) < widest) {
            ++top;
        }
        return FlameSeat{.x = middle,
                         .top = static_cast<float>(top),
                         .head = static_cast<float>(widest),
                         .flame = static_cast<float>(top - *highest)};
    }
    return std::nullopt;
}

core::Image withoutFlame(const core::Image& frame, std::span<const core::Image> frames) {
    core::Image out = frame;
    if (!sameSize(frames) || frame.width() != frames.front().width() ||
        frame.height() != frames.front().height()) {
        return out;
    }
    const u32 w = frame.width();
    const auto kind = kinds(frames);
    const auto at = [&](u32 x, u32 y) { return kind[(std::size_t{y} * w) + x]; };
    for (u32 y = 0; y < frame.height(); ++y) {
        for (u32 x = 0; x < w; ++x) {
            if (at(x, y) != Kind::Changing) {
                continue;
            }
            // The nearest unchanging pixels of its row to each side.
            std::optional<u32> before;
            std::optional<u32> after;
            for (u32 d = 1; d <= x && !before; ++d) {
                if (at(x - d, y) == Kind::Still) {
                    before = x - d;
                }
            }
            for (u32 d = 1; x + d < w && !after; ++d) {
                if (at(x + d, y) == Kind::Still) {
                    after = x + d;
                }
            }
            if (before && after) {
                out.at(x, y) = frame.at(x - *before <= *after - x ? *before : *after, y);
            } else {
                out.at(x, y).a = 0;
            }
        }
    }
    return out;
}

core::Image steadyWithoutFlame(std::span<const core::Image> frames, float top) {
    if (!sameSize(frames)) {
        return {};
    }
    const u32 w = frames.front().width();
    const u32 h = frames.front().height();
    core::Image out(w, h);
    for (u32 y = 0; y < h; ++y) {
        const bool above = static_cast<float>(y) < top;
        for (u32 x = 0; x < w; ++x) {
            const core::Rgba8* darkest = nullptr;
            bool kept = true;
            for (const auto& frame : frames) {
                const auto& c = frame.at(x, y);
                if (c.a == 0 || (above && fiery(c))) {
                    kept = false;
                    break;
                }
                if (darkest == nullptr || brightness(c) < brightness(*darkest)) {
                    darkest = &c;
                }
            }
            if (kept && darkest != nullptr) {
                out.at(x, y) = *darkest;
            }
        }
    }
    return out;
}

core::Image notchedTop(core::Image image, float top, float depth, float stick, float middle, float above,
                       float reach) {
    if (stick < 1.0f || depth <= 0.0f) {
        return image;
    }
    constexpr float kGolden = 0.618034f; // its multiples' fractions never repeat in step
    constexpr float kSlant = 0.75f;      // rows a stick's end falls over its width
    for (u32 x = 0; x < image.width(); ++x) {
        const float column = static_cast<float>(x) + 0.5f;
        const float k = std::floor(column / stick);
        const float across = (column - (k * stick)) / stick; // 0..1 over the stick
        const float end = depth * (((k * kGolden) + 0.25f) - std::floor((k * kGolden) + 0.25f));
        const float outward = column < middle ? 1.0f - across : across;
        const float cut = std::min(depth, end + (outward * stick * kSlant));
        if (std::abs(column - middle) > reach) {
            continue;
        }
        for (u32 y = 0; y < image.height(); ++y) {
            const auto row = static_cast<float>(y);
            if (row >= above && row < top + cut) {
                image.at(x, y) = {};
            }
        }
    }
    return image;
}

core::Image underPot(const core::Image& frame, const core::Image& steady, float ceiling, float top,
                     float middle, float reach) {
    if (frame.width() != steady.width() || frame.height() != steady.height()) {
        return {};
    }
    core::Image out = frame;
    const auto inPot = [&](u32 x) { return std::abs(static_cast<float>(x) + 0.5f - middle) <= reach; };
    for (u32 y = 0; y < out.height(); ++y) {
        const auto row = static_cast<float>(y);
        for (u32 x = 0; x < out.width(); ++x) {
            if (row >= top) {
                out.at(x, y) = steady.at(x, y);
            } else if (row >= ceiling && inPot(x)) {
                out.at(x, y) = {};
            }
        }
    }
    // The pot's bottom, flat at the ceiling where the original's flame hid
    // the rest, rounded: its corners cut away along an arc, its middle at
    // the bottom, rising kRound rows to its sides (the user's wish). Pixels
    // only taken away.
    constexpr float kRound = 7.0f;
    const auto bottom = static_cast<int>(std::ceil(ceiling)) - 1;
    if (bottom >= 0 && std::cmp_less(bottom, out.height())) {
        // Its width: the widest the run of pixels round the middle goes
        // over the rows the arc spans (a tripod's leg beside it apart).
        int left = -1;
        int right = -1;
        const auto mid = static_cast<int>(middle);
        for (int y = std::max(0, bottom - static_cast<int>(kRound) - 1); y <= bottom; ++y) {
            const auto opaque = [&](int x) {
                return x >= 0 && std::cmp_less(x, out.width()) &&
                       out.at(static_cast<u32>(x), static_cast<u32>(y)).a != 0;
            };
            if (!opaque(mid)) {
                continue;
            }
            int l = mid;
            int r = mid;
            while (opaque(l - 1)) {
                --l;
            }
            while (opaque(r + 1)) {
                ++r;
            }
            left = left < 0 ? l : std::min(left, l);
            right = std::max(right, r);
        }
        const float centre = static_cast<float>(left + right + 1) / 2.0f;
        const float half = static_cast<float>(right - left + 1) / 2.0f;
        for (int x = left; left >= 0 && x <= right; ++x) {
            const float u = (static_cast<float>(x) + 0.5f - centre) / half;
            const float edge = static_cast<float>(bottom) + 1.0f - (kRound * u * u);
            for (int y = std::max(0, bottom - static_cast<int>(kRound) - 1); y <= bottom; ++y) {
                if (static_cast<float>(y) + 0.5f > edge) {
                    out.at(static_cast<u32>(x), static_cast<u32>(y)) = {};
                }
            }
        }
    }
    return out;
}

core::Result<std::vector<FireKind>> parseFireKinds(std::string_view text, std::string_view source) {
    const auto root = nlohmann::json::parse(text, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object() || !root.contains("fires") || !root.at("fires").is_array()) {
        return core::makeError("not an object with an array \"fires\"", std::string(source));
    }
    std::vector<FireKind> kinds;
    const auto& fires = root.at("fires");
    for (std::size_t i = 0; i < fires.size(); ++i) {
        const auto& entry = fires.at(i);
        const auto where = [&](std::string_view field) {
            return std::format("{}: fires[{}].{}", source, i, field);
        };
        if (!entry.is_object() || !entry.contains("group") || !entry.at("group").is_string()) {
            return core::makeError("a fire names its sprite group", where("group"));
        }
        FireKind kind{.group = entry.at("group").get<std::string>()};
        const auto burns = entry.value("burns", std::string{});
        if (burns != "rag" && burns != "flame") {
            return core::makeError(R"("rag" or "flame")", where("burns"));
        }
        kind.rag = burns == "rag";
        if (entry.contains("free")) {
            if (!entry.at("free").is_boolean()) {
                return core::makeError("true or false", where("free"));
            }
            kind.free = entry.at("free").get<bool>();
        }
        const auto number = [&](std::string_view field) -> core::Result<std::optional<float>> {
            const std::string key(field);
            if (!entry.contains(key)) {
                return std::optional<float>{};
            }
            if (!entry.at(key).is_number() || entry.at(key).get<float>() < 0.0f) {
                return core::makeError("a number of pixels", where(field));
            }
            return std::optional<float>(entry.at(key).get<float>());
        };
        for (const auto& [field, into] : {std::pair{"top", &kind.top}, std::pair{"width", &kind.width},
                                          std::pair{"x", &kind.x}, std::pair{"bottom", &kind.bottom},
                                          std::pair{"spread", &kind.spread}, std::pair{"notch", &kind.notch},
                                          std::pair{"light", &kind.light}, std::pair{"stick", &kind.stick},
                                          std::pair{"ceiling", &kind.ceiling}, std::pair{"lift", &kind.lift},
                                          std::pair{"mouth", &kind.mouth}, std::pair{"pace", &kind.pace}}) {
            auto value = number(field);
            if (!value) {
                return value.error();
            }
            *into = value.value();
        }
        if (kind.notch.has_value() != kind.stick.has_value() || (kind.stick && *kind.stick < 1.0f)) {
            return core::makeError("a notch's depth with its sticks' width, at least a pixel",
                                   where("notch"));
        }
        if (!kind.top && (kind.width || kind.x || kind.bottom || kind.spread || kind.notch || kind.ceiling ||
                          kind.lift || kind.mouth)) {
            return core::makeError("a seat's width, middle and pile go with its top", where("top"));
        }
        if (kind.pace && *kind.pace <= 0.0f) {
            return core::makeError("a pace over 0", where("pace"));
        }
        if (kind.bottom.has_value() != kind.spread.has_value() ||
            (kind.bottom && kind.top && *kind.bottom <= *kind.top)) {
            return core::makeError("a pile's bottom under the top, with its spread", where("bottom"));
        }
        if (kind.ceiling && kind.top && *kind.ceiling >= *kind.top) {
            return core::makeError("a flame's ceiling above its top", where("ceiling"));
        }
        kinds.push_back(std::move(kind));
    }
    return kinds;
}

core::Result<std::vector<ObjectLight>> parseObjectLights(std::string_view text, std::string_view source) {
    const auto root = nlohmann::json::parse(text, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return core::makeError("not an object", std::string(source));
    }
    std::vector<ObjectLight> lights;
    if (!root.contains("objects")) {
        return lights;
    }
    const auto& objects = root.at("objects");
    if (!objects.is_array()) {
        return core::makeError("\"objects\" not an array", std::string(source));
    }
    for (std::size_t i = 0; i < objects.size(); ++i) {
        const auto& entry = objects.at(i);
        const auto where = [&](std::string_view field) {
            return std::format("{}: objects[{}].{}", source, i, field);
        };
        if (!entry.is_object() || !entry.contains("object") || !entry.at("object").is_number_unsigned() ||
            entry.at("object").get<std::uint64_t>() > 0xFFFFU) {
            return core::makeError("an object's id", where("object"));
        }
        if (!entry.contains("light") || !entry.at("light").is_number() ||
            entry.at("light").get<float>() <= 0.0f) {
            return core::makeError("a light's reach over 0", where("light"));
        }
        ObjectLight light{.object = entry.at("object").get<std::uint16_t>(),
                          .light = entry.at("light").get<float>()};
        if (entry.contains("strength")) {
            if (!entry.at("strength").is_number() || entry.at("strength").get<float>() <= 0.0f) {
                return core::makeError("a strength over 0", where("strength"));
            }
            light.strength = entry.at("strength").get<float>();
        }
        if (entry.contains("ball")) {
            if (!entry.at("ball").is_boolean()) {
                return core::makeError("true or false", where("ball"));
            }
            light.ball = entry.at("ball").get<bool>();
        }
        if (entry.contains("burstOf")) {
            if (!entry.at("burstOf").is_number_unsigned() ||
                entry.at("burstOf").get<std::uint64_t>() > 0xFFFFU) {
                return core::makeError("a ball's object id", where("burstOf"));
            }
            light.burstOf = entry.at("burstOf").get<std::uint16_t>();
        }
        if (entry.contains("grow")) {
            if (!light.burstOf || !entry.at("grow").is_number() || entry.at("grow").get<float>() < 1.0f) {
                return core::makeError("1 or more, with burstOf", where("grow"));
            }
            light.grow = entry.at("grow").get<float>();
        }
        lights.push_back(light);
    }
    return lights;
}

} // namespace mm6r::assets
