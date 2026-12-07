// Project Selene - Lunar Site Modeler
// CPSC 589 term project. Tier 1: real lunar terrain as an editable bicubic B-spline surface.
//
// Usage:  selene [path/to/dataset_base]     e.g.  selene data/shackleton
//         (no argument: data/shackleton if prepared, otherwise data/synthetic_shackleton)

#include "app/App.h"

#include <cstdio>
#include <exception>
#include <filesystem>
#include <string>

#ifndef SELENE_ROOT
#define SELENE_ROOT "."
#endif

// Shaders and data are looked up next to the program first (a shared copy: selene.exe beside
// shaders/ and data/), then in the project folder the program was built from.
static std::string findRoot() {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (fs::exists(fs::current_path(ec) / "shaders", ec)) return fs::current_path(ec).string();
    return SELENE_ROOT;
}

int main(int argc, char** argv) {
    try {
        selene::App app(findRoot());
        app.run(argc > 1 ? argv[1] : "");
    } catch (const std::exception& e) {
        std::fprintf(stderr, "Selene error: %s\n", e.what());
        return 1;
    }
    return 0;
}
