#include "mm6r/assets/made_series.h"

#include <doctest/doctest.h>

#include <atomic>
#include <cstddef>
#include <future>
#include <vector>

using mm6r::assets::MadeSeries;

namespace {

mm6r::core::Image wide(std::size_t at) {
    return {static_cast<mm6r::u32>(at + 1), 1};
}

} // namespace

TEST_CASE("MadeSeries: each image made once, from the first asked for on, taken once") {
    std::vector<std::size_t> order;
    MadeSeries series(4, 2, [&order](std::size_t at) {
        order.push_back(at);
        return wide(at);
    });
    series.wait();
    CHECK(order == std::vector<std::size_t>{2, 3, 0, 1});
    for (std::size_t at = 0; at < 4; ++at) {
        const auto image = series.take(at);
        CHECK((image && image->width() == at + 1));
        CHECK_FALSE(series.take(at));
    }
    CHECK_FALSE(series.take(4));
}

TEST_CASE("MadeSeries: what is not made yet is not waited for, what is made is there before the rest") {
    std::promise<void> reached;
    std::promise<void> go;
    MadeSeries series(2, 0, [&](std::size_t at) {
        if (at == 1) {
            reached.set_value();
            go.get_future().wait();
        }
        return wide(at);
    });
    reached.get_future().wait();
    CHECK(series.take(0));
    CHECK_FALSE(series.take(1));
    go.set_value();
    series.wait();
    CHECK(series.take(1));
}

TEST_CASE("MadeSeries: destroyed, it makes no more") {
    std::atomic<int> made{0};
    std::promise<void> reached;
    {
        const MadeSeries series(1000000, 0, [&](std::size_t at) {
            if (made++ == 0) {
                reached.set_value();
            }
            return wide(at % 2);
        });
        reached.get_future().wait();
    }
    CHECK(made < 1000000);
    const MadeSeries none(0, 0, wide);
    none.wait();
}
