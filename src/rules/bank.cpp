#include "mm6r/rules/bank.h"

#include <algorithm>

namespace mm6r::rules {

std::int64_t bankAmount(std::string_view typed) noexcept {
    std::int64_t amount = 0;
    for (const char c : typed) {
        if (c < '0' || c > '9') {
            break;
        }
        amount = (amount * 10) + (c - '0');
    }
    return amount;
}

std::string typedAmount(std::string typed, std::string_view text) {
    for (const char c : text) {
        if (c >= '0' && c <= '9' && typed.size() < kBankAmountDigits) {
            typed += c;
        }
    }
    return typed;
}

BankBalance deposit(BankBalance balance, std::int64_t amount) noexcept {
    const auto moved = std::clamp<std::int64_t>(amount, 0, std::max<std::int64_t>(balance.gold, 0));
    return {.gold = balance.gold - moved, .bank = balance.bank + moved};
}

BankBalance withdraw(BankBalance balance, std::int64_t amount) noexcept {
    const auto moved = std::clamp<std::int64_t>(amount, 0, std::max<std::int64_t>(balance.bank, 0));
    return {.gold = balance.gold + moved, .bank = balance.bank - moved};
}

} // namespace mm6r::rules
