#pragma once

#include "mm6r/core/result.h"
#include "mm6r/core/types.h"

#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::ui {

// What a cut stone is made of: the light it lets through over `thickness`
// units of it (0 to 1 a channel), and how much it bends light.
struct GemMaterial {
    Vec3 colour{1.0f};
    float refraction = 1.5f; // the refractive index
};

// A cut stone of the interface (06-ui-overlay.md), read from ui/models/*.json:
// a convex solid, the faces it is cut to (each an outward normal and the
// offset along it: a point p is inside when dot(normal, p) <= offset), in units
// of x to the right, y down and z towards the viewer, `extent` units across
// the rectangle it is drawn in, centred on it; and the materials it can be of.
struct GemModel {
    Vec2 extent{1.0f};
    std::vector<Vec4> faces;
    float thickness = 1.0f; // of the stone that a material's colour is given for
    float glow = 0.0f;      // the light the stone gives of itself where it is `thickness` thick, a share
                            // of its material's colour
    std::map<std::string, GemMaterial, std::less<>> materials;
};

// The most faces a stone may have (as many as the shader takes).
inline constexpr std::size_t kMaxGemFaces = 32;

// Reads a model: {"extent": [w, h], "faces": [[nx, ny, nz, offset], ...],
// "thickness": t, "glow": g, "materials": {"<name>": {"colour": [r, g, b],
// "refraction": n}, ...}}; normals of length 1, 4 to kMaxGemFaces faces, glow
// 0 or more, colours in (0, 1], refraction at least 1. `name` is for the
// messages.
[[nodiscard]] core::Result<GemModel> parseGemModel(std::string_view text, std::string_view name);

// How much light a unit of `material` takes, a channel (for a stone of
// `model`'s thickness letting its colour through).
[[nodiscard]] Vec3 absorption(const GemModel& model, const GemMaterial& material);

// The light a stone of `model` and `material` gives of itself where it is the
// model's thickness thick: its glow share of the material's colour.
[[nodiscard]] Vec3 glow(const GemModel& model, const GemMaterial& material);

} // namespace mm6r::ui
