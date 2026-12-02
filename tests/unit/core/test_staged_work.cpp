#include "mm6r/core/staged_work.h"

#include <doctest/doctest.h>

#include <vector>

using mm6r::core::StagedWork;

TEST_CASE("StagedWork: a part a run, the share done by the weights") {
    std::vector<int> ran;
    StagedWork work;
    CHECK(work.done() == doctest::Approx(1.0));
    work.add(1, [&] {
        ran.push_back(1);
        return mm6r::core::Result<void>{};
    });
    work.add(3, [&] {
        ran.push_back(2);
        return mm6r::core::Result<void>{};
    });
    CHECK(work.weight() == 4);
    CHECK(work.done() == doctest::Approx(0.0));
    const auto first = work.run();
    REQUIRE(first.ok());
    CHECK_FALSE(first.value());
    CHECK(work.done() == doctest::Approx(0.25));
    const auto second = work.run();
    REQUIRE(second.ok());
    CHECK(second.value());
    CHECK(work.finished());
    CHECK(work.doneWeight() == 4);
    CHECK(ran == std::vector<int>{1, 2});
    CHECK(work.run().value()); // nothing left
}

TEST_CASE("StagedWork: runs on while asked, stops at a failure") {
    StagedWork work;
    int ran = 0;
    for (int i = 0; i < 3; ++i) {
        work.add(1, [&] {
            ++ran;
            return mm6r::core::Result<void>{};
        });
    }
    work.add(1, [] { return mm6r::core::Result<void>(mm6r::core::makeError("broken", "part")); });
    work.add(1, [&] {
        ++ran;
        return mm6r::core::Result<void>{};
    });
    int asked = 0;
    const auto some = work.run([&] { return ++asked < 2; });
    REQUIRE(some.ok());
    CHECK(ran == 2);
    const auto failed = work.run([] { return true; });
    CHECK_FALSE(failed.ok());
    CHECK(ran == 3);
    CHECK(work.done() == doctest::Approx(0.6));
    CHECK_FALSE(work.finished());
}

TEST_CASE("StagedWork: parts of no weight count as done once run") {
    StagedWork work;
    work.add(0, [] { return mm6r::core::Result<void>{}; });
    CHECK(work.done() == doctest::Approx(0.0));
    REQUIRE(work.run().ok());
    CHECK(work.done() == doctest::Approx(1.0));
}
