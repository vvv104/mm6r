#include "mm6r/ui/strings.h"

#include <nlohmann/json.hpp>

#include <format>
#include <fstream>
#include <iterator>

namespace mm6r::ui {

using core::makeError;
using core::Result;

namespace {

Result<void> collect(const nlohmann::json& object, const std::string& prefix, std::string_view source,
                     std::map<std::string, std::string, std::less<>>& out) {
    for (const auto& [key, value] : object.items()) {
        const auto name = prefix.empty() ? key : std::format("{}.{}", prefix, key);
        if (value.is_string()) {
            out.emplace(name, value.get<std::string>());
        } else if (value.is_object()) {
            if (auto nested = collect(value, name, source, out); !nested) {
                return nested;
            }
        } else {
            return makeError("a string or an object is required", std::format("{}: {}", source, name));
        }
    }
    return {};
}

} // namespace

Result<Strings> Strings::parse(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    Strings strings;
    if (auto read = collect(root, {}, source, strings.m_strings); !read) {
        return read.error();
    }
    return strings;
}

Result<Strings> Strings::load(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        return makeError("cannot open", file.generic_string());
    }
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    return parse(text, file.generic_string());
}

std::string Strings::get(std::string_view key) const {
    const auto found = m_strings.find(key);
    return found != m_strings.end() ? found->second : std::format("[{}]", key);
}

bool Strings::has(std::string_view key) const {
    return m_strings.find(key) != m_strings.end();
}

std::string resolveText(std::string_view text, const Strings& strings, const Bindings& bindings) {
    if (text.starts_with('@')) {
        return strings.get(text.substr(1));
    }
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if ((c == '{' || c == '}') && i + 1 < text.size() && text[i + 1] == c) {
            out += c;
            ++i;
            continue;
        }
        if (c == '{') {
            const auto close = text.find('}', i);
            if (close == std::string_view::npos) {
                out += text.substr(i);
                break;
            }
            if (bindings) {
                out += bindings(text.substr(i + 1, close - i - 1)).value_or("");
            }
            i = close;
            continue;
        }
        out += c;
    }
    return out;
}

} // namespace mm6r::ui
