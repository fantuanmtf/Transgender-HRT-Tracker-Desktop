#include "commands/version.h"

#include <cstdio>
#include <string_view>

int main(int argc, char** argv) {
    if (argc >= 2 && std::string_view(argv[1]) == "version") {
        return cmd_version(argc - 2, argv + 2);
    }
    if (argc >= 2) {
        std::fprintf(stderr, "hrt: unknown command: %s\n", argv[1]);
    }
    std::fputs("Usage: hrt <command> [options]\n", stderr);
    return 2;
}
