#include "mm6r/ui/gem_model.h"

#include <nlohmann/json.hpp>

#include <cmath>
#include <format>
#include <optional>

namespace mm6r::ui {

using core::makeError;
using core::Result;

namespace {

// `count` numbers of `value`, or nothing.
std::optional<std::vector<float>> numbers(const nlohmann::json& value, std::size_t count) {
    if (!value.is_array() || value.size() != count) {
        return std::nullopt;
    }
    std::vector<float> result;
    for (const auto& item : value) {
        if (!item.is_number()) {
            return std::nullopt;
        }
        result.push_back(item.get<float>());
    }
    return result;
}

} // namespace

Result<GemModel> parseGemModel(std::string_view text, std::string_view name) {
    const auto root = nlohmann::json::parse(text, nullptr, /*allow_exceptions=*/false);
    if (!root.is_object()) {
        return makeError(std::format("{}: an object is required", name));
    }
    GemModel model;
    const auto extent = root.contains("extent") ? numbers(root["extent"], 2) : std::nullopt;
    if (!extent || (*extent)[0] <= 0.0f || (*extent)[1] <= 0.0f) {
        return makeError(std::format("{}: extent: two numbers above 0 are required", name));
    }
    model.extent = Vec2((*extent)[0], (*extent)[1]);
    const auto& faces = root.contains("faces") ? root["faces"] : nlohmann::json();
    if (!faces.is_array() || faces.size() < 4 || faces.size() > kMaxGemFaces) {
        return makeError(std::format("{}: faces: 4 to {} faces are required", name, kMaxGemFaces));
    }
    for (std::size_t i = 0; i < faces.size(); ++i) {
        const auto face = numbers(faces[i], 4);
        constexpr float kSlack = 1e-3f;
        if (!face || std::abs(std::hypot((*face)[0], (*face)[1], (*face)[2]) - 1.0f) > kSlack) {
            return makeError(
                std::format("{}: faces.{}: a normal of length 1 and an offset are required", name, i));
        }
        model.faces.emplace_back((*face)[0], (*face)[1], (*face)[2], (*face)[3]);
    }
    if (!root.contains("thickness") || !root["thickness"].is_number() ||
        root["thickness"].get<float>() <= 0.0f) {
        return makeError(std::format("{}: thickness: a number above 0 is required", name));
    }
    model.thickness = root["thickness"].get<float>();
    if (!root.contains("glow") || !root["glow"].is_number() || root["glow"].get<float>() < 0.0f) {
        return makeError(std::format("{}: glow: a number of 0 or more is required", name));
    }
    model.glow = root["glow"].get<float>();
    const auto& materials = root.contains("materials") ? root["materials"] : nlohmann::json();
    if (!materials.is_object()) {
        return makeError(std::format("{}: materials: an object is required", name));
    }
    for (const auto& [key, value] : materials.items()) {
        const auto colour =
            value.is_object() && value.contains("colour") ? numbers(value["colour"], 3) : std::nullopt;
        const bool through = colour && (*colour)[0] > 0.0f && (*colour)[1] > 0.0f && (*colour)[2] > 0.0f &&
                             (*colour)[0] <= 1.0f && (*colour)[1] <= 1.0f && (*colour)[2] <= 1.0f;
        if (!through) {
            return makeError(
                std::format("{}: materials.{}.colour: three numbers in (0, 1] are required", name, key));
        }
        if (!value.contains("refraction") || !value["refraction"].is_number() ||
            value["refraction"].get<float>() < 1.0f) {
            return makeError(
                std::format("{}: materials.{}.refraction: a number of 1 or more is required", name, key));
        }
        model.materials.emplace(key, GemMaterial{.colour = Vec3((*colour)[0], (*colour)[1], (*colour)[2]),
                                                 .refraction = value["refraction"].get<float>()});
    }
    return model;
}

Vec3 absorption(const GemModel& model, const GemMaterial& material) {
    return Vec3(-std::log(material.colour.x), -std::log(material.colour.y), -std::log(material.colour.z)) /
           model.thickness;
}

Vec3 glow(const GemModel& model, const GemMaterial& material) {
    return material.colour * model.glow;
}

} // namespace mm6r::ui
