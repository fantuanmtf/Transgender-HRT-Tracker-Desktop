#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "hrt/app/external_backend.h"
#include "hrt/base/result.h"

namespace hrt {
namespace gpg_detail {

inline bool is_keyid(std::string_view value) {
    if (value.size() != 16) return false;
    for (char c : value) {
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) {
            return false;
        }
    }
    return true;
}

inline std::string upper_keyid(std::string_view value) {
    std::string out(value);
    for (char& c : out) {
        if (c >= 'a' && c <= 'f') c = static_cast<char>(c - 'a' + 'A');
    }
    return out;
}

inline Result<std::vector<std::string>> recipient_keyids(const std::string& program,
                                                         const std::string& fingerprint) {
    const auto listing = run_process(program, {"--batch", "--with-colons", "--list-keys", fingerprint}, {});
    if (!listing.ok()) return Result<std::vector<std::string>>::err(listing.error().code, listing.error().message);
    if (listing.value().exit_code != 0) {
        return Result<std::vector<std::string>>::err(ErrorCode::corrupt_data,
                                                     "GnuPG recipient key is unavailable");
    }
    std::vector<std::string> keyids;
    std::size_t start = 0;
    const std::string& text = listing.value().out;
    while (start < text.size()) {
        const std::size_t end = text.find('\n', start);
        const std::string_view line =
            std::string_view(text).substr(start, end == std::string::npos ? std::string::npos : end - start);
        if (line.rfind("pub:", 0) == 0 || line.rfind("sub:", 0) == 0) {
            std::size_t fields = 0;
            std::size_t field_start = 0;
            for (std::size_t i = 0; i <= line.size(); ++i) {
                if (i == line.size() || line[i] == ':') {
                    if (fields == 4) {
                        const std::string_view value = line.substr(field_start, i - field_start);
                        if (is_keyid(value)) keyids.push_back(upper_keyid(value));
                        break;
                    }
                    ++fields;
                    field_start = i + 1;
                }
            }
        }
        if (end == std::string::npos) break;
        start = end + 1;
    }
    return Result<std::vector<std::string>>::ok(std::move(keyids));
}

inline Result<std::vector<std::string>> cipher_recipient_keyids(
    const std::string& program, const std::filesystem::path& cipher) {
    const auto packets = run_process(program, {"--batch", "--list-packets", cipher.string()}, {});
    if (!packets.ok()) return Result<std::vector<std::string>>::err(packets.error().code, packets.error().message);
    if (packets.value().exit_code != 0) {
        return Result<std::vector<std::string>>::err(ErrorCode::corrupt_data,
                                                     "GnuPG ciphertext packet listing failed");
    }
    std::vector<std::string> keyids;
    const std::string& out = packets.value().out;
    std::size_t pos = 0;
    while ((pos = out.find("keyid ", pos)) != std::string::npos) {
        pos += 6;
        if (pos + 16 <= out.size()) {
            const std::string_view candidate = std::string_view(out).substr(pos, 16);
            if (is_keyid(candidate)) keyids.push_back(upper_keyid(candidate));
        }
    }
    if (keyids.empty()) {
        return Result<std::vector<std::string>>::err(ErrorCode::corrupt_data,
                                                     "GnuPG ciphertext has no recipient");
    }
    return Result<std::vector<std::string>>::ok(std::move(keyids));
}

}  // namespace gpg_detail
}  // namespace hrt
