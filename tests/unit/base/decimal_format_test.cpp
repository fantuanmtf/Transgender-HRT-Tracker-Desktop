#include "hrt/base/decimal_format.h"
#include "hrt/base/fp.h"
#include "support/test.h"

TEST(format_scaled_decimal_fixed_places) {
    EXPECT_EQ(hrt::format_scaled_decimal(0, 2), "0.00");
    EXPECT_EQ(hrt::format_scaled_decimal(550000, 2), "5500.00");
    EXPECT_EQ(hrt::format_scaled_decimal(12345, 2), "123.45");
    EXPECT_EQ(hrt::format_scaled_decimal(7, 3), "0.007");
}

TEST(format_fp_decimal_rounds_half_up) {
    EXPECT_EQ(hrt::format_fp_decimal(hrt::Fp::from_ratio(1, 3), 3), "0.333");
    EXPECT_EQ(hrt::format_fp_decimal(hrt::Fp::from_ratio(2, 3), 3), "0.667");
    EXPECT_EQ(hrt::format_fp_decimal(hrt::Fp::from_ratio(7, 4), 3), "1.750");
}
