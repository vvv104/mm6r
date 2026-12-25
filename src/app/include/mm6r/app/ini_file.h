#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mm6r::app {

// A settings file as the original's mm6.ini (GrayFace's patch): [sections]
// of Key=value lines, each maybe followed by its comment lines (" ; ...").
// It is kept as its lines, so that what is written back differs only in the
// values set: the original's own settings and comments stay as they are.
// Sections and keys are found whatever their case, as Windows finds them.
class IniFile {
public:
    [[nodiscard]] static IniFile parse(std::string_view text);

    [[nodiscard]] bool hasSection(std::string_view section) const;
    // The value of `key` in `section`, without the spaces round it.
    [[nodiscard]] std::optional<std::string> get(std::string_view section, std::string_view key) const;
    // The keys and values of `section`, in their order.
    [[nodiscard]] std::vector<std::pair<std::string, std::string>> entries(std::string_view section) const;
    // `key` of `section` to `value`: in its line if it is there, else a line
    // after the section's last one, the section added at the end if missing.
    void set(std::string_view section, std::string_view key, std::string_view value);
    // `key` of `section` taken out, with its comment lines; nothing if it is not there.
    void erase(std::string_view section, std::string_view key);
    // `text` (a whole section, a template's) added at the end, after a blank line.
    void append(std::string_view text);
    // The file, its lines ended as they were read (CR LF for a new one).
    [[nodiscard]] std::string text() const;

private:
    struct Place {
        std::size_t begin = 0; // the section's header line
        std::size_t end = 0;   // past its last line
    };
    [[nodiscard]] std::optional<Place> find(std::string_view section) const;
    [[nodiscard]] std::optional<std::size_t> lineOf(const Place& place, std::string_view key) const;

    std::vector<std::string> m_lines;
    std::string m_newline = "\r\n";
};

} // namespace mm6r::app
