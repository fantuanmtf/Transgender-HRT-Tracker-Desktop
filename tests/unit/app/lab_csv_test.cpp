#include <string>

#include "hrt/app/lab_csv.h"
#include "support/test.h"

using namespace hrt;

TEST(lab_csv_parses_header_quotes_crlf_and_blank_lines) {
    const std::string text =
        "\r\n"
        "analyte,value,unit,at\r\n"
        "testosterone,550,ng/dL,2026-01-14T08:00:00Z\r\n"
        "\r\n"
        "\"estradiol\",\"100.50\",\"pg/mL\",\"2026-01-15T08:00:00Z\"\r\n";
    const auto parsed = parse_lab_csv(text);
    ASSERT_TRUE(parsed.ok());
    ASSERT_TRUE(parsed.value().size() == 2);
    EXPECT_TRUE(parsed.value()[0].analyte == Analyte::testosterone);
    EXPECT_TRUE(parsed.value()[0].value_hundredths == 550000);
    EXPECT_TRUE(parsed.value()[0].unit == "pg/mL");
    EXPECT_TRUE(parsed.value()[1].value_hundredths == 10050);
}

TEST(lab_csv_rejects_bad_header_bom_quotes_precision_and_empty) {
    EXPECT_FALSE(parse_lab_csv("").ok());
    EXPECT_FALSE(parse_lab_csv("Analyte,value,unit,at\nestradiol,1,pg/mL,2026-01-01T00:00:00Z\n").ok());
    EXPECT_FALSE(parse_lab_csv("\xEF\xBB\xBF" "analyte,value,unit,at\n"
                               "estradiol,1,pg/mL,2026-01-01T00:00:00Z\n").ok());
    EXPECT_FALSE(parse_lab_csv("analyte,value,unit,at\n"
                               "estradiol,1,pg/mL,2026-01-01T00:00:00Z,extra\n").ok());
    EXPECT_FALSE(parse_lab_csv("analyte,value,unit,at\n"
                               "estradiol,1.234,pg/mL,2026-01-01T00:00:00Z\n").ok());
    EXPECT_FALSE(parse_lab_csv("analyte,value,unit,at\n"
                               "\"estradiol,1,pg/mL,2026-01-01T00:00:00Z\n").ok());
    EXPECT_FALSE(parse_lab_csv("analyte,value,unit,at\n"
                               "estradiol,\"1\"x,pg/mL,2026-01-01T00:00:00Z\n").ok());
    EXPECT_FALSE(parse_lab_csv("analyte,value,unit,at\n"
                               "\xFF,1,pg/mL,2026-01-01T00:00:00Z\n").ok());
    EXPECT_FALSE(parse_lab_csv("analyte,value,unit,at\n").ok());
}

TEST(lab_csv_handles_escaped_quotes_and_row_limit) {
    const auto escaped = parse_lab_csv("\"analyte\",\"value\",\"unit\",\"at\"\n"
                                       "estradiol,1,pg/mL,2026-01-01T00:00:00Z\n");
    ASSERT_TRUE(escaped.ok());
    const auto doubled = parse_lab_csv("analyte,value,unit,at\n"
                                       "estradiol,\"1\"\"0\",pg/mL,2026-01-01T00:00:00Z\n");
    EXPECT_FALSE(doubled.ok());
    const auto quoted_blank = parse_lab_csv("analyte,value,unit,at\n\"\"\n");
    EXPECT_FALSE(quoted_blank.ok());
    const auto bad_utf8 = parse_lab_csv("analyte,value,unit,at\n"
                                        "estradiol,1,pg/mL,2026-01-01T00:00:00Z\n"
                                        "\xFF,1,pg/mL,2026-01-01T00:00:00Z\n");
    EXPECT_FALSE(bad_utf8.ok());
    EXPECT_TRUE(bad_utf8.error().message.find("line 3") != std::string::npos);
    std::string many = "analyte,value,unit,at\n";
    for (int i = 0; i < 10001; ++i) {
        many += "estradiol,1,pg/mL,2026-01-01T00:00:00Z\n";
    }
    const auto too_many = parse_lab_csv(many);
    EXPECT_FALSE(too_many.ok());
    EXPECT_TRUE(too_many.error().message.find("line") != std::string::npos);
}
