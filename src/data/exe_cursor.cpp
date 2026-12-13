#include "mm6r/data/exe_cursor.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>

namespace mm6r::data {

namespace {

constexpr std::uint32_t kGroupCursor = 12;
constexpr std::uint32_t kCursor = 1;
constexpr std::uint32_t kHighBit = 0x80000000U;

// A little-endian number of `width` bytes at `at`, if it is there.
std::optional<std::uint32_t> number(std::span<const std::byte> bytes, std::size_t at, std::size_t width) {
    if (at > bytes.size() || bytes.size() - at < width) {
        return std::nullopt;
    }
    std::uint32_t value = 0;
    for (std::size_t i = 0; i < width; ++i) {
        value |= std::to_integer<std::uint32_t>(bytes[at + i]) << (8U * i);
    }
    return value;
}

char lower(char ch) {
    return ch >= 'A' && ch <= 'Z' ? static_cast<char>(ch - 'A' + 'a') : ch;
}

class Resources {
public:
    explicit Resources(std::span<const std::byte> exe) : m_exe(exe) {}

    // Finds the resource directory; false if it is not a program with one.
    bool open() {
        constexpr std::size_t kPeOffset = 0x3C;
        constexpr std::uint32_t kSignature = 0x00004550; // "PE\0\0"
        constexpr std::uint32_t kPe32Plus = 0x20B;
        constexpr std::size_t kDirectories = 96;
        constexpr std::size_t kDirectoriesPlus = 112;
        constexpr std::size_t kResourceEntry = 16;
        const auto pe = number(m_exe, kPeOffset, 4);
        if (!pe || number(m_exe, *pe, 4) != kSignature) {
            return false;
        }
        const auto sections = number(m_exe, *pe + 6, 2);
        const auto optional = number(m_exe, *pe + 20, 2);
        const auto magic = number(m_exe, *pe + 24, 2);
        if (!sections || !optional || !magic) {
            return false;
        }
        m_sections = *sections;
        m_sectionTable = *pe + 24 + *optional;
        const auto directories = *pe + 24 + (*magic == kPe32Plus ? kDirectoriesPlus : kDirectories);
        const auto rva = number(m_exe, directories + kResourceEntry, 4);
        const auto at = rva && *rva != 0 ? offsetOf(*rva) : std::nullopt;
        m_root = at.value_or(0);
        return at.has_value();
    }

    // The data of the resource of `type` named `name` or numbered `id`, its
    // first language.
    std::optional<std::span<const std::byte>> find(std::uint32_t type, std::string_view name,
                                                   std::uint32_t id) const {
        const auto byType = entry(0, [type](std::uint32_t key) { return key == type; });
        if (!byType || (*byType & kHighBit) == 0) {
            return std::nullopt;
        }
        const auto byName = entry(*byType & ~kHighBit, [this, name, id](std::uint32_t key) {
            return name.empty() ? key == id : (key & kHighBit) != 0 && named(key & ~kHighBit, name);
        });
        if (!byName || (*byName & kHighBit) == 0) {
            return std::nullopt;
        }
        const auto language = entry(*byName & ~kHighBit, [](std::uint32_t) { return true; });
        if (!language || (*language & kHighBit) != 0) {
            return std::nullopt;
        }
        const auto rva = number(m_exe, m_root + *language, 4);
        const auto size = number(m_exe, m_root + *language + 4, 4);
        const auto at = rva ? offsetOf(*rva) : std::nullopt;
        if (!at || !size || *at > m_exe.size() || m_exe.size() - *at < *size) {
            return std::nullopt;
        }
        return m_exe.subspan(*at, *size);
    }

private:
    std::optional<std::size_t> offsetOf(std::uint32_t rva) const {
        constexpr std::size_t kSection = 40;
        for (std::size_t i = 0; i < m_sections; ++i) {
            const auto at = m_sectionTable + (i * kSection);
            const auto virtualSize = number(m_exe, at + 8, 4);
            const auto address = number(m_exe, at + 12, 4);
            const auto rawSize = number(m_exe, at + 16, 4);
            const auto raw = number(m_exe, at + 20, 4);
            if (!virtualSize || !address || !rawSize || !raw) {
                return std::nullopt;
            }
            const auto size = std::max(*virtualSize, *rawSize);
            if (rva >= *address && rva - *address < size) {
                return std::size_t{*raw} + (rva - *address);
            }
        }
        return std::nullopt;
    }

    // The data field of the first entry of the directory at `directory`
    // whose name or number `matches`.
    template <typename Match>
    std::optional<std::uint32_t> entry(std::uint32_t directory, Match matches) const {
        const auto at = m_root + directory;
        const auto named = number(m_exe, at + 12, 2);
        const auto numbered = number(m_exe, at + 14, 2);
        if (!named || !numbered) {
            return std::nullopt;
        }
        for (std::size_t k = 0; k < std::size_t{*named} + *numbered; ++k) {
            const auto key = number(m_exe, at + 16 + (8 * k), 4);
            const auto data = number(m_exe, at + 20 + (8 * k), 4);
            if (!key || !data) {
                return std::nullopt;
            }
            if (matches(*key)) {
                return data;
            }
        }
        return std::nullopt;
    }

    // Whether the name at `at` (u16 length, UTF-16) is `name`, case aside.
    bool named(std::uint32_t at, std::string_view name) const {
        const auto length = number(m_exe, m_root + at, 2);
        if (!length || *length != name.size()) {
            return false;
        }
        for (std::size_t i = 0; i < name.size(); ++i) {
            const auto ch = number(m_exe, m_root + at + 2 + (2 * i), 2);
            constexpr std::uint32_t kAscii = 0x80;
            if (!ch || *ch >= kAscii || lower(static_cast<char>(*ch)) != lower(name[i])) {
                return false;
            }
        }
        return true;
    }

    std::span<const std::byte> m_exe;
    std::size_t m_sections = 0;
    std::size_t m_sectionTable = 0;
    std::size_t m_root = 0;
};

} // namespace

core::Result<ExeCursor> readExeCursor(std::span<const std::byte> exe, std::string_view name,
                                      std::string_view source) {
    const auto fail = [&](std::string_view what) {
        return core::makeError(std::string(what), std::string(source) + ": " + std::string(name));
    };
    Resources resources(exe);
    if (!resources.open()) {
        return fail("not a program with resources");
    }
    const auto group = resources.find(kGroupCursor, name, 0);
    constexpr std::size_t kGroupHeader = 6;
    constexpr std::size_t kGroupNumber = 12;
    const auto first = group ? number(*group, kGroupHeader + kGroupNumber, 2) : std::nullopt;
    if (!first) {
        return fail("no such cursor");
    }
    const auto cursor = resources.find(kCursor, {}, *first);
    if (!cursor) {
        return fail("the cursor's picture is missing");
    }
    // The hot spot, then the bitmap: 40 bytes of header, two colours, the
    // colour mask and the transparency mask, rows bottom up.
    const auto bytes = *cursor;
    constexpr std::size_t kBitmap = 4;
    constexpr std::size_t kHeader = 40;
    constexpr std::size_t kColours = 2;
    const auto hotX = number(bytes, 0, 2);
    const auto hotY = number(bytes, 2, 2);
    const auto header = number(bytes, kBitmap, 4);
    const auto width = number(bytes, kBitmap + 4, 4);
    const auto twice = number(bytes, kBitmap + 8, 4);
    const auto bits = number(bytes, kBitmap + 14, 2);
    constexpr std::uint32_t kLargest = 256;
    if (!hotX || !hotY || header != kHeader || !width || !twice || bits != 1 || *width == 0 ||
        *width > kLargest || *twice == 0 || *twice > 2 * kLargest || *twice % 2 != 0) {
        return fail("not a 1-bit cursor");
    }
    const std::uint32_t height = *twice / 2;
    const std::size_t stride = std::size_t{(*width + 31) / 32} * 4;
    constexpr std::size_t colours = kBitmap + kHeader;
    const std::size_t colourMask = colours + (kColours * 4);
    const std::size_t transparency = colourMask + (stride * height);
    if (bytes.size() < transparency + (stride * height)) {
        return fail("the cursor's picture is cut short");
    }
    const auto bit = [&bytes, stride](std::size_t mask, std::size_t row, std::size_t x) {
        const auto byte = std::to_integer<unsigned>(bytes[mask + (row * stride) + (x / 8)]);
        return ((byte >> (7 - (x % 8))) & 1U) != 0;
    };
    const auto colour = [&bytes](bool second) {
        const std::size_t at = colours + (second ? 4 : 0);
        return core::Rgba8{.r = static_cast<u8>(bytes[at + 2]),
                           .g = static_cast<u8>(bytes[at + 1]),
                           .b = static_cast<u8>(bytes[at]),
                           .a = 255};
    };
    ExeCursor out{.image = core::Image(*width, height),
                  .hotX = static_cast<int>(*hotX),
                  .hotY = static_cast<int>(*hotY)};
    for (std::uint32_t y = 0; y < height; ++y) {
        const std::size_t row = height - 1 - y;
        for (std::uint32_t x = 0; x < *width; ++x) {
            const bool clear = bit(transparency, row, x);
            const bool lit = bit(colourMask, row, x);
            // Transparent where the mask lets the screen through, unless the
            // colour turns it over (drawn here in the second colour).
            out.image.at(x, y) = clear && !lit ? core::Rgba8{} : colour(lit);
        }
    }
    return out;
}

} // namespace mm6r::data
