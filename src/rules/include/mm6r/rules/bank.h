#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace mm6r::rules {

// The bank of a town (08; read from the exe): the party's gold carried and
// in the bank after a deposit or a withdrawal.
struct BankBalance {
    std::int64_t gold = 0;
    std::int64_t bank = 0;
};

// The longest amount the banker's question takes (read from the exe).
inline constexpr std::size_t kBankAmountDigits = 10;

// The amount typed, as the exe reads it: the number its digits make; 0 for
// none.
[[nodiscard]] std::int64_t bankAmount(std::string_view typed) noexcept;
// What typing `text` to `typed` makes: its digits added, up to
// kBankAmountDigits (the exe's question takes any letters, to read them as no
// number: only digits here).
[[nodiscard]] std::string typedAmount(std::string typed, std::string_view text);

// `amount` put in the bank; more than the gold carried puts all of it.
[[nodiscard]] BankBalance deposit(BankBalance balance, std::int64_t amount) noexcept;
// `amount` taken out; more than is in the bank takes all of it.
[[nodiscard]] BankBalance withdraw(BankBalance balance, std::int64_t amount) noexcept;

} // namespace mm6r::rules
