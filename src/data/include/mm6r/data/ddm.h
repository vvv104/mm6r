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
//   header, 1944 bytes (zero in every initial state; in a save what the
//           party has seen of the map: ddmExploration)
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
// `map` as parseDdm reads it (see writeDlv).
[[nodiscard]] std::vector<std::byte> writeDdm(const DdmMap& map);

// What the party has seen of an outdoor map, in the header of its *.ddm in a
// save (verified on saves of the original, M7): 8 bytes, then two grids of
// 88 x 88 bits, rows from the north, the cells of a row from the west, the
// first of each eight cells in a byte's high bit: the cells seen fully, then
// the cells seen at all. Each grid row by row, a cell true where its bit is set.
inline constexpr std::size_t kDdmExplorationCells = 88;
struct DdmExploration {
    std::vector<bool> full;
    std::vector<bool> partial;
};
[[nodiscard]] DdmExploration ddmExploration(const std::array<std::byte, 1944>& header);
void putDdmExploration(std::array<std::byte, 1944>& header, const DdmExploration& seen);

} // namespace mm6r::data
