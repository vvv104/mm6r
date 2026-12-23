// The real maps drawn with the world shader's rule show no seam along the
// edges between faces nearly in one plane. Needs the original data under
// MM6R_DATA_PATH; skipped otherwise.
#include "mm6r/assets/asset_catalog.h"
#include "mm6r/assets/indoor_mesh.h"
#include "mm6r/assets/outdoor_mesh.h"
#include "mm6r/assets/texture_seams.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <format>
#include <map>
#include <optional>
#include <ostream>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "support/data_path.h"

using mm6r::assets::AssetCatalog;

namespace {

// The textures' levels as the game loads them, kept across the maps.
class Textures {
public:
    explicit Textures(const AssetCatalog& catalog) : m_catalog(catalog) {}

    std::span<const mm6r::core::Image> levels(std::string_view name) {
        auto found = m_levels.find(name);
        if (found == m_levels.end()) {
            found = m_levels.emplace(std::string(name), m_catalog.textureLevels(name)).first;
        }
        return found->second;
    }

    std::optional<mm6r::IVec2> size(std::string_view name) {
        const auto chain = levels(name);
        if (chain.empty() || chain.front().empty()) {
            return std::nullopt;
        }
        return mm6r::IVec2{static_cast<int>(chain.front().width()), static_cast<int>(chain.front().height())};
    }

private:
    const AssetCatalog& m_catalog;
    std::map<std::string, std::vector<mm6r::core::Image>, std::less<>> m_levels;
};

// The seams of a map as lines to put the party there (--map, --at).
std::string described(std::string_view file, const std::vector<mm6r::assets::TextureSeam>& seams) {
    std::string out;
    for (std::size_t i = 0; i < std::min<std::size_t>(seams.size(), 12); ++i) {
        const auto& seam = seams[i];
        out += std::format("  --map={} --at={},{},{},0  {} level {} contrast {:.2f}\n", file,
                           std::lround(seam.at.x), std::lround(seam.at.y), std::lround(seam.at.z),
                           seam.texture, seam.level, seam.contrast);
    }
    return out;
}

} // namespace

TEST_CASE("data: no map shows a seam of its textures along the edges of faces in one plane" *
          doctest::skip(!mm6r::test::hasData())) {
    auto catalog = AssetCatalog::open(*mm6r::test::dataPath());
    REQUIRE(catalog.ok());
    Textures textures(catalog.value());
    const auto lookup = [&textures](std::string_view name) { return textures.levels(name); };
    const auto sizes = [&textures](std::string_view name) { return textures.size(name); };
    std::size_t total = 0;
    std::string report;
    for (const auto& name : catalog.value().outdoorMaps()) {
        const auto map = catalog.value().outdoorMap(name);
        REQUIRE(map.ok());
        const auto mesh = mm6r::assets::buildOutdoorMesh(map.value().geometry, catalog.value().tiles(), sizes,
                                                         &catalog.value().textureFrames());
        const auto seams = mm6r::assets::findTextureSeams(mesh, lookup);
        total += seams.size();
        if (!seams.empty()) {
            report += std::format("{}.odm: {} seams\n", name, seams.size()) + described(name + ".odm", seams);
        }
    }
    for (const auto& name : catalog.value().indoorMaps()) {
        const auto map = catalog.value().indoorMap(name);
        REQUIRE(map.ok());
        const auto mesh = mm6r::assets::buildIndoorMesh(map.value().geometry, &map.value().state, sizes,
                                                        &catalog.value().textureFrames());
        const auto seams = mm6r::assets::findTextureSeams(mesh, lookup);
        total += seams.size();
        if (!seams.empty()) {
            report += std::format("{}.blv: {} seams\n", name, seams.size()) + described(name + ".blv", seams);
        }
    }
    INFO(report);
    CHECK(total == 0);
}
