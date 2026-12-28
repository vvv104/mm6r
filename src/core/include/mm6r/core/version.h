#pragma once

#include <string>
#include <string_view>

namespace mm6r::core {

// What this program was built from, so that a log, a crash report or a
// screenshot tells which build a player runs without asking.
struct BuildVersion {
    std::string_view number; // the project's version (CMakeLists.txt)
    std::string_view commit; // the short hash of the commit; empty without git
    std::string_view date;   // the commit's date, YYYY-MM-DD; empty without git
    bool modified = false;   // built from a working copy with changes not committed
};

// The version of this build, written at build time.
[[nodiscard]] BuildVersion buildVersion();

// The version as one line: "0.9.0 (ee2247be, 2026-12-28)"; a + after the hash
// when the working copy had changes; "0.9.0 (no commit)" without git.
[[nodiscard]] std::string versionText(const BuildVersion& version);

// versionText of this build.
[[nodiscard]] std::string versionText();

} // namespace mm6r::core
