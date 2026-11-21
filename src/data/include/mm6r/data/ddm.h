#pragma once

#include "mm6r/core/result.h"
#include "mm6r/data/dlv.h"

#include <array>
#include <cstddef>
#include <span>
#include <string>
#include <vector>

namespace mm6r::data {

// Outdoor map state (*.ddm in games.lod, unpacked). Layout, verified on the
// initial states of all 15 MM6 outdoor maps (03-data-formats.md): the
// records of a *.dlv without the doors, after a longer header:
//
//   header, 1944 bytes (zero in every initial state)
//   u32 count, monsters, 548 bytes each (as in *.dlv)
//   u32 count, objects, 100 bytes each
//   u32 count, chests, 4204 bytes each
//   200 bytes event variables, 56 bytes time
struct DdmMap {
    std::array<std::byte, 1944> header{};
    std::vector<DlvMonster> monsters;
    std::vector<DlvObject> objects;
    std::vector<DlvChest> chests;
    std::array<std::byte, 200> eventVariables{};
    std::array<std::byte, 56> time{};
};

// Parses an unpacked *.ddm. Fails on truncated data and trailing bytes.
core::Result<DdmMap> parseDdm(std::span<const std::byte> bytes, const std::string& source);

} // namespace mm6r::data
