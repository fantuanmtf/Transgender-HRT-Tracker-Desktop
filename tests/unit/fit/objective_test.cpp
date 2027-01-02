#include "hrt/fit/objective.h"
#include "support/test.h"

TEST(objective_and_weights) {
    EXPECT_TRUE(hrt::squared_observation_term(hrt::Fp::from_int(10), hrt::Fp::from_int(10)).raw == 0);
    const auto huge = hrt::squared_observation_term(hrt::Fp::from_int(1000000), hrt::Fp::from_int(1));
    EXPECT_EQ(huge.raw, hrt::Fp::from_int(10000).raw);
    EXPECT_EQ(hrt::posterior_weight(hrt::Fp::from_int(3), hrt::Fp::from_int(3)).raw,
              hrt::Fp::one().raw);
    EXPECT_TRUE(hrt::posterior_weight(hrt::Fp::from_int(4), hrt::Fp::from_int(3)).raw <
                hrt::Fp::one().raw);
    EXPECT_EQ(hrt::prior_term(hrt::Fp::from_ratio(3, 4), hrt::Fp::from_ratio(3, 4)).raw,
              hrt::Fp::one().raw);
}
