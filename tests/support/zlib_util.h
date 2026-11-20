#pragma once

#include <doctest/doctest.h>
#include <zlib.h>

#include <cstddef>
#include <span>
#include <vector>

namespace mm6r::test {

// zlib-compresses `data` (test fixtures only).
inline std::vector<std::byte> deflate(std::span<const std::byte> data) {
    uLongf size = compressBound(static_cast<uLong>(data.size()));
    std::vector<std::byte> out(size);
    const int status = compress(reinterpret_cast<Bytef*>(out.data()), &size,
                                reinterpret_cast<const Bytef*>(data.data()), static_cast<uLong>(data.size()));
    REQUIRE(status == Z_OK);
    out.resize(size);
    return out;
}

} // namespace mm6r::test
