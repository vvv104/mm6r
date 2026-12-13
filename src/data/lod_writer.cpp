#include "mm6r/data/lod_writer.h"

#include <zlib.h>

#include <algorithm>
#include <cstdint>
#include <format>
#include <limits>

namespace mm6r::data {

using core::makeError;
using core::Result;

namespace {

constexpr std::size_t kHeaderSize = 0x100;
constexpr std::size_t kRecord = 32; // of a directory and of an entry
constexpr std::size_t kNameSize = 16;
constexpr std::size_t kTextSize = 80;
constexpr std::size_t kVersionAt = 0x04;
constexpr std::size_t kDescriptionAt = 0x54;
constexpr std::size_t kUnknownA4At = 0xA4;
constexpr std::uint32_t kUnknownA4 = 100; // in every MM6 archive
constexpr std::size_t kDirectoryCountAt = 0xAC;

void putText(std::vector<std::byte>& out, std::size_t at, std::string_view text) {
    std::ranges::transform(text, out.begin() + static_cast<std::ptrdiff_t>(at),
                           [](char c) { return static_cast<std::byte>(c); });
}

void putInteger(std::vector<std::byte>& out, std::size_t at, std::uint32_t value, std::size_t bytes = 4) {
    for (std::size_t i = 0; i < bytes; ++i) {
        out[at + i] = static_cast<std::byte>((value >> (8U * i)) & 0xFFU);
    }
}

} // namespace

Result<std::vector<std::byte>> writeLod(std::string_view version, std::string_view description,
                                        std::string_view directory, std::span<const LodFile> files) {
    const auto wrongName = [](std::string_view name) { return name.empty() || name.size() >= kNameSize; };
    if (version.size() >= kTextSize || description.size() >= kTextSize || wrongName(directory)) {
        return makeError("a LOD's version, description or directory is too long", std::string(directory));
    }
    if (files.size() > std::numeric_limits<std::uint16_t>::max()) {
        return makeError(std::format("too many files for a LOD directory: {}", files.size()),
                         std::string(directory));
    }
    std::size_t size = files.size() * kRecord; // of the directory, its table first
    for (const auto& file : files) {
        if (wrongName(file.name)) {
            return makeError(std::format("a LOD name has 1 to {} characters", kNameSize - 1), file.name);
        }
        size += file.bytes.size();
    }
    constexpr std::size_t kDirectoryAt = kHeaderSize + kRecord;
    if (size > std::numeric_limits<std::uint32_t>::max() - kDirectoryAt) {
        return makeError("too many bytes for a LOD", std::string(directory));
    }

    std::vector<std::byte> out(kDirectoryAt + size);
    putText(out, 0, "LOD");
    putText(out, kVersionAt, version);
    putText(out, kDescriptionAt, description);
    putInteger(out, kUnknownA4At, kUnknownA4);
    putInteger(out, kDirectoryCountAt, 1);
    putText(out, kHeaderSize, directory);
    putInteger(out, kHeaderSize + 16, static_cast<std::uint32_t>(kDirectoryAt));
    putInteger(out, kHeaderSize + 20, static_cast<std::uint32_t>(size));
    putInteger(out, kHeaderSize + 28, static_cast<std::uint32_t>(files.size()), 2);

    std::size_t record = kDirectoryAt;
    std::size_t data = files.size() * kRecord; // from the directory's start
    for (const auto& file : files) {
        putText(out, record, file.name);
        putInteger(out, record + 16, static_cast<std::uint32_t>(data));
        putInteger(out, record + 20, static_cast<std::uint32_t>(file.bytes.size()));
        std::ranges::copy(file.bytes, out.begin() + static_cast<std::ptrdiff_t>(kDirectoryAt + data));
        record += kRecord;
        data += file.bytes.size();
    }
    return out;
}

Result<std::vector<std::byte>> packMapEntry(std::span<const std::byte> unpacked, std::string_view name) {
    constexpr std::size_t kSizes = 8;
    if (unpacked.size() > std::numeric_limits<std::uint32_t>::max() / 2) {
        return makeError("too large for a map's state", std::string(name));
    }
    auto packed = compressBound(static_cast<uLong>(unpacked.size()));
    std::vector<std::byte> out(kSizes + packed);
    const int status =
        compress(reinterpret_cast<Bytef*>(out.data() + kSizes), &packed,
                 reinterpret_cast<const Bytef*>(unpacked.data()), static_cast<uLong>(unpacked.size()));
    if (status != Z_OK) {
        return makeError(std::format("zlib error {}", status), std::string(name));
    }
    out.resize(kSizes + packed);
    putInteger(out, 0, static_cast<std::uint32_t>(out.size()));
    putInteger(out, 4, static_cast<std::uint32_t>(unpacked.size()));
    return out;
}

} // namespace mm6r::data
