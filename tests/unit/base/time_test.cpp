#include "hrt/base/time.h"
#include "support/test.h"

using namespace hrt;

TEST(instants_parse_and_format_utc) {
    EXPECT_EQ(parse_instant("1970-01-01T00:00:00Z").value().seconds, 0);
    EXPECT_EQ(parse_instant("2026-01-01T00:00:00Z").value().seconds, 1767225600);
    EXPECT_EQ(parse_instant("2026-01-01T01:00:00+01:00").value().seconds, 1767225600);
    EXPECT_EQ(format_instant(Instant{1767225600}), "2026-01-01T00:00:00Z");
}

TEST(instants_reject_bad_dates) {
    EXPECT_FALSE(parse_instant("2025-02-29T00:00:00Z").ok());
    EXPECT_TRUE(parse_instant("2024-02-29T00:00:00Z").ok());
    EXPECT_FALSE(parse_instant("2026-01-01T00:00:00").ok());
    EXPECT_FALSE(parse_instant("2026-01-01T00:00:60Z").ok());
    EXPECT_FALSE(parse_instant("1970-01-01T00:00:00+01:00").ok()); // before epoch
}

TEST(durations_parse_positive_units) {
    EXPECT_EQ(parse_duration("30m").value().seconds, 1800);
    EXPECT_EQ(parse_duration("7d").value().seconds, 604800);
    EXPECT_EQ(parse_duration("1w").value().seconds, 604800);
    EXPECT_FALSE(parse_duration("0s").ok());
    EXPECT_FALSE(parse_duration("-1d").ok());
    EXPECT_FALSE(parse_duration("7").ok());
    EXPECT_FALSE(parse_duration("1y").ok());
}
