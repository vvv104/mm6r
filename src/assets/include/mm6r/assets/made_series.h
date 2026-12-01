#pragma once

#include "mm6r/core/image.h"

#include <atomic>
#include <cstddef>
#include <functional>
#include <future>
#include <mutex>
#include <optional>
#include <vector>

namespace mm6r::assets {

// A row of images made one after another on another thread, so that no frame
// waits for them: from `first` on, round to the one before it. Destroying it
// waits for the one being made; the rest are left.
class MadeSeries {
public:
    MadeSeries(std::size_t count, std::size_t first, std::function<core::Image(std::size_t)> make);
    ~MadeSeries();

    MadeSeries(const MadeSeries&) = delete;
    MadeSeries& operator=(const MadeSeries&) = delete;
    MadeSeries(MadeSeries&&) = delete;
    MadeSeries& operator=(MadeSeries&&) = delete;

    // Image `at`, handed over: none while it is not made yet, none once taken.
    [[nodiscard]] std::optional<core::Image> take(std::size_t at);
    // Until all of them are made.
    void wait() const;

private:
    void run(std::size_t first);

    std::function<core::Image(std::size_t)> m_make;
    std::mutex m_mutex;
    std::vector<std::optional<core::Image>> m_images; // under m_mutex
    std::atomic<bool> m_stop{false};
    std::future<void> m_done; // last, so that it goes first: the thread uses the rest
};

} // namespace mm6r::assets
