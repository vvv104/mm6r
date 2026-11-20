#pragma once

#include <iosfwd>
#include <span>
#include <string_view>

namespace mm6r::tools {

// Exit codes of mm6tool.
inline constexpr int kExitOk = 0;
inline constexpr int kExitFailure = 1; // the command ran and failed
inline constexpr int kExitUsage = 2;   // bad command line

// Runs an mm6tool command. `args` excludes the program name. Normal output
// goes to `out`, diagnostics to `err`.
//
//   list <archive.lod>                  entries: name, size, directory
//   extract [--png] <archive.lod> <directory>
//                                       every entry as stored, one file each;
//                                       with --png images become <name>.png
//   inventory <game dir> [<out dir>]    every entry of every <game dir>/data/*.lod with
//                                       kind, sizes, image size and asset key ->
//                                       inventory.json + inventory.csv (default: current dir)
int run(std::span<const std::string_view> args, std::ostream& out, std::ostream& err);

} // namespace mm6r::tools
