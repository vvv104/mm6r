#pragma once

// Writes a data::OdmMap in the *.odm layout (mm6r/data/odm.h), for parser
// tests on synthetic maps. Run-time fields are written as zero.

#include "mm6r/data/odm.h"

#include <cstdint>
#include <vector>

#include "support/blv_writer.h"

namespace mm6r::test {

inline void writeOdmFace(ByteWriter& out, const data::OdmFace& face) {
    for (const auto n : face.normal) {
        out.put(n);
    }
    out.put(face.distance);
    for (const auto h : face.floorHeight) {
        out.put(h);
    }
    out.put(face.attributes);
    // 20 entries per array; the entry after the last vertex repeats the first.
    const auto array = [&out](const auto& values) {
        for (std::size_t i = 0; i < 20; ++i) {
            if (i < values.size()) {
                out.put(values[i]);
            } else if (i == values.size() && !values.empty()) {
                out.put(values[0]);
            } else {
                out.put(static_cast<std::int16_t>(0));
            }
        }
    };
    array(face.vertices);
    array(face.textureU);
    array(face.textureV);
    array(face.xDisplacements);
    array(face.yDisplacements);
    array(face.zDisplacements);
    out.put(static_cast<std::uint16_t>(0)); // run-time bitmap
    out.put(face.textureDeltaU);
    out.put(face.textureDeltaV);
    putBox(out, face.bounds);
    out.put(face.cogNumber);
    out.put(face.event);
    out.put(face.cogTrigger);
    out.put(face.unknown128);
    for (const auto b : face.unknown12A) {
        out.put(b);
    }
    out.put(static_cast<std::uint8_t>(face.vertices.size()));
    out.put(face.polygonType);
    out.put(face.unknown130);
    out.put(face.unknown131);
    out.zeros(2);
}

inline std::vector<std::byte> writeOdm(const data::OdmMap& map) {
    ByteWriter out;
    out.text(map.name, 32);
    out.text(map.fileName, 32);
    out.text(map.version, 32);
    out.text(map.sky, 32);
    out.text(map.tileSet, 32);
    for (const auto& group : map.tileGroups) {
        out.put(group[0]);
        out.put(group[1]);
    }
    for (const auto* grid : {&map.heights, &map.tiles, &map.attributes}) {
        for (std::size_t i = 0; i < data::kOdmCells * data::kOdmCells; ++i) {
            out.put(i < grid->size() ? (*grid)[i] : std::uint8_t{0});
        }
    }
    out.put(static_cast<std::uint32_t>(map.models.size()));
    for (const auto& model : map.models) {
        out.text(model.name, 32);
        out.text(model.name2, 32);
        out.put(model.unknown40);
        out.put(static_cast<std::uint32_t>(model.vertices.size()));
        out.zeros(4);
        out.put(static_cast<std::uint32_t>(model.faces.size()));
        out.put(model.unknown50);
        out.zeros(8);
        out.put(static_cast<std::uint32_t>(model.bspNodes.size()));
        out.zeros(4);
        for (const auto v : model.unknown64) {
            out.put(v);
        }
        for (const auto v : model.position) {
            out.put(v);
        }
        for (const auto v : model.unknown7C) {
            out.put(v);
        }
        for (const auto v : model.unknown94) {
            out.put(v);
        }
        for (const auto v : model.unknownAC) {
            out.put(v);
        }
        out.put(model.unknownB8);
    }
    for (const auto& model : map.models) {
        for (const auto& vertex : model.vertices) {
            for (const auto c : vertex) {
                out.put(c);
            }
        }
        for (const auto& face : model.faces) {
            writeOdmFace(out, face);
        }
        out.zeros(2 * model.faces.size()); // run-time face order
        for (const auto& node : model.bspNodes) {
            out.put(node.front);
            out.put(node.back);
            out.put(node.coplanarOffset);
            out.put(node.coplanarCount);
        }
        for (const auto& face : model.faces) {
            out.text(face.texture, 10);
        }
    }
    writeDecorations(out, map.decorations);
    out.put(static_cast<std::uint32_t>(map.faceIds.size()));
    for (const auto id : map.faceIds) {
        out.put(id);
    }
    for (std::size_t i = 0; i < data::kOdmCells * data::kOdmCells; ++i) {
        out.put(i < map.faceIdCells.size() ? map.faceIdCells[i] : std::uint32_t{0});
    }
    writeSpawns(out, map.spawns);
    return out.take();
}

} // namespace mm6r::test
