#include "hrt/store/json_parser.h"
#include "hrt/store/json_writer.h"
#include "support/test.h"

namespace {

using hrt::JsonValue;
using hrt::parse_json;
using hrt::write_json;

}  // namespace

TEST(json_rejects_floats_duplicates_and_deep_nesting) {
    EXPECT_FALSE(parse_json("{\"x\":1.0}").ok());
    EXPECT_FALSE(parse_json("{\"x\":1e3}").ok());
    EXPECT_FALSE(parse_json("{\"x\":1,\"x\":2}").ok());
    EXPECT_FALSE(parse_json("{\"x\":01}").ok());
    EXPECT_FALSE(parse_json(std::string(40, '[') + std::string(40, ']')).ok());
    EXPECT_EQ(parse_json("{\"x\":-42}").value().data.index(), 5U);
    EXPECT_EQ(parse_json("-42").value().data.index(), 2U);
}

TEST(json_accepts_valid_numbers_and_escapes) {
    EXPECT_EQ(parse_json("-9223372036854775808").value().data.index(), 2U);
    EXPECT_FALSE(parse_json("9223372036854775808").ok());
    EXPECT_FALSE(parse_json("+1").ok());
    EXPECT_FALSE(parse_json("00").ok());
    const auto value = parse_json("{\"s\":\"a\\n\\t\\\"\\\\\\/\\u00e9\"}").value();
    const auto& object = std::get<JsonValue::Object>(value.data);
    EXPECT_EQ(object.size(), 1U);
    EXPECT_EQ(std::get<std::string>(object[0].second.data), "a\n\t\"\\/\xC3\xA9");
}

TEST(json_rejects_invalid_strings_and_trailing_text) {
    EXPECT_FALSE(parse_json("{\"s\":\"bad\\q\"}").ok());
    EXPECT_FALSE(parse_json("{\"s\":\"line\nbreak\"}").ok());
    EXPECT_FALSE(parse_json("{\"s\":\"\\ud800\"}").ok());
    EXPECT_FALSE(parse_json("null trailing").ok());
    EXPECT_FALSE(parse_json("{\"a\":1,}").ok());
    EXPECT_FALSE(parse_json("[1,]").ok());
    EXPECT_FALSE(parse_json("").ok());
}

TEST(json_writer_is_compact_deterministic_and_escapes) {
    const auto parsed = parse_json(" { \"a\" : [1, true, null, \"x\\n\\\"\"] } ").value();
    const std::string expected = "{\"a\":[1,true,null,\"x\\n\\\"\"]}";
    EXPECT_EQ(write_json(parsed).value(), expected);
    EXPECT_EQ(write_json(parsed).value(), expected);
}

TEST(json_writer_rejects_duplicate_keys) {
    JsonValue::Object object;
    object.emplace_back("x", JsonValue(std::int64_t{1}));
    object.emplace_back("x", JsonValue(std::int64_t{2}));
    EXPECT_FALSE(write_json(JsonValue(std::move(object))).ok());
}
