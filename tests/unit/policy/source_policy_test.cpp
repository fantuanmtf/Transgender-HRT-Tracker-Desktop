#include <cctype>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "support/test.h"

namespace {

bool contains_token(const std::string& line, const std::string& token) {
    std::size_t pos = 0;
    while ((pos = line.find(token, pos)) != std::string::npos) {
        const bool left_ok = pos == 0 || !(std::isalnum(static_cast<unsigned char>(line[pos - 1])) || line[pos - 1] == '_');
        const std::size_t end = pos + token.size();
        const bool right_ok = end >= line.size() || !(std::isalnum(static_cast<unsigned char>(line[end])) || line[end] == '_');
        if (left_ok && right_ok) return true;
        pos = end;
    }
    return false;
}

}  // namespace

TEST(source_policy_enforces_numeric_isolation_and_offline_runtime) {
    const std::filesystem::path root = HRT_SOURCE_DIR;
    const std::filesystem::path infer_dir = root / "include" / "hrt" / "infer";
    const char* forbidden_network[] = {"curl", "wget", "socket", "getaddrinfo", "http"};
    for (const char* dir_name : {"include", "src"}) {
        const std::filesystem::path base = root / dir_name;
        for (const auto& entry : std::filesystem::recursive_directory_iterator(base)) {
            if (!entry.is_regular_file()) continue;
            const auto ext = entry.path().extension().string();
            if (ext != ".h" && ext != ".cpp") continue;
            const bool is_infer = entry.path().string().find(infer_dir.string()) == 0;
            std::ifstream stream(entry.path());
            std::string line;
            int line_no = 0;
            while (std::getline(stream, line)) {
                ++line_no;
                if (contains_token(line, "float")) {
                    EXPECT_TRUE(false && "float keyword is forbidden in source");
                    break;
                }
                if (contains_token(line, "double") && !is_infer) {
                    EXPECT_TRUE(false && "double keyword is only allowed under include/hrt/infer");
                    break;
                }
                for (const char* token : forbidden_network) {
                    if (contains_token(line, token)) {
                        EXPECT_TRUE(false && "network token found in offline runtime source");
                        break;
                    }
                }
                (void)line_no;
            }
        }
    }
}
