#pragma once

#include <cstdint>
#include <limits>

namespace hrt {

__extension__ using i128 = __int128;

struct Fp {
    using Raw = std::int64_t;  // Q32.32: value = raw / 2^32
    Raw raw{};

    static constexpr Fp from_raw(Raw value) noexcept { return Fp{value}; }

    static constexpr Fp from_int(std::int64_t value) noexcept {
        const i128 scaled = static_cast<i128>(value) * (static_cast<i128>(1) << 32);
        return from_raw(clamp(scaled));
    }

    static constexpr Fp from_ratio(std::int64_t num, std::int64_t den) noexcept {
        if (den == 0) {
            if (num > 0) return max();
            if (num < 0) return min();
            return zero();
        }
        const i128 numerator = static_cast<i128>(num) * (static_cast<i128>(1) << 32);
        const i128 divisor = static_cast<i128>(den);
        return from_raw(clamp(rounded_div(numerator, divisor)));
    }

    static constexpr Fp zero() noexcept { return Fp{0}; }
    static constexpr Fp one() noexcept { return Fp{std::int64_t{1} << 32}; }
    static constexpr Fp max() noexcept { return Fp{std::numeric_limits<Raw>::max()}; }
    static constexpr Fp min() noexcept { return Fp{std::numeric_limits<Raw>::min()}; }

    static constexpr Raw clamp(i128 value) noexcept {
        if (value > static_cast<i128>(std::numeric_limits<Raw>::max())) {
            return std::numeric_limits<Raw>::max();
        }
        if (value < static_cast<i128>(std::numeric_limits<Raw>::min())) {
            return std::numeric_limits<Raw>::min();
        }
        return static_cast<Raw>(value);
    }

    static constexpr i128 rounded_div(i128 numerator, i128 denominator) noexcept {
        if (numerator == 0) return 0;
        if (denominator == 0) {
            const bool negative = numerator < 0;
            return negative ? static_cast<i128>(std::numeric_limits<Raw>::min())
                            : static_cast<i128>(std::numeric_limits<Raw>::max());
        }
        i128 quotient = numerator / denominator;
        const i128 remainder = numerator % denominator;
        if (remainder != 0) {
            const i128 abs_remainder = remainder < 0 ? -remainder : remainder;
            const i128 abs_denominator = denominator < 0 ? -denominator : denominator;
            if (abs_remainder * 2 >= abs_denominator) {
                const bool negative = (numerator < 0) != (denominator < 0);
                quotient += negative ? -1 : 1;
            }
        }
        return quotient;
    }
};

static_assert(sizeof(i128) >= 16, "Fp requires a 128-bit intermediate type");
static_assert(Fp::one().raw == (std::int64_t{1} << 32));

constexpr Fp sat_add(Fp a, Fp b) noexcept {
    return Fp::from_raw(Fp::clamp(static_cast<i128>(a.raw) + b.raw));
}

constexpr Fp sat_sub(Fp a, Fp b) noexcept {
    return Fp::from_raw(Fp::clamp(static_cast<i128>(a.raw) - b.raw));
}

constexpr Fp sat_mul(Fp a, Fp b) noexcept {
    const i128 product = static_cast<i128>(a.raw) * b.raw;
    const i128 divisor = static_cast<i128>(1) << 32;
    return Fp::from_raw(Fp::clamp(Fp::rounded_div(product, divisor)));
}

constexpr Fp sat_div(Fp a, Fp b) noexcept {
    if (b.raw == 0) {
        if (a.raw > 0) return Fp::max();
        if (a.raw < 0) return Fp::min();
        return Fp::zero();
    }
    const i128 numerator = static_cast<i128>(a.raw) * (static_cast<i128>(1) << 32);
    return Fp::from_raw(Fp::clamp(Fp::rounded_div(numerator, b.raw)));
}

constexpr Fp sat_neg(Fp a) noexcept {
    if (a.raw == std::numeric_limits<Fp::Raw>::min()) return Fp::max();
    return Fp::from_raw(-a.raw);
}

constexpr Fp sat_mul_int(Fp a, std::int64_t value) noexcept {
    return Fp::from_raw(Fp::clamp(static_cast<i128>(a.raw) * value));
}

constexpr bool operator==(Fp a, Fp b) noexcept { return a.raw == b.raw; }
constexpr bool operator!=(Fp a, Fp b) noexcept { return a.raw != b.raw; }
constexpr bool operator<(Fp a, Fp b) noexcept { return a.raw < b.raw; }
constexpr bool operator>(Fp a, Fp b) noexcept { return b.raw < a.raw; }
constexpr bool operator<=(Fp a, Fp b) noexcept { return !(b.raw < a.raw); }
constexpr bool operator>=(Fp a, Fp b) noexcept { return !(a.raw < b.raw); }

}  // namespace hrt
