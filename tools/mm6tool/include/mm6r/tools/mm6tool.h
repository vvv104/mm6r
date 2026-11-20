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
//   extract <archive.lod> <directory>   every entry as stored, one file each
int run(std::span<const std::string_view> args, std::ostream& out, std::ostream& err);

} // namespace mm6r::tools
