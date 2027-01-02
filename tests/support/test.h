#pragma once

#include <cstdio>
#include <vector>

namespace hrt_test {

struct Case {
    const char* name;
    void (*fn)();
};

inline std::vector<Case>& cases() {
    static std::vector<Case> value;
    return value;
}

struct State {
    bool failed = false;
};

inline State& state() {
    static State value;
    return value;
}

inline void fail(const char* file, int line, const char* expression) {
    state().failed = true;
    std::fprintf(stderr, "%s:%d: expectation failed: %s\n", file, line, expression);
}

inline int run_all() {
    int failed = 0;
    for (const Case& item : cases()) {
        state() = State{};
        item.fn();
        if (state().failed) {
            std::fprintf(stderr, "FAIL %s\n", item.name);
            ++failed;
        } else {
            std::fprintf(stderr, "PASS %s\n", item.name);
        }
    }
    std::fprintf(stderr, "%zu cases, %d failed\n", cases().size(), failed);
    return failed == 0 ? 0 : 1;
}

}  // namespace hrt_test

#define HRT_TEST_CONCAT_IMPL(a, b) a##b
#define HRT_TEST_CONCAT(a, b) HRT_TEST_CONCAT_IMPL(a, b)

#define TEST(name)                                                               \
    static void HRT_TEST_CONCAT(hrt_test_fn_, name)();                           \
    namespace {                                                                  \
    struct HRT_TEST_CONCAT(hrt_test_reg_, name) {                                \
        HRT_TEST_CONCAT(hrt_test_reg_, name)() {                                 \
            ::hrt_test::cases().push_back(                                       \
                {#name, &HRT_TEST_CONCAT(hrt_test_fn_, name)});                  \
        }                                                                        \
    } HRT_TEST_CONCAT(hrt_test_inst_, name);                                     \
    }                                                                            \
    static void HRT_TEST_CONCAT(hrt_test_fn_, name)()

#define EXPECT_TRUE(cond)                                                        \
    do {                                                                         \
        if (!(cond)) {                                                           \
            ::hrt_test::fail(__FILE__, __LINE__, #cond);                         \
        }                                                                        \
    } while (false)

#define EXPECT_EQ(a, b)                                                          \
    do {                                                                         \
        if (!((a) == (b))) {                                                     \
            ::hrt_test::fail(__FILE__, __LINE__, #a " == " #b);                  \
        }                                                                        \
    } while (false)

#define EXPECT_FALSE(cond)                                                       \
    do {                                                                         \
        if ((cond)) {                                                            \
            ::hrt_test::fail(__FILE__, __LINE__, "!(" #cond ")");                \
        }                                                                        \
    } while (false)

#define EXPECT_NE(a, b)                                                          \
    do {                                                                         \
        if (!((a) != (b))) {                                                     \
            ::hrt_test::fail(__FILE__, __LINE__, #a " != " #b);                  \
        }                                                                        \
    } while (false)

#define ASSERT_TRUE(cond)                                                        \
    do {                                                                         \
        if (!(cond)) {                                                           \
            ::hrt_test::fail(__FILE__, __LINE__, #cond);                         \
            return;                                                              \
        }                                                                        \
    } while (false)

#define ASSERT_FALSE(cond)                                                       \
    do {                                                                         \
        if ((cond)) {                                                            \
            ::hrt_test::fail(__FILE__, __LINE__, "!(" #cond ")");                \
            return;                                                              \
        }                                                                        \
    } while (false)
#define ASSERT_EQ(a, b)                                                          \
    do {                                                                         \
        if (!((a) == (b))) {                                                     \
            ::hrt_test::fail(__FILE__, __LINE__, #a " == " #b);                  \
            return;                                                              \
        }                                                                        \
    } while (false)
