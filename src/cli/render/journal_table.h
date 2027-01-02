#pragma once

#include <ostream>
#include <string>
#include <string_view>
#include <vector>

#include "hrt/model/journal_entry.h"

namespace hrt::cli {

std::string escape_journal_preview(std::string_view text, std::size_t max_bytes = 60);
void print_journal_table(std::ostream& out, const std::vector<hrt::JournalEntry>& entries);

}  // namespace hrt::cli
