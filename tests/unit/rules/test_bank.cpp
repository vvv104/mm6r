#include "mm6r/rules/bank.h"

#include <doctest/doctest.h>

#include <ostream>

using mm6r::rules::BankBalance;

TEST_CASE("bank: a deposit puts the amount in, all the gold where more is asked") {
    const auto put = mm6r::rules::deposit({.gold = 200, .bank = 50}, 120);
    CHECK(put.gold == 80);
    CHECK(put.bank == 170);
    const auto all = mm6r::rules::deposit({.gold = 200, .bank = 50}, 1000);
    CHECK(all.gold == 0);
    CHECK(all.bank == 250);
    const auto none = mm6r::rules::deposit({.gold = 200, .bank = 50}, 0);
    CHECK(none.gold == 200);
    CHECK(none.bank == 50);
}

TEST_CASE("bank: a withdrawal takes the amount out, all of the bank where more is asked") {
    const auto taken = mm6r::rules::withdraw({.gold = 10, .bank = 500}, 300);
    CHECK(taken.gold == 310);
    CHECK(taken.bank == 200);
    const auto all = mm6r::rules::withdraw({.gold = 10, .bank = 500}, 9999);
    CHECK(all.gold == 510);
    CHECK(all.bank == 0);
}

TEST_CASE("bank: the amount typed, ten digits at most, read as a number") {
    CHECK(mm6r::rules::bankAmount("") == 0);
    CHECK(mm6r::rules::bankAmount("0150") == 150);
    CHECK(mm6r::rules::bankAmount("9999999999") == 9999999999);
    CHECK(mm6r::rules::typedAmount("12", "3a4") == "1234");
    CHECK(mm6r::rules::typedAmount("123456789", "123") == "1234567891");
    CHECK(mm6r::rules::typedAmount("", "x").empty());
}
