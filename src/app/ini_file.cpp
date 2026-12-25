#include "mm6r/app/ini_file.h"

#include <algorithm>
#include <cctype>
#include <cstddef>

namespace mm6r::app {

namespace {

std::string_view trimmed(std::string_view text) {
    const auto space = [](char c) { return c == ' ' || c == '\t'; };
    while (!text.empty() && space(text.front())) {
        text.remove_prefix(1);
    }
    while (!text.empty() && space(text.back())) {
        text.remove_suffix(1);
    }
    return text;
}

bool sameName(std::string_view a, std::string_view b) {
    return std::ranges::equal(a, b, [](char x, char y) {
        return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
    });
}

// The name of a section's header line "[name]", if it is one.
std::optional<std::string_view> headerOf(std::string_view line) {
    line = trimmed(line);
    if (line.size() < 2 || line.front() != '[' || line.back() != ']') {
        return std::nullopt;
    }
    return trimmed(line.substr(1, line.size() - 2));
}

// The key and the value of a "Key=value" line; none for a comment or a blank.
std::optional<std::pair<std::string_view, std::string_view>> entryOf(std::string_view line) {
    const auto text = trimmed(line);
    if (text.empty() || text.front() == ';' || text.front() == '#' || text.front() == '[') {
        return std::nullopt;
    }
    const auto equals = text.find('=');
    if (equals == std::string_view::npos) {
        return std::nullopt;
    }
    return std::pair{trimmed(text.substr(0, equals)), trimmed(text.substr(equals + 1))};
}

} // namespace

IniFile IniFile::parse(std::string_view text) {
    IniFile out;
    if (text.find("\r\n") == std::string_view::npos && text.find('\n') != std::string_view::npos) {
        out.m_newline = "\n";
    }
    while (!text.empty()) {
        const auto end = text.find('\n');
        auto line = text.substr(0, end);
        if (!line.empty() && line.back() == '\r') {
            line.remove_suffix(1);
        }
        out.m_lines.emplace_back(line);
        text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
    }
    return out;
}

std::optional<IniFile::Place> IniFile::find(std::string_view section) const {
    for (std::size_t i = 0; i < m_lines.size(); ++i) {
        const auto name = headerOf(m_lines[i]);
        if (!name || !sameName(*name, section)) {
            continue;
        }
        std::size_t end = i + 1;
        while (end < m_lines.size() && !headerOf(m_lines[end])) {
            ++end;
        }
        return Place{.begin = i, .end = end};
    }
    return std::nullopt;
}

std::optional<std::size_t> IniFile::lineOf(const Place& place, std::string_view key) const {
    for (std::size_t i = place.begin + 1; i < place.end; ++i) {
        if (const auto entry = entryOf(m_lines[i]); entry && sameName(entry->first, key)) {
            return i;
        }
    }
    return std::nullopt;
}

bool IniFile::hasSection(std::string_view section) const {
    return find(section).has_value();
}

std::optional<std::string> IniFile::get(std::string_view section, std::string_view key) const {
    const auto place = find(section);
    if (!place) {
        return std::nullopt;
    }
    const auto line = lineOf(*place, key);
    if (!line) {
        return std::nullopt;
    }
    const auto entry = entryOf(m_lines[*line]);
    if (!entry) {
        return std::nullopt;
    }
    return std::string(entry->second);
}

std::vector<std::pair<std::string, std::string>> IniFile::entries(std::string_view section) const {
    std::vector<std::pair<std::string, std::string>> out;
    if (const auto place = find(section)) {
        for (std::size_t i = place->begin + 1; i < place->end; ++i) {
            if (const auto entry = entryOf(m_lines[i])) {
                out.emplace_back(entry->first, entry->second);
            }
        }
    }
    return out;
}

void IniFile::set(std::string_view section, std::string_view key, std::string_view value) {
    auto place = find(section);
    if (!place) {
        if (!m_lines.empty() && !trimmed(m_lines.back()).empty()) {
            m_lines.emplace_back();
        }
        m_lines.push_back("[" + std::string(section) + "]");
        place = Place{.begin = m_lines.size() - 1, .end = m_lines.size()};
    }
    const std::string line = std::string(key) + "=" + std::string(value);
    if (const auto at = lineOf(*place, key)) {
        m_lines[*at] = line;
        return;
    }
    // After the section's last line that is not blank.
    std::size_t at = place->end;
    while (at > place->begin + 1 && trimmed(m_lines[at - 1]).empty()) {
        --at;
    }
    m_lines.insert(m_lines.begin() + static_cast<std::ptrdiff_t>(at), line);
}

void IniFile::erase(std::string_view section, std::string_view key) {
    const auto place = find(section);
    if (!place) {
        return;
    }
    const auto at = lineOf(*place, key);
    if (!at) {
        return;
    }
    std::size_t end = *at + 1;
    while (end < place->end && trimmed(m_lines[end]).starts_with(';')) {
        ++end;
    }
    // A blank line after it too, when one is before it.
    if (end < place->end && trimmed(m_lines[end]).empty() && *at > 0 && trimmed(m_lines[*at - 1]).empty()) {
        ++end;
    }
    m_lines.erase(m_lines.begin() + static_cast<std::ptrdiff_t>(*at),
                  m_lines.begin() + static_cast<std::ptrdiff_t>(end));
}

void IniFile::append(std::string_view text) {
    if (!m_lines.empty() && !trimmed(m_lines.back()).empty()) {
        m_lines.emplace_back();
    }
    const auto added = parse(text);
    m_lines.insert(m_lines.end(), added.m_lines.begin(), added.m_lines.end());
}

std::string IniFile::text() const {
    std::string out;
    for (const auto& line : m_lines) {
        out += line;
        out += m_newline;
    }
    return out;
}

} // namespace mm6r::app
