#include <iostream>

#include "dispatch.h"

int main(int argc, char** argv) {
    try {
        return hrt::cli::run(argc, argv);
    } catch (...) {
        std::cerr << "hrt: error: internal error\n";
        return 5;
    }
}
