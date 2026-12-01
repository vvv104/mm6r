#include "mm6r/assets/made_series.h"

#include <utility>

namespace mm6r::assets {

MadeSeries::MadeSeries(std::size_t count, std::size_t first, std::function<core::Image(std::size_t)> make)
    : m_make(std::move(make)), m_images(count),
      m_done(std::async(std::launch::async, [this, first] { run(first); })) {}

MadeSeries::~MadeSeries() {
    m_stop = true; // m_done, going first, waits for the thread
}

std::optional<core::Image> MadeSeries::take(std::size_t at) {
    const std::scoped_lock lock(m_mutex);
    return at < m_images.size() ? std::exchange(m_images[at], std::nullopt) : std::nullopt;
}

void MadeSeries::wait() const {
    m_done.wait();
}

void MadeSeries::run(std::size_t first) {
    const auto count = m_images.size();
    for (std::size_t i = 0; i < count && !m_stop; ++i) {
        const auto at = (first + i) % count;
        auto image = m_make(at);
        const std::scoped_lock lock(m_mutex);
        m_images[at] = std::move(image);
    }
}

} // namespace mm6r::assets
