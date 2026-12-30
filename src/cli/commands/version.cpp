#include "commands/version.h"

#include "hrt/version.h"

#include <cstdio>

int cmd_version(int argc, char** argv) {
    (void)argv;
    if (argc != 0) {
        std::fputs("Usage: hrt version\n", stderr);
        return 2;
    }
    std::printf("hrt %.*s\n", static_cast<int>(hrt::version_string().size()),
                hrt::version_string().data());
    return 0;
}
