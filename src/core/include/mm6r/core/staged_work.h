#pragma once

#include "mm6r/core/result.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace mm6r::core {

// Work done a part at a time, so that something is drawn between the parts
// (a loading screen): each part with its weight, how much of the work it is
// (the bytes it reads, say), the share done counted by them.
class StagedWork {
public:
    void add(std::uint64_t weight, std::function<Result<void>()> run);

    // Runs the next part, then more while `more` says so and parts are left;
    // the first part that fails stops it. Whether all are done.
    Result<bool> run(const std::function<bool()>& more = {});

    [[nodiscard]] bool finished() const noexcept { return m_next == m_parts.size(); }
    [[nodiscard]] std::uint64_t weight() const noexcept { return m_total; }
    [[nodiscard]] std::uint64_t doneWeight() const noexcept { return m_done; }
    // The share of the weight done, 0 to 1; 1 with nothing to do.
    [[nodiscard]] double done() const noexcept;

private:
    struct Part {
        std::uint64_t weight = 0;
        std::function<Result<void>()> run;
    };
    std::vector<Part> m_parts;
    std::size_t m_next = 0;
    std::uint64_t m_total = 0;
    std::uint64_t m_done = 0;
};

} // namespace mm6r::core
