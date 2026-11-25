#include "mm6r/rules/exploration.h"

#include <nlohmann/json.hpp>

#include <format>
#include <string>

#include "rules_file.h"

namespace mm6r::rules {

using core::makeError;
using core::Result;

Result<Exploration> parseExploration(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    const auto exploration = root.find("exploration");
    if (exploration == root.end() || !exploration->is_object()) {
        return makeError("no exploration object", std::format("{}: exploration", source));
    }
    Exploration result;
    const auto cell = exploration->find("cell");
    if (cell == exploration->end() || !cell->is_number() || cell->get<double>() <= 0.0) {
        return makeError("a positive number is required", std::format("{}: exploration.cell", source));
    }
    result.cell = cell->get<float>();
    const auto cells = exploration->find("cells");
    if (cells == exploration->end() || !cells->is_number_integer() || cells->get<int>() <= 0 ||
        cells->get<int>() % 2 != 0) {
        return makeError("a positive even whole number is required",
                         std::format("{}: exploration.cells", source));
    }
    result.cells = cells->get<int>();
    for (const auto& [key, target] :
         {std::pair{"full", &result.full}, std::pair{"partial", &result.partial}}) {
        const auto reach = exploration->find(key);
        if (reach == exploration->end() || !reach->is_object()) {
            return makeError("an object is required", std::format("{}: exploration.{}", source, key));
        }
        struct Field {
            const char* key;
            int* target;
            int least;
            int most;
        };
        for (const Field& field :
             {Field{.key = "radiusSquared", .target = &target->radiusSquared, .least = 0, .most = 1000000},
              Field{.key = "from", .target = &target->from, .least = -1000, .most = 0},
              Field{.key = "to", .target = &target->to, .least = 0, .most = 1000}}) {
            const auto value = reach->find(field.key);
            if (value == reach->end() || !value->is_number_integer() || value->get<int>() < field.least ||
                value->get<int>() > field.most) {
                return makeError(
                    std::format("a whole number from {} to {} is required", field.least, field.most),
                    std::format("{}: exploration.{}.{}", source, key, field.key));
            }
            *field.target = value->get<int>();
        }
    }
    return result;
}

Result<Exploration> loadExploration(const std::filesystem::path& file) {
    const auto text = readRulesFile(file);
    if (!text) {
        return text.error();
    }
    return parseExploration(text.value(), file.generic_string());
}

} // namespace mm6r::rules
