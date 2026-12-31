#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "hrt/base/result.h"
#include "hrt/base/time.h"

namespace hrt {

inline constexpr std::size_t kMaxJournalTextBytes = 16384;

struct JournalEntry {
    std::uint64_t id{0};
    Instant at{};
    std::string text;
    bool operator==(const JournalEntry&) const = default;
};

namespace journal_detail {

inline bool valid_utf8(std::string_view text) noexcept {
    const auto* bytes = reinterpret_cast<const unsigned char*>(text.data());
    const std::size_t size = text.size();
    std::size_t i = 0;
    while (i < size) {
        const unsigned char lead = bytes[i];
        if (lead <= 0x7F) {
            ++i;
            continue;
        }
        std::size_t extra = 0;
        std::uint32_t code = 0;
        if (lead >= 0xC2 && lead <= 0xDF) {
            extra = 1;
            code = lead & 0x1FU;
        } else if (lead >= 0xE0 && lead <= 0xEF) {
            extra = 2;
            code = lead & 0x0FU;
        } else if (lead >= 0xF0 && lead <= 0xF4) {
            extra = 3;
            code = lead & 0x07U;
        } else {
            return false;
        }
        if (i + extra >= size) return false;
        for (std::size_t k = 1; k <= extra; ++k) {
            const unsigned char cont = bytes[i + k];
            if ((cont & 0xC0U) != 0x80U) return false;
            code = (code << 6U) | (cont & 0x3FU);
        }
        if (extra == 2 && (code < 0x800U || (code >= 0xD800U && code <= 0xDFFFU))) {
            return false;
        }
        if (extra == 3 && (code < 0x10000U || code > 0x10FFFFU)) return false;
        i += extra + 1;
    }
    return true;
}

}  // namespace journal_detail

inline Status validate_journal_text(std::string_view text) {
    if (text.empty()) {
        return Status::err(ErrorCode::invalid_argument, "journal text must not be empty");
    }
    if (text.size() > kMaxJournalTextBytes) {
        return Status::err(ErrorCode::invalid_argument, "journal text exceeds 16384 bytes");
    }
    for (char ch : text) {
        if (ch == '\0') {
            return Status::err(ErrorCode::invalid_argument, "journal text must not contain NUL");
        }
    }
    if (!journal_detail::valid_utf8(text)) {
        return Status::err(ErrorCode::invalid_argument, "journal text must be valid UTF-8");
    }
    return Status::ok(std::monostate{});
}

inline Status validate_journal_entry(const JournalEntry& entry) {
    if (entry.id == 0) {
        return Status::err(ErrorCode::invalid_argument, "journal id must be at least 1");
    }
    if (entry.at.seconds < kMinInstantSeconds || entry.at.seconds > kMaxInstantSeconds) {
        return Status::err(ErrorCode::out_of_range, "journal time is outside the supported range");
    }
    return validate_journal_text(entry.text);
}

}  // namespace hrt
