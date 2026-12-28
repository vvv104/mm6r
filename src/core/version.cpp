#include "mm6r/core/version.h"

#include "mm6r_build_version.h"

#include <format>

namespace mm6r::core {

BuildVersion buildVersion() {
    return {.number = MM6R_VERSION_NUMBER,
            .commit = MM6R_VERSION_COMMIT,
            .date = MM6R_VERSION_DATE,
            .modified = MM6R_VERSION_MODIFIED};
}

std::string versionText(const BuildVersion& version) {
    if (version.commit.empty()) {
        return std::format("{} (no commit)", version.number);
    }
    return std::format("{} ({}{}, {})", version.number, version.commit, version.modified ? "+" : "",
                       version.date);
}

std::string versionText() {
    return versionText(buildVersion());
}

} // namespace mm6r::core
