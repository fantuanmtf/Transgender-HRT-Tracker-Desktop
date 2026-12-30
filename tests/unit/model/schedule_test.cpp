#include "hrt/model/dose_event.h"
#include "hrt/model/schedule.h"
#include "support/test.h"

using namespace hrt;

TEST(dose_event_validation) {
    DoseEvent event{1, "estradiol_oral", 2000, Instant{1767225600}};
    EXPECT_TRUE(validate_dose_event(event).ok());
    event.id = 0;
    EXPECT_EQ(validate_dose_event(event).error().code, ErrorCode::invalid_argument);
    event = DoseEvent{1, "", 2000, Instant{1767225600}};
    EXPECT_EQ(validate_dose_event(event).error().code, ErrorCode::invalid_argument);
    event = DoseEvent{1, "estradiol_oral", -1, Instant{1767225600}};
    EXPECT_EQ(validate_dose_event(event).error().code, ErrorCode::invalid_argument);
    event = DoseEvent{1, "estradiol_oral", 2000, Instant{kMaxInstantSeconds + 1}};
    EXPECT_EQ(validate_dose_event(event).error().code, ErrorCode::out_of_range);
}

TEST(schedule_expands_and_respects_caps) {
    const Instant start{1767225600};
    const auto times = expand_schedule(start, Duration{7 * 86400}, 3).value();
    EXPECT_EQ(times.size(), 3U);
    EXPECT_EQ(times[2].seconds, 1767225600 + 14 * 86400);
    EXPECT_FALSE(expand_schedule(start, Duration{1}, 0).ok());
    EXPECT_FALSE(expand_schedule(start, Duration{1}, 10001).ok());
    EXPECT_FALSE(expand_schedule(Instant{kMaxInstantSeconds}, Duration{1}, 2).ok());
}

TEST(schedule_single_and_invalid_inputs) {
    const auto one = expand_schedule(Instant{0}, Duration{60}, 1).value();
    EXPECT_EQ(one.size(), 1U);
    EXPECT_EQ(one[0].seconds, 0);
    EXPECT_FALSE(expand_schedule(Instant{0}, Duration{0}, 1).ok());
    EXPECT_FALSE(expand_schedule(Instant{kMinInstantSeconds - 1}, Duration{1}, 1).ok());
    EXPECT_EQ(expand_schedule(Instant{0}, Duration{1}, 10000).value().size(), 10000U);
    EXPECT_FALSE(expand_schedule(Instant{0}, Duration{1}, 10001).ok());
}
