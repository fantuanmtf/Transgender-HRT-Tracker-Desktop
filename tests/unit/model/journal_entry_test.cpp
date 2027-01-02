#include <cstdint>
#include <limits>
#include <string>

#include "hrt/model/journal_entry.h"
#include "hrt/store/vault.h"
#include "support/test.h"

using namespace hrt;

TEST(journal_text_validation_limits_and_utf8) {
    EXPECT_TRUE(validate_journal_text("hello").ok());
    EXPECT_TRUE(validate_journal_text("line one\nline two\t\xE4\xBD\xA0\xE5\xA5\xBD").ok());
    EXPECT_EQ(validate_journal_text("").error().code, ErrorCode::invalid_argument);
    EXPECT_EQ(validate_journal_text(std::string(1, '\0')).error().code,
              ErrorCode::invalid_argument);
    EXPECT_EQ(validate_journal_text(std::string(kMaxJournalTextBytes + 1, 'a')).error().code,
              ErrorCode::invalid_argument);
    EXPECT_TRUE(validate_journal_text(std::string(kMaxJournalTextBytes, 'a')).ok());
    EXPECT_EQ(validate_journal_text("\xC0\xAF").error().code, ErrorCode::invalid_argument);
    EXPECT_EQ(validate_journal_text("\xED\xA0\x80").error().code, ErrorCode::invalid_argument);
    EXPECT_EQ(validate_journal_text("\xF4\x90\x80\x80").error().code,
              ErrorCode::invalid_argument);
    EXPECT_EQ(validate_journal_text("\xE4\xBD").error().code, ErrorCode::invalid_argument);
    EXPECT_EQ(validate_journal_text("\x80").error().code, ErrorCode::invalid_argument);
}

TEST(journal_entry_validation_and_id_allocation) {
    const JournalEntry good{1, Instant{1767225600}, "note"};
    EXPECT_TRUE(validate_journal_entry(good).ok());
    JournalEntry bad = good;
    bad.id = 0;
    EXPECT_EQ(validate_journal_entry(bad).error().code, ErrorCode::invalid_argument);
    bad = good;
    bad.at.seconds = -1;
    EXPECT_EQ(validate_journal_entry(bad).error().code, ErrorCode::out_of_range);
    bad = good;
    bad.text.clear();
    EXPECT_EQ(validate_journal_entry(bad).error().code, ErrorCode::invalid_argument);

    Vault vault{};
    EXPECT_EQ(next_journal_id(vault).value(), 1U);
    vault.journal = {JournalEntry{2, Instant{1}, "a"}, JournalEntry{7, Instant{2}, "b"}};
    EXPECT_EQ(next_journal_id(vault).value(), 8U);
    vault.journal[1].id = std::numeric_limits<std::uint64_t>::max();
    EXPECT_EQ(next_journal_id(vault).error().code, ErrorCode::out_of_range);
}
