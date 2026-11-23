#pragma once

#include "mm6r/core/result.h"
#include "mm6r/ui/layout.h"

#include <filesystem>
#include <map>
#include <string>
#include <string_view>

namespace mm6r::ui {

// The strings of our own interface by key (lang/<language>.json, ADR-0009):
// a JSON object of keys to strings, objects nesting keys with dots
// ("menu": {"quit": "Quit"} is "menu.quit").
class Strings {
public:
    [[nodiscard]] static core::Result<Strings> parse(std::string_view json, std::string_view source);
    [[nodiscard]] static core::Result<Strings> load(const std::filesystem::path& file);

    // The string of `key`; the key itself in brackets if there is none, so
    // a missing string shows and is not empty.
    [[nodiscard]] std::string get(std::string_view key) const;
    [[nodiscard]] bool has(std::string_view key) const;

private:
    std::map<std::string, std::string, std::less<>> m_strings;
};

// The text of a label: "@key" the string of `key`; otherwise the text with
// every "{path}" replaced by what `bindings` reads for it (empty if it reads
// nothing). "{{" and "}}" stand for braces.
[[nodiscard]] std::string resolveText(std::string_view text, const Strings& strings,
                                      const Bindings& bindings);

} // namespace mm6r::ui
