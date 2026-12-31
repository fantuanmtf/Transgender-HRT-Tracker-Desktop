#include "hrt/version.h"
#include "support/test.h"

#include <string_view>

TEST(version_is_0_1_0) {
    EXPECT_EQ(hrt::version_string(), std::string_view("0.1.0"));
}
