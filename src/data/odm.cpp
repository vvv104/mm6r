#include "mm6r/data/odm.h"

#include <algorithm>
#include <format>
#include <optional>

#include "map_records.h"
#include "record_reader.h"

namespace mm6r::data {

using core::makeError;
using core::Result;

namespace {

constexpr std::size_t kNameSize = 32;
constexpr std::size_t kModelHeaderSize = 188;
constexpr std::size_t kFaceSize = 308;
constexpr std::size_t kFaceSlots = 20;
constexpr std::size_t kTextureNameSize = 10;
constexpr std::size_t kCellCount = kOdmCells * kOdmCells;

std::vector<std::int16_t> readSlots(RecordReader& in) {
    std::vector<std::int16_t> values(kFaceSlots);
    for (auto& v : values) {
        v = in.get<std::int16_t>();
    }
    return values;
}

OdmFace readFace(RecordReader& in) {
    OdmFace face;
    for (auto& n : face.normal) {
        n = in.get<std::int32_t>();
    }
    face.distance = in.get<std::int32_t>();
    for (auto& h : face.floorHeight) {
        h = in.get<std::int32_t>();
    }
    face.attributes = in.get<std::uint32_t>();
    std::vector<std::uint16_t> ids(kFaceSlots);
    for (auto& id : ids) {
        id = in.get<std::uint16_t>();
    }
    face.textureU = readSlots(in);
    face.textureV = readSlots(in);
    face.xDisplacements = readSlots(in);
    face.yDisplacements = readSlots(in);
    face.zDisplacements = readSlots(in);
    in.skip(2); // run-time bitmap
    face.textureDeltaU = in.get<std::int16_t>();
    face.textureDeltaV = in.get<std::int16_t>();
    face.bounds.minX = in.get<std::int16_t>();
    face.bounds.maxX = in.get<std::int16_t>();
    face.bounds.minY = in.get<std::int16_t>();
    face.bounds.maxY = in.get<std::int16_t>();
    face.bounds.minZ = in.get<std::int16_t>();
    face.bounds.maxZ = in.get<std::int16_t>();
    face.cogNumber = in.get<std::int16_t>();
    face.event = in.get<std::int16_t>();
    face.cogTrigger = in.get<std::int16_t>();
    face.unknown128 = in.get<std::int16_t>();
    for (auto& b : face.unknown12A) {
        b = in.get<std::uint8_t>();
    }
    const std::size_t count = in.get<std::uint8_t>();
    face.polygonType = in.get<std::uint8_t>();
    face.unknown130 = in.get<std::uint8_t>();
    face.unknown131 = in.get<std::uint8_t>();
    in.skip(2);
    if (count > kFaceSlots) {
        in.fail(std::format("model face with {} vertices", count));
        return face;
    }
    ids.resize(count);
    face.vertices = std::move(ids);
    for (auto* values :
         {&face.textureU, &face.textureV, &face.xDisplacements, &face.yDisplacements, &face.zDisplacements}) {
        values->resize(count);
    }
    return face;
}

std::vector<std::uint8_t> readGrid(RecordReader& in) {
    const auto bytes = in.bytes(kCellCount);
    std::vector<std::uint8_t> grid(bytes.size());
    std::ranges::transform(bytes, grid.begin(), [](std::byte b) { return static_cast<std::uint8_t>(b); });
    return grid;
}

std::optional<std::string> checkReferences(const OdmMap& map) {
    for (const auto& model : map.models) {
        for (const auto& face : model.faces) {
            if (!std::ranges::all_of(face.vertices,
                                     [&model](std::uint16_t id) { return id < model.vertices.size(); })) {
                return std::format("model {} has a face with a vertex out of range", model.name);
            }
        }
    }
    if (!std::ranges::all_of(map.faceIdCells, [&map](std::uint32_t first) {
            return first == 0 || first < map.faceIds.size();
        })) {
        return "a cell points past the face id list";
    }
    return std::nullopt;
}

} // namespace

Result<OdmMap> parseOdm(std::span<const std::byte> bytes, const std::string& source) {
    RecordReader in(bytes, source);
    OdmMap map;
    map.name = in.text(kNameSize);
    map.fileName = in.text(kNameSize);
    map.version = in.text(kNameSize);
    map.sky = in.text(kNameSize);
    map.tileSet = in.text(kNameSize);
    for (auto& group : map.tileGroups) {
        group[0] = in.get<std::uint16_t>();
        group[1] = in.get<std::uint16_t>();
    }
    map.heights = readGrid(in);
    map.tiles = readGrid(in);
    map.attributes = readGrid(in);

    map.models.resize(in.count(kModelHeaderSize, "model"));
    std::vector<std::array<std::size_t, 3>> counts; // vertices, faces, BSP nodes
    for (auto& model : map.models) {
        model.name = in.text(kNameSize);
        model.name2 = in.text(kNameSize);
        model.unknown40 = in.get<std::int32_t>();
        const std::size_t vertices = in.get<std::uint32_t>();
        in.skip(4);
        const std::size_t faces = in.get<std::uint32_t>();
        model.unknown50 = in.get<std::int32_t>();
        in.skip(8);
        const std::size_t nodes = in.get<std::uint32_t>();
        in.skip(4);
        for (auto& v : model.unknown64) {
            v = in.get<std::int32_t>();
        }
        for (auto& v : model.position) {
            v = in.get<std::int32_t>();
        }
        for (auto& v : model.unknown7C) {
            v = in.get<std::int32_t>();
        }
        for (auto& v : model.unknown94) {
            v = in.get<std::int32_t>();
        }
        for (auto& v : model.unknownAC) {
            v = in.get<std::int32_t>();
        }
        model.unknownB8 = in.get<std::int32_t>();
        counts.push_back({vertices, faces, nodes});
    }
    for (std::size_t m = 0; m < map.models.size() && !in.failed(); ++m) {
        auto& model = map.models[m];
        const auto [vertices, faces, nodes] = counts[m];
        if ((vertices * 12) + (faces * (kFaceSize + 2 + kTextureNameSize)) + (nodes * detail::kBspNodeSize) >
            bytes.size() - in.position()) {
            in.fail(std::format("model {} exceeds the data", model.name));
            break;
        }
        model.vertices.resize(vertices);
        for (auto& vertex : model.vertices) {
            for (auto& c : vertex) {
                c = in.get<std::int32_t>();
            }
        }
        model.faces.reserve(faces);
        for (std::size_t f = 0; f < faces; ++f) {
            model.faces.push_back(readFace(in));
        }
        in.skip(2 * faces); // run-time face order
        model.bspNodes.resize(nodes);
        for (auto& node : model.bspNodes) {
            node.front = in.get<std::int16_t>();
            node.back = in.get<std::int16_t>();
            node.coplanarOffset = in.get<std::int16_t>();
            node.coplanarCount = in.get<std::int16_t>();
        }
        for (auto& face : model.faces) {
            face.texture = in.text(kTextureNameSize);
        }
    }

    map.decorations = detail::readDecorations(in);
    map.faceIds.resize(in.count(2, "face id"));
    for (auto& id : map.faceIds) {
        id = in.get<std::uint16_t>();
    }
    map.faceIdCells.resize(kCellCount);
    for (auto& cell : map.faceIdCells) {
        cell = in.get<std::uint32_t>();
    }
    map.spawns = detail::readSpawns(in);

    if (in.failed()) {
        return in.error();
    }
    if (!in.atEnd()) {
        return makeError(std::format("{} trailing bytes", bytes.size() - in.position()), source);
    }
    if (const auto problem = checkReferences(map)) {
        return makeError(*problem, source);
    }
    return map;
}

} // namespace mm6r::data

namespace mm6r::data {

std::size_t terrainTileIndex(const OdmMap& map, std::uint8_t value) {
    constexpr std::size_t kFirstGrouped = 90;
    constexpr std::size_t kGroupSize = 36;
    if (value < kFirstGrouped) {
        return value;
    }
    const std::size_t offset = value - kFirstGrouped;
    const std::size_t group = std::min(offset / kGroupSize, map.tileGroups.size() - 1);
    return map.tileGroups[group][1] + (offset - (group * kGroupSize));
}

} // namespace mm6r::data
