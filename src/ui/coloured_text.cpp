#include "mm6r/ui/coloured_text.h"

#include <format>

namespace mm6r::ui {

namespace {

constexpr std::size_t kDigits = 6;

int hexValue(char c) noexcept {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    return -1;
}

} // namespace

std::string coloured(std::string_view text, u32 rgba) {
    return std::format("{}{:06X}{}{}", kColourMark, rgba >> 8U, text, kColourEnd);
}

std::vector<ColouredRun> colouredRuns(std::string_view text, u32 base) {
    std::vector<ColouredRun> runs;
    u32 colour = base;
    std::string run;
    const auto flush = [&] {
        if (!run.empty()) {
            runs.push_back({.text = std::move(run), .colour = colour});
            run.clear();
        }
    };
    for (std::size_t at = 0; at < text.size(); ++at) {
        if (text[at] == kColourEnd) {
            flush();
            colour = base;
            continue;
        }
        if (text[at] != kColourMark) {
            run += text[at];
            continue;
        }
        flush();
        if (at + kDigits >= text.size()) {
            break; // an unfinished mark ends the text
        }
        u32 rgb = 0;
        bool good = true;
        for (std::size_t i = 1; i <= kDigits; ++i) {
            const int digit = hexValue(text[at + i]);
            good = good && digit >= 0;
            rgb = (rgb << 4U) | static_cast<u32>(digit < 0 ? 0 : digit);
        }
        if (!good) {
            break;
        }
        colour = (rgb << 8U) | (base & 0xFFU);
        at += kDigits;
    }
    flush();
    return runs;
}

} // namespace mm6r::ui
