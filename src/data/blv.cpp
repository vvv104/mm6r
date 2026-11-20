#include "mm6r/data/blv.h"

#include "mm6r/data/binary_reader.h"

#include <algorithm>
#include <format>
#include <optional>
#include <utility>

namespace mm6r::data {

using core::makeError;
using core::Result;

namespace {

constexpr std::size_t kHeaderTextSize = 104;
constexpr std::size_t kFaceSize = 80;
constexpr std::size_t kFaceExtraSize = 36;
constexpr std::size_t kSectorSize = 116;
constexpr std::size_t kDecorationSize = 28;
constexpr std::size_t kLightSize = 12;
constexpr std::size_t kBspNodeSize = 8;
constexpr std::size_t kSpawnSize = 20;
constexpr std::size_t kOutlineSize = 12;
constexpr std::size_t kFaceNameSize = 10;
constexpr std::size_t kExtraNameSize = 10;
constexpr std::size_t kDecorationNameSize = 32;

// BinaryReader that remembers the first failure, so a record can be read
// field by field and checked once.
class Reader {
public:
    Reader(std::span<const std::byte> bytes, const std::string& source) : m_reader(bytes, source) {}

    template <typename T>
    T get() {
        if (m_error) {
            return T{};
        }
        auto value = m_reader.read<T>();
        if (!value) {
            m_error = value.error();
            return T{};
        }
        return value.value();
    }

    std::string text(std::size_t length) {
        if (m_error) {
            return {};
        }
        auto value = m_reader.readFixedString(length);
        if (!value) {
            m_error = value.error();
            return {};
        }
        return std::move(value).value();
    }

    std::span<const std::byte> bytes(std::size_t count) {
        if (m_error) {
            return {};
        }
        auto value = m_reader.readBytes(count);
        if (!value) {
            m_error = value.error();
            return {};
        }
        return value.value();
    }

    void skip(std::size_t count) { (void)bytes(count); }

    // A record count, checked against the bytes left so that garbage cannot
    // make the parser allocate without bound.
    std::size_t count(std::size_t recordSize, const char* what) {
        const auto value = get<std::uint32_t>();
        if (!m_error && std::size_t{value} * recordSize > m_reader.remaining()) {
            fail(std::format("{} count {} exceeds the data", what, value));
        }
        return m_error ? 0 : value;
    }

    void fail(std::string message) {
        if (!m_error) {
            m_error = makeError(std::move(message), m_source);
        }
    }

    void setSource(std::string source) { m_source = std::move(source); }
    [[nodiscard]] bool failed() const { return m_error.has_value(); }
    [[nodiscard]] const core::Error& error() const { return *m_error; }
    [[nodiscard]] std::size_t position() const { return m_reader.position(); }
    [[nodiscard]] bool atEnd() const { return m_reader.atEnd(); }

private:
    BinaryReader m_reader;
    std::optional<core::Error> m_error;
    std::string m_source;
};

BlvBox readBox(Reader& in) {
    BlvBox box;
    box.minX = in.get<std::int16_t>();
    box.maxX = in.get<std::int16_t>();
    box.minY = in.get<std::int16_t>();
    box.maxY = in.get<std::int16_t>();
    box.minZ = in.get<std::int16_t>();
    box.maxZ = in.get<std::int16_t>();
    return box;
}

// Face record without its per-vertex data; returns the stored vertex count.
std::size_t readFace(Reader& in, BlvFace& face) {
    for (auto& n : face.normal) {
        n = in.get<std::int32_t>();
    }
    face.distance = in.get<std::int32_t>();
    for (auto& c : face.floorHeight) {
        c = in.get<std::int32_t>();
    }
    face.attributes = in.get<std::uint32_t>();
    in.skip(24); // run-time pointers
    face.extra = in.get<std::uint16_t>();
    in.skip(2); // run-time bitmap id
    face.sector = in.get<std::uint16_t>();
    face.backSector = in.get<std::int16_t>();
    face.bounds = readBox(in);
    face.polygonType = in.get<std::uint8_t>();
    const auto vertexCount = in.get<std::uint8_t>();
    in.skip(2);
    return vertexCount;
}

template <typename T>
std::vector<T> readArray(Reader& in, std::size_t count) {
    std::vector<T> values(count);
    for (auto& v : values) {
        v = static_cast<T>(in.get<std::int16_t>());
    }
    return values;
}

// The 6 per-vertex arrays of a face: n + 1 entries each, the last one
// repeating the first. A face stored with 0 vertices keeps empty arrays.
void readFaceData(Reader& in, BlvFace& face, std::size_t vertexCount) {
    const auto array = [&in, vertexCount]<typename T>(std::vector<T>& out) {
        out = readArray<T>(in, vertexCount);
        in.skip(2); // closing repeat (or a garbage id when there are no vertices)
    };
    array(face.vertices);
    array(face.xDisplacements);
    array(face.yDisplacements);
    array(face.zDisplacements);
    array(face.textureU);
    array(face.textureV);
}

void readFaceExtra(Reader& in, BlvFaceExtra& extra) {
    const auto record = in.bytes(kFaceExtraSize);
    if (record.size() != kFaceExtraSize) {
        return;
    }
    std::ranges::copy(record, extra.raw.begin());
    const auto i16 = [&record](std::size_t at) {
        return static_cast<std::int16_t>(std::to_integer<unsigned>(record[at]) |
                                         (std::to_integer<unsigned>(record[at + 1]) << 8));
    };
    extra.face = i16(12);
    extra.textureDeltaU = i16(20);
    extra.textureDeltaV = i16(22);
    extra.event = static_cast<std::uint16_t>(i16(26));
}

// Sector record; returns the list lengths (floors..lights, 11 entries).
std::array<std::uint16_t, 11> readSector(Reader& in, BlvSector& sector) {
    sector.flags = in.get<std::uint32_t>();
    std::array<std::uint16_t, 11> counts{};
    for (std::size_t list = 0; list < counts.size(); ++list) {
        counts[list] = in.get<std::uint16_t>();
        const auto padding = in.get<std::uint16_t>();
        if (list == 5) {
            sector.nonBspFaceCount = padding;
        }
        in.skip(4); // run-time pointer
    }
    sector.cylinderFaceCount = counts[6];
    for (auto& v : sector.unknown5C) {
        v = in.get<std::int16_t>();
    }
    sector.bounds = readBox(in);
    return counts;
}

std::vector<std::uint16_t> readIds(Reader& in, std::size_t count) {
    std::vector<std::uint16_t> ids(count);
    for (auto& id : ids) {
        id = in.get<std::uint16_t>();
    }
    return ids;
}

bool allBelow(const std::vector<std::uint16_t>& ids, std::size_t limit) {
    return std::ranges::all_of(ids, [limit](std::uint16_t id) { return id < limit; });
}

// Cross-table references; every MM6 map satisfies them.
std::optional<std::string> checkReferences(const BlvMap& map) {
    const std::size_t faces = map.faces.size();
    for (std::size_t i = 0; i < faces; ++i) {
        const auto& face = map.faces[i];
        if (!allBelow(face.vertices, map.vertices.size())) {
            return std::format("face {} refers to a missing vertex", i);
        }
        if (face.extra >= map.faceExtras.size()) {
            return std::format("face {} refers to missing face extra {}", i, face.extra);
        }
        if (face.sector >= map.sectors.size() || face.backSector < 0 ||
            std::size_t(face.backSector) >= map.sectors.size()) {
            return std::format("face {} refers to a missing sector", i);
        }
    }
    for (std::size_t i = 0; i < map.sectors.size(); ++i) {
        const auto& s = map.sectors[i];
        for (const auto* list :
             {&s.floors, &s.walls, &s.ceilings, &s.fluids, &s.portals, &s.faces, &s.cogs}) {
            if (!allBelow(*list, faces)) {
                return std::format("sector {} refers to a missing face", i);
            }
        }
        if (!allBelow(s.decorations, map.decorations.size())) {
            return std::format("sector {} refers to a missing decoration", i);
        }
        if (!allBelow(s.lights, map.lights.size())) {
            return std::format("sector {} refers to a missing light", i);
        }
    }
    return std::nullopt;
}

} // namespace

Result<BlvMap> parseBlv(std::span<const std::byte> bytes, const std::string& source) {
    Reader in(bytes, source);
    in.setSource(source);
    BlvMap map;

    in.skip(kHeaderTextSize);
    const std::size_t faceDataSize = in.get<std::uint32_t>();
    const std::size_t sectorDataSize = in.get<std::uint32_t>();
    const std::size_t sectorLightDataSize = in.get<std::uint32_t>();
    map.doorDataSize = in.get<std::uint32_t>();
    in.skip(16);

    map.vertices.resize(in.count(6, "vertex"));
    for (auto& v : map.vertices) {
        v.x = in.get<std::int16_t>();
        v.y = in.get<std::int16_t>();
        v.z = in.get<std::int16_t>();
    }

    map.faces.resize(in.count(kFaceSize, "face"));
    std::vector<std::size_t> vertexCounts(map.faces.size());
    for (std::size_t i = 0; i < map.faces.size(); ++i) {
        vertexCounts[i] = readFace(in, map.faces[i]);
    }
    const std::size_t faceDataStart = in.position();
    for (std::size_t i = 0; i < map.faces.size(); ++i) {
        readFaceData(in, map.faces[i], vertexCounts[i]);
    }
    if (!in.failed() && in.position() - faceDataStart != faceDataSize) {
        in.fail(std::format("face data takes {} bytes, the header says {}", in.position() - faceDataStart,
                            faceDataSize));
    }
    for (auto& face : map.faces) {
        face.texture = in.text(kFaceNameSize);
    }

    map.faceExtras.resize(in.count(kFaceExtraSize, "face extra"));
    for (auto& extra : map.faceExtras) {
        readFaceExtra(in, extra);
    }
    for (auto& extra : map.faceExtras) {
        extra.name = in.text(kExtraNameSize);
    }

    map.sectors.resize(in.count(kSectorSize, "sector"));
    std::vector<std::array<std::uint16_t, 11>> counts(map.sectors.size());
    for (std::size_t i = 0; i < map.sectors.size(); ++i) {
        counts[i] = readSector(in, map.sectors[i]);
    }
    const std::size_t sectorDataStart = in.position();
    for (std::size_t i = 0; i < map.sectors.size(); ++i) {
        auto& s = map.sectors[i];
        const auto& c = counts[i];
        s.floors = readIds(in, c[0]);
        s.walls = readIds(in, c[1]);
        s.ceilings = readIds(in, c[2]);
        s.fluids = readIds(in, c[3]);
        s.portals = readIds(in, c[4]);
        s.faces = readIds(in, c[5]);
        s.cogs = readIds(in, c[7]); // cylinder faces (list 6) have no stored ids
        s.decorations = readIds(in, c[8]);
        s.markers = readIds(in, c[9]);
    }
    if (!in.failed() && in.position() - sectorDataStart != sectorDataSize) {
        in.fail(std::format("sector data takes {} bytes, the header says {}", in.position() - sectorDataStart,
                            sectorDataSize));
    }
    const std::size_t lightDataStart = in.position();
    for (std::size_t i = 0; i < map.sectors.size(); ++i) {
        map.sectors[i].lights = readIds(in, counts[i][10]);
    }
    if (!in.failed() && in.position() - lightDataStart != sectorLightDataSize) {
        in.fail(std::format("sector light data takes {} bytes, the header says {}",
                            in.position() - lightDataStart, sectorLightDataSize));
    }

    map.doorCount = in.get<std::uint32_t>();

    map.decorations.resize(in.count(kDecorationSize + kDecorationNameSize, "decoration"));
    for (auto& deco : map.decorations) {
        deco.description = in.get<std::uint16_t>();
        deco.flags = in.get<std::uint16_t>();
        for (auto& p : deco.position) {
            p = in.get<std::int32_t>();
        }
        deco.rotation = in.get<std::int32_t>();
        for (auto& u : deco.unknown14) {
            u = in.get<std::uint16_t>();
        }
    }
    for (auto& deco : map.decorations) {
        deco.name = in.text(kDecorationNameSize);
    }

    map.lights.resize(in.count(kLightSize, "light"));
    for (auto& light : map.lights) {
        for (auto& p : light.position) {
            p = in.get<std::int16_t>();
        }
        for (auto& u : light.unknown06) {
            u = in.get<std::int16_t>();
        }
    }

    map.bspNodes.resize(in.count(kBspNodeSize, "BSP node"));
    for (auto& node : map.bspNodes) {
        node.front = in.get<std::int16_t>();
        node.back = in.get<std::int16_t>();
        node.coplanarOffset = in.get<std::int16_t>();
        node.coplanarCount = in.get<std::int16_t>();
    }

    map.spawns.resize(in.count(kSpawnSize, "spawn"));
    for (auto& spawn : map.spawns) {
        for (auto& p : spawn.position) {
            p = in.get<std::int32_t>();
        }
        spawn.radius = in.get<std::uint16_t>();
        spawn.kind = in.get<std::uint16_t>();
        spawn.index = in.get<std::uint16_t>();
        spawn.attributes = in.get<std::uint16_t>();
    }

    map.outlines.resize(in.count(kOutlineSize, "outline"));
    for (auto& outline : map.outlines) {
        outline.vertex1 = in.get<std::uint16_t>();
        outline.vertex2 = in.get<std::uint16_t>();
        outline.face1 = in.get<std::uint16_t>();
        outline.face2 = in.get<std::uint16_t>();
        outline.z = in.get<std::int16_t>();
        outline.flags = in.get<std::uint16_t>();
    }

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
