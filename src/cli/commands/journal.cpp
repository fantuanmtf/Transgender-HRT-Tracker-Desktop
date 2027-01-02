#include "commands/journal.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

#include "hrt/app/vault_session.h"
#include "hrt/base/decimal.h"
#include "hrt/base/time.h"
#include "hrt/drugs/catalog.h"
#include "hrt/model/journal_entry.h"
#include "hrt/store/vault.h"
#include "io/password.h"
#include "render/journal_table.h"

namespace hrt::cli {
namespace {

Error with_field(const Error& error, const char* field) {
    return Error{error.code, std::string("invalid ") + field + ": " + error.message};
}

Instant current_instant() {
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(now).count();
    return Instant{static_cast<std::int64_t>(seconds)};
}

bool parse_positive_id(const CliArgs& args, CliContext& ctx, std::uint64_t& id) {
    if (args.positionals.size() != 1) {
        return false;
    }
    const auto parsed = parse_scaled_decimal(args.positionals[0], 0,
                                              std::numeric_limits<std::uint64_t>::max());
    if (!parsed.ok()) {
        report_error(ctx, with_field(parsed.error(), "journal-id"));
        return false;
    }
    if (parsed.value() == 0) {
        report_error(ctx, Error{ErrorCode::invalid_argument,
                                "journal id must be greater than 0"});
        return false;
    }
    id = parsed.value();
    return true;
}

char ascii_lower(char ch) noexcept {
    return (ch >= 'A' && ch <= 'Z') ? static_cast<char>(ch - 'A' + 'a') : ch;
}

bool contains_ascii_case_insensitive(std::string_view haystack, std::string_view needle) {
    if (needle.empty()) return true;
    if (needle.size() > haystack.size()) return false;
    for (std::size_t i = 0; i + needle.size() <= haystack.size(); ++i) {
        bool matches = true;
        for (std::size_t j = 0; j < needle.size(); ++j) {
            if (ascii_lower(haystack[i + j]) != ascii_lower(needle[j])) {
                matches = false;
                break;
            }
        }
        if (matches) return true;
    }
    return false;
}

}  // namespace

int cmd_journal_add(const CliArgs& args, CliContext& ctx) {
    if (!args.positionals.empty()) {
        return usage_error(
            ctx,
            "usage: hrt journal add --text <text> [--at <ISO-8601>]");
    }
    const Status required = args.require_flags({"text"});
    if (!required.ok()) return usage_error(ctx, required.error().message);
    const std::string& text = *args.find_value("text");
    const Status text_status = validate_journal_text(text);
    if (!text_status.ok()) return report_error(ctx, text_status.error());
    Instant at{};
    if (const std::string* at_text = args.find_value("at"); at_text != nullptr) {
        const auto parsed = parse_instant(*at_text);
        if (!parsed.ok()) return report_error(ctx, with_field(parsed.error(), "at"));
        at = parsed.value();
    } else {
        at = current_instant();
    }

    const auto session = open_vault_session(
        ctx.vault_path, all_drugs(),
        [&ctx](std::string_view prompt) { return read_password(std::cin, ctx.out, prompt); });
    if (!session.ok()) return report_error(ctx, session.error());
    Vault vault = session.value().vault;
    const auto next = next_journal_id(vault);
    if (!next.ok()) return report_error(ctx, next.error());
    if (next.value() > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
        return report_error(ctx, Error{ErrorCode::out_of_range, "journal id overflow"});
    }
    JournalEntry entry{next.value(), at, text};
    const Status valid = validate_journal_entry(entry);
    if (!valid.ok()) return report_error(ctx, valid.error());
    vault.journal.push_back(entry);
    VaultSession active = session.value();
    active.vault = std::move(vault);
    const Status saved = save_vault_session(active);
    if (!saved.ok()) return report_error(ctx, saved.error());
    ctx.out << "Added journal entry " << entry.id << ".\n";
    return 0;
}

int cmd_journal_list(const CliArgs& args, CliContext& ctx) {
    if (!args.positionals.empty() || !args.options.empty()) {
        return usage_error(ctx, "usage: hrt journal list");
    }
    const auto session = open_vault_session(
        ctx.vault_path, all_drugs(),
        [&ctx](std::string_view prompt) { return read_password(std::cin, ctx.out, prompt); });
    if (!session.ok()) return report_error(ctx, session.error());
    if (session.value().vault.journal.empty()) {
        ctx.out << "No journal entries.\n";
        return 0;
    }
    print_journal_table(ctx.out, session.value().vault.journal);
    return 0;
}

int cmd_journal_show(const CliArgs& args, CliContext& ctx) {
    if (args.positionals.size() != 1 || !args.options.empty()) {
        return usage_error(ctx, "usage: hrt journal show <journal-id>");
    }
    std::uint64_t id = 0;
    if (!parse_positive_id(args, ctx, id)) {
        if (args.positionals.size() != 1) return usage_error(ctx, "usage: hrt journal show <journal-id>");
        return exit_code_for(ErrorCode::invalid_argument);
    }
    const auto session = open_vault_session(
        ctx.vault_path, all_drugs(),
        [&ctx](std::string_view prompt) { return read_password(std::cin, ctx.out, prompt); });
    if (!session.ok()) return report_error(ctx, session.error());
    for (const JournalEntry& entry : session.value().vault.journal) {
        if (entry.id == id) {
            ctx.out << entry.text;
            if (entry.text.empty() || entry.text.back() != '\n') ctx.out << '\n';
            return 0;
        }
    }
    return report_error(ctx, Error{ErrorCode::not_found, "journal entry not found"});
}

int cmd_journal_edit(const CliArgs& args, CliContext& ctx) {
    if (args.positionals.size() != 1 || !args.has_flag("text")) {
        return usage_error(ctx, "usage: hrt journal edit <journal-id> --text <text>");
    }
    std::uint64_t id = 0;
    if (!parse_positive_id(args, ctx, id)) return exit_code_for(ErrorCode::invalid_argument);
    const std::string& text = *args.find_value("text");
    const Status text_status = validate_journal_text(text);
    if (!text_status.ok()) return report_error(ctx, text_status.error());
    const auto session = open_vault_session(
        ctx.vault_path, all_drugs(),
        [&ctx](std::string_view prompt) { return read_password(std::cin, ctx.out, prompt); });
    if (!session.ok()) return report_error(ctx, session.error());
    Vault vault = session.value().vault;
    auto it = std::find_if(vault.journal.begin(), vault.journal.end(),
                           [&](const JournalEntry& entry) { return entry.id == id; });
    if (it == vault.journal.end()) {
        return report_error(ctx, Error{ErrorCode::not_found, "journal entry not found"});
    }
    it->text = text;
    VaultSession active = session.value();
    active.vault = std::move(vault);
    const Status saved = save_vault_session(active);
    if (!saved.ok()) return report_error(ctx, saved.error());
    ctx.out << "Updated journal entry " << id << ".\n";
    return 0;
}

int cmd_journal_remove(const CliArgs& args, CliContext& ctx) {
    if (args.positionals.size() != 1 || !args.options.empty()) {
        return usage_error(ctx, "usage: hrt journal remove <journal-id>");
    }
    std::uint64_t id = 0;
    if (!parse_positive_id(args, ctx, id)) {
        if (args.positionals.size() != 1) return usage_error(ctx, "usage: hrt journal remove <journal-id>");
        return exit_code_for(ErrorCode::invalid_argument);
    }
    const auto session = open_vault_session(
        ctx.vault_path, all_drugs(),
        [&ctx](std::string_view prompt) { return read_password(std::cin, ctx.out, prompt); });
    if (!session.ok()) return report_error(ctx, session.error());
    Vault vault = session.value().vault;
    const auto it = std::find_if(vault.journal.begin(), vault.journal.end(),
                                 [&](const JournalEntry& entry) { return entry.id == id; });
    if (it == vault.journal.end()) {
        return report_error(ctx, Error{ErrorCode::not_found, "journal entry not found"});
    }
    vault.journal.erase(it);
    VaultSession active = session.value();
    active.vault = std::move(vault);
    const Status saved = save_vault_session(active);
    if (!saved.ok()) return report_error(ctx, saved.error());
    ctx.out << "Removed journal entry " << id << ".\n";
    return 0;
}

int cmd_journal_search(const CliArgs& args, CliContext& ctx) {
    if (args.positionals.size() != 1 || !args.options.empty()) {
        return usage_error(ctx, "usage: hrt journal search <query>");
    }
    const std::string& query = args.positionals[0];
    if (query.empty()) {
        return report_error(ctx, Error{ErrorCode::invalid_argument,
                                       "search query must not be empty"});
    }
    const auto session = open_vault_session(
        ctx.vault_path, all_drugs(),
        [&ctx](std::string_view prompt) { return read_password(std::cin, ctx.out, prompt); });
    if (!session.ok()) return report_error(ctx, session.error());
    std::vector<JournalEntry> matches;
    for (const JournalEntry& entry : session.value().vault.journal) {
        if (contains_ascii_case_insensitive(entry.text, query)) matches.push_back(entry);
    }
    if (matches.empty()) {
        ctx.out << "No matching journal entries.\n";
        return 0;
    }
    print_journal_table(ctx.out, matches);
    return 0;
}

}  // namespace hrt::cli
