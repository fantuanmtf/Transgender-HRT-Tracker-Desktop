#include "hrt/base/decimal.h"
#include "support/test.h"

using namespace hrt;

TEST(decimal_exact_conversions) {
    EXPECT_EQ(parse_scaled_decimal("0.5", 3, 1000000000).value(), 500ULL);      // 0.5 mg -> 500 ug
    EXPECT_EQ(parse_scaled_decimal("2", 3, 1000000000).value(), 2000ULL);
    EXPECT_EQ(parse_scaled_decimal("9223372036854775.807", 3, 9223372036854775807ULL).value(),
              9223372036854775807ULL); // largest int64 microgram dose
    EXPECT_EQ(parse_scaled_decimal("1.5000", 2, 1000).value(), 150ULL);
    EXPECT_FALSE(parse_scaled_decimal("-1", 3, 1000).ok());
    EXPECT_FALSE(parse_scaled_decimal("1.2345", 3, 1000).ok());
    EXPECT_FALSE(parse_scaled_decimal("1e3", 3, 1000).ok());
    EXPECT_FALSE(parse_scaled_decimal(".", 3, 1000).ok());
    EXPECT_FALSE(parse_scaled_decimal("1001", 0, 1000).ok());
}
