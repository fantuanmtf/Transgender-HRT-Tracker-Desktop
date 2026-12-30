#include "hrt/base/pgml.h"
#include "support/test.h"

using namespace hrt;

TEST(pgml_formats_integer_hundredths) {
    EXPECT_EQ(format_pg_ml(PgMl{1234, false}), "12.34 pg/mL");
    EXPECT_EQ(format_pg_ml(PgMl{5, false}), "0.05 pg/mL");
    EXPECT_EQ(format_pg_ml(PgMl{0, false}), "0.00 pg/mL");
    EXPECT_EQ(format_pg_ml(PgMl::saturated()), "2147483648.00 pg/mL [capped]");
}

TEST(pgml_from_fp_rounds_and_caps) {
    EXPECT_EQ(pgml_from_fp(Fp::from_int(1), false).hundredths, 100);
    EXPECT_EQ(pgml_from_fp(Fp::from_ratio(123, 100), false).hundredths, 123);
    EXPECT_EQ(pgml_from_fp(Fp::max(), false), PgMl::saturated());
    EXPECT_EQ(pgml_from_fp(Fp::from_int(2), true).capped, true);
    EXPECT_EQ(pgml_from_fp(Fp::from_int(-1), false).hundredths, 0);
}
