#include "hrt/model/profile.h"
#include "support/test.h"

using namespace hrt;

TEST(profile_bounds_and_direction) {
    EXPECT_EQ(parse_direction("feminizing").value(), Direction::feminizing);
    EXPECT_EQ(parse_direction("masculinizing").value(), Direction::masculinizing);
    EXPECT_FALSE(parse_direction("woman").ok());
    Profile p{Direction::feminizing, 28, 1700, 65000};
    EXPECT_TRUE(validate_profile(p).ok());
    p.age_years = 131;
    EXPECT_EQ(validate_profile(p).error().code, ErrorCode::out_of_range);
}

TEST(profile_rejects_out_of_range_measurements) {
    Profile p{Direction::masculinizing, 0, 500, 10000};
    EXPECT_TRUE(validate_profile(p).ok());
    p.height_mm = 499;
    EXPECT_EQ(validate_profile(p).error().code, ErrorCode::out_of_range);
    p = Profile{Direction::masculinizing, 130, 2500, 400000};
    EXPECT_TRUE(validate_profile(p).ok());
    p.weight_g = 400001;
    EXPECT_EQ(validate_profile(p).error().code, ErrorCode::out_of_range);
}
