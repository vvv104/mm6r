// mm6tool: command-line utilities for the original game data.

#include "mm6r/tools/mm6tool.h"

#include <cstdio>
#include <exception>
#include <iostream>
#include <string_view>
#include <vector>

int main(int argc, char** argv) {
    try {
        const std::vector<std::string_view> args(argv + 1, argv + argc);
        return mm6r::tools::run(args, std::cout, std::cerr);
    } catch (const std::exception& error) {
        std::fputs("fatal: ", stderr);
        std::fputs(error.what(), stderr);
        std::fputs("\n", stderr);
    } catch (...) {
        std::fputs("fatal: unknown error\n", stderr);
    }
    return mm6r::tools::kExitFailure;
}
