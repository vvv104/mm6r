#pragma once

// Writes a data::BlvMap in the *.blv layout (mm6r/data/blv.h), for parser
// tests on synthetic maps. Run-time fields are written as zero.

#include "mm6r/data/blv.h"

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace mm6r::test {

class ByteWriter {
public:
    template <typename T>
    void put(T value) {
        const auto raw = static_cast<std::uint64_t>(value);
        for (std::size_t i = 0; i < sizeof(T); ++i) {
            m_bytes.push_back(static_cast<std::byte>((raw >> (8 * i)) & 0xFF));
        }
    }
    void text(std::string_view value, std::size_t field) {
        for (std::size_t i = 0; i < field; ++i) {
            m_bytes.push_back(i < value.size() ? static_cast<std::byte>(value[i]) : std::byte{0});
        }
    }
    void zeros(std::size_t count) { m_bytes.insert(m_bytes.end(), count, std::byte{0}); }
    void bytes(const std::vector<std::byte>& data) {
        m_bytes.insert(m_bytes.end(), data.begin(), data.end());
    }
    [[nodiscard]] std::size_t size() const { return m_bytes.size(); }
    [[nodiscard]] std::vector<std::byte> take() { return std::move(m_bytes); }

private:
    std::vector<std::byte> m_bytes;
};

inline void putBox(ByteWriter& out, const data::BlvBox& box) {
    for (const std::int16_t v : {box.minX, box.maxX, box.minY, box.maxY, box.minZ, box.maxZ}) {
        out.put(v);
    }
}

// Records stored alike in *.blv and *.odm.
inline void writeDecorations(ByteWriter& out, const std::vector<data::BlvDecoration>& decorations) {
    out.put(static_cast<std::uint32_t>(decorations.size()));
    for (const auto& deco : decorations) {
        out.put(deco.description);
        out.put(deco.flags);
        for (const auto p : deco.position) {
            out.put(p);
        }
        out.put(deco.rotation);
        for (const auto u : deco.unknown14) {
            out.put(u);
        }
    }
    for (const auto& deco : decorations) {
        out.text(deco.name, 32);
    }
}

inline void writeBspNodes(ByteWriter& out, const std::vector<data::BlvBspNode>& nodes) {
    out.put(static_cast<std::uint32_t>(nodes.size()));
    for (const auto& node : nodes) {
        out.put(node.front);
        out.put(node.back);
        out.put(node.coplanarOffset);
        out.put(node.coplanarCount);
    }
}

inline void writeSpawns(ByteWriter& out, const std::vector<data::BlvSpawn>& spawns) {
    out.put(static_cast<std::uint32_t>(spawns.size()));
    for (const auto& spawn : spawns) {
        for (const auto p : spawn.position) {
            out.put(p);
        }
        out.put(spawn.radius);
        out.put(spawn.kind);
        out.put(spawn.index);
        out.put(spawn.attributes);
    }
}

inline std::vector<std::byte> writeBlv(const data::BlvMap& map) {
    // Face data: 6 arrays of (n + 1) i16 per face, the first entry repeated.
    ByteWriter faceData;
    for (const auto& face : map.faces) {
        const auto closed = [&](const auto& values) {
            for (const auto v : values) {
                faceData.put(static_cast<std::int16_t>(v));
            }
            faceData.put(static_cast<std::int16_t>(values.empty() ? 0 : values.front()));
        };
        closed(face.vertices);
        closed(face.xDisplacements);
        closed(face.yDisplacements);
        closed(face.zDisplacements);
        closed(face.textureU);
        closed(face.textureV);
    }
    ByteWriter sectorData;
    ByteWriter lightData;
    for (const auto& sector : map.sectors) {
        for (const auto* list :
             {&sector.floors, &sector.walls, &sector.ceilings, &sector.fluids, &sector.portals, &sector.faces,
              &sector.cogs, &sector.decorations, &sector.markers}) {
            for (const auto id : *list) {
                sectorData.put(id);
            }
        }
        for (const auto id : sector.lights) {
            lightData.put(id);
        }
    }

    ByteWriter out;
    out.zeros(104);
    out.put(static_cast<std::uint32_t>(faceData.size()));
    out.put(static_cast<std::uint32_t>(sectorData.size()));
    out.put(static_cast<std::uint32_t>(lightData.size()));
    out.put(map.doorDataSize);
    out.zeros(16);

    out.put(static_cast<std::uint32_t>(map.vertices.size()));
    for (const auto& v : map.vertices) {
        out.put(v.x);
        out.put(v.y);
        out.put(v.z);
    }
    out.put(static_cast<std::uint32_t>(map.faces.size()));
    for (const auto& face : map.faces) {
        for (const auto n : face.normal) {
            out.put(n);
        }
        out.put(face.distance);
        for (const auto c : face.floorHeight) {
            out.put(c);
        }
        out.put(face.attributes);
        out.zeros(24);
        out.put(face.extra);
        out.put(std::uint16_t{0});
        out.put(face.sector);
        out.put(face.backSector);
        putBox(out, face.bounds);
        out.put(face.polygonType);
        out.put(static_cast<std::uint8_t>(face.vertices.size()));
        out.zeros(2);
    }
    out.bytes(faceData.take());
    for (const auto& face : map.faces) {
        out.text(face.texture, 10);
    }
    out.put(static_cast<std::uint32_t>(map.faceExtras.size()));
    for (const auto& extra : map.faceExtras) {
        ByteWriter record;
        record.zeros(12);
        record.put(extra.face);
        record.zeros(6);
        record.put(extra.textureDeltaU);
        record.put(extra.textureDeltaV);
        record.zeros(2);
        record.put(extra.event);
        record.zeros(8);
        out.bytes(record.take());
    }
    for (const auto& extra : map.faceExtras) {
        out.text(extra.name, 10);
    }
    out.put(static_cast<std::uint32_t>(map.sectors.size()));
    for (const auto& sector : map.sectors) {
        out.put(sector.flags);
        const auto list = [&out](std::size_t count, std::uint16_t padding) {
            out.put(static_cast<std::uint16_t>(count));
            out.put(padding);
            out.put(std::uint32_t{0});
        };
        list(sector.floors.size(), 0);
        list(sector.walls.size(), 0);
        list(sector.ceilings.size(), 0);
        list(sector.fluids.size(), 0);
        list(sector.portals.size(), 0);
        list(sector.faces.size(), sector.nonBspFaceCount);
        list(sector.cylinderFaceCount, 0);
        list(sector.cogs.size(), 0);
        list(sector.decorations.size(), 0);
        list(sector.markers.size(), 0);
        list(sector.lights.size(), 0);
        for (const auto v : sector.unknown5C) {
            out.put(v);
        }
        out.put(sector.darkness);
        for (const auto v : sector.unknown64) {
            out.put(v);
        }
        putBox(out, sector.bounds);
    }
    out.bytes(sectorData.take());
    out.bytes(lightData.take());
    out.put(map.doorCount);
    writeDecorations(out, map.decorations);
    out.put(static_cast<std::uint32_t>(map.lights.size()));
    for (const auto& light : map.lights) {
        for (const auto p : light.position) {
            out.put(p);
        }
        out.put(light.unknown06);
        out.put(light.brightness);
        out.put(light.radius);
    }
    writeBspNodes(out, map.bspNodes);
    writeSpawns(out, map.spawns);
    out.put(static_cast<std::uint32_t>(map.outlines.size()));
    for (const auto& outline : map.outlines) {
        out.put(outline.vertex1);
        out.put(outline.vertex2);
        out.put(outline.face1);
        out.put(outline.face2);
        out.put(outline.z);
        out.put(outline.flags);
    }
    return out.take();
}

} // namespace mm6r::test
