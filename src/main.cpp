// Project Selene - Lunar Site Modeler
// CPSC 589 term project. Tier 1: real lunar terrain as an editable bicubic B-spline surface.
//
// Usage:  selene [path/to/dataset_base]     e.g.  selene data/shackleton
//         (no argument: data/shackleton if prepared, otherwise data/synthetic_shackleton)

#include "app/App.h"

#include <cstdio>
#include <exception>

#ifndef SELENE_ROOT
#define SELENE_ROOT "."
#endif

int main(int argc, char** argv) {
    try {
        selene::App app(SELENE_ROOT);
        app.run(argc > 1 ? argv[1] : "");
    } catch (const std::exception& e) {
        std::fprintf(stderr, "Selene error: %s\n", e.what());
        return 1;
    }
    return 0;
}
