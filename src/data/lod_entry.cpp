#include "mm6r/data/lod_entry.h"

#include "mm6r/data/binary_reader.h"

#include <zlib.h>

#include <cstdint>
#include <format>
#include <limits>
#include <string>

namespace mm6r::data {

using core::makeError;
using core::Result;

namespace {

constexpr std::size_t kFileHeaderSize = 48;
constexpr std::size_t kMaxSize = std::numeric_limits<uLong>::max();

} // namespace

Result<std::vector<std::byte>> inflate(std::span<const std::byte> compressed, std::size_t unpackedSize,
                                       std::string_view name) {
    if (compressed.size() > kMaxSize || unpackedSize > kMaxSize) {
        return makeError("compressed data too large", std::string(name));
    }
    std::vector<std::byte> out(unpackedSize);
    auto outSize = static_cast<uLongf>(unpackedSize);
    const int status =
        uncompress(reinterpret_cast<Bytef*>(out.data()), &outSize,
                   reinterpret_cast<const Bytef*>(compressed.data()), static_cast<uLong>(compressed.size()));
    if (status != Z_OK) {
        return makeError(std::format("zlib error {} ({} bytes expected)", status, unpackedSize),
                         std::string(name));
    }
    if (outSize != unpackedSize) {
        return makeError(std::format("unpacked {} bytes, expected {}", outSize, unpackedSize),
                         std::string(name));
    }
    return out;
}

Result<std::vector<std::byte>> unpackMapEntry(std::span<const std::byte> entry, std::string_view name) {
    BinaryReader reader(entry, std::string(name));
    const auto packedSize = reader.read<std::uint32_t>();
    const auto unpackedSize = reader.read<std::uint32_t>();
    if (!packedSize || !unpackedSize) {
        return makeError("truncated map entry header", std::string(name));
    }
    // A save's own maps: the size of the whole entry.
    constexpr std::uint32_t kHeader = 8;
    const std::uint32_t size = packedSize.value() == entry.size() && entry.size() >= kHeader
                                   ? packedSize.value() - kHeader
                                   : packedSize.value();
    const auto packed = reader.readBytes(size);
    if (!packed) {
        return packed.error();
    }
    return inflate(packed.value(), unpackedSize.value(), name);
}

Result<std::vector<std::byte>> unpackDataFile(std::span<const std::byte> entry, std::string_view name) {
    if (entry.size() < kFileHeaderSize) {
        return makeError("truncated file header", std::string(name));
    }
    BinaryReader reader(entry, std::string(name));
    (void)reader.seek(16);
    const std::uint32_t pixelSize = reader.read<std::uint32_t>().value();
    const std::uint32_t dataSize = reader.read<std::uint32_t>().value();
    (void)reader.seek(40);
    const std::uint32_t unpackedSize = reader.read<std::uint32_t>().value();
    (void)reader.seek(kFileHeaderSize);

    if (pixelSize != 0) {
        return makeError("entry is an image, not a file", std::string(name));
    }
    const auto data = reader.readBytes(dataSize);
    if (!data) {
        return data.error();
    }
    if (unpackedSize == 0) {
        return std::vector<std::byte>(data.value().begin(), data.value().end());
    }
    return inflate(data.value(), unpackedSize, name);
}

} // namespace mm6r::data
