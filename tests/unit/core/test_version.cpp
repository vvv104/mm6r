#include "mm6r/core/version.h"

#include <doctest/doctest.h>

using mm6r::core::BuildVersion;
using mm6r::core::buildVersion;
using mm6r::core::versionText;

TEST_CASE("versionText: number, commit and its date") {
    CHECK(versionText(BuildVersion{.number = "0.9.0", .commit = "ee2247be", .date = "2026-12-28"}) ==
          "0.9.0 (ee2247be, 2026-12-28)");
}

TEST_CASE("versionText: a working copy with changes marks the hash") {
    CHECK(versionText(BuildVersion{
              .number = "0.9.0", .commit = "ee2247be", .date = "2026-12-28", .modified = true}) ==
          "0.9.0 (ee2247be+, 2026-12-28)");
}

TEST_CASE("versionText: without git, no commit") {
    CHECK(versionText(BuildVersion{.number = "0.9.0", .commit = "", .date = ""}) == "0.9.0 (no commit)");
}

TEST_CASE("buildVersion: this build's number, and a hash of hex digits when there is one") {
    const auto version = buildVersion();
    CHECK(!version.number.empty());
    for (const char ch : version.commit) {
        CHECK(((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f')));
    }
    CHECK((version.date.empty() || version.date.size() == 10));
    CHECK(versionText() == versionText(version));
}
