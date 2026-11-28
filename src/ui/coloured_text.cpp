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

std::vector<std::vector<ColouredRun>> wrapRuns(const std::vector<ColouredRun>& runs, float width,
                                               const std::function<float(std::string_view)>& measure) {
    // The words between spaces, each of its coloured pieces, and the colour
    // of the space before it.
    struct Word {
        std::vector<ColouredRun> pieces;
        u32 space = 0;
        [[nodiscard]] std::string plain() const {
            std::string text;
            for (const auto& piece : pieces) {
                text += piece.text;
            }
            return text;
        }
    };
    std::vector<Word> words;
    bool spaced = true;
    for (const auto& run : runs) {
        for (const char c : run.text) {
            if (c == ' ') {
                spaced = true;
                if (!words.empty()) {
                    words.back().space = run.colour; // taken by the next word below
                }
                continue;
            }
            if (spaced) {
                words.push_back({.pieces = {}, .space = words.empty() ? run.colour : words.back().space});
                spaced = false;
            }
            auto& pieces = words.back().pieces;
            if (pieces.empty() || pieces.back().colour != run.colour) {
                pieces.push_back({.text = std::string(1, c), .colour = run.colour});
            } else {
                pieces.back().text += c;
            }
        }
    }
    std::vector<std::vector<ColouredRun>> lines;
    std::string plain; // the line so far, to measure
    const auto add = [](std::vector<ColouredRun>& line, const std::string& text, u32 colour) {
        if (!line.empty() && line.back().colour == colour) {
            line.back().text += text;
        } else {
            line.push_back({.text = text, .colour = colour});
        }
    };
    for (const auto& word : words) {
        const auto text = word.plain();
        std::string longer = plain;
        longer.append(" ").append(text);
        if (lines.empty() || (!plain.empty() && measure(longer) > width)) {
            lines.emplace_back();
            plain.clear();
        }
        auto& line = lines.back();
        if (!plain.empty()) {
            add(line, " ", word.space);
            plain += " ";
        }
        for (const auto& piece : word.pieces) {
            add(line, piece.text, piece.colour);
        }
        plain += text;
    }
    return lines;
}

std::vector<std::vector<ColouredRun>> wrapParagraphs(const std::vector<ColouredRun>& runs, float width,
                                                     const std::function<float(std::string_view)>& measure) {
    std::vector<std::vector<ColouredRun>> lines;
    std::vector<ColouredRun> paragraph;
    const auto wrapOne = [&] {
        auto wrapped = wrapRuns(paragraph, width, measure);
        if (wrapped.empty()) {
            lines.emplace_back();
        }
        for (auto& line : wrapped) {
            lines.push_back(std::move(line));
        }
        paragraph.clear();
    };
    for (const auto& run : runs) {
        std::string_view text = run.text;
        for (auto at = text.find('\n'); at != std::string_view::npos; at = text.find('\n')) {
            if (at > 0) {
                paragraph.push_back({.text = std::string(text.substr(0, at)), .colour = run.colour});
            }
            wrapOne();
            text.remove_prefix(at + 1);
        }
        if (!text.empty()) {
            paragraph.push_back({.text = std::string(text), .colour = run.colour});
        }
    }
    wrapOne();
    return lines;
}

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
