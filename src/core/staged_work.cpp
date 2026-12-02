#include "mm6r/core/staged_work.h"

#include <utility>

namespace mm6r::core {

void StagedWork::add(std::uint64_t weight, std::function<Result<void>()> run) {
    m_total += weight;
    m_parts.push_back({.weight = weight, .run = std::move(run)});
}

Result<bool> StagedWork::run(const std::function<bool()>& more) {
    do {
        if (finished()) {
            break;
        }
        auto& part = m_parts[m_next];
        if (auto ran = part.run(); !ran) {
            return ran.error();
        }
        m_done += part.weight;
        part.run = nullptr; // what it held goes
        ++m_next;
    } while (more && more());
    return finished();
}

double StagedWork::done() const noexcept {
    if (m_total == 0) {
        return finished() ? 1.0 : 0.0;
    }
    return static_cast<double>(m_done) / static_cast<double>(m_total);
}

} // namespace mm6r::core
