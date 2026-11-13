#pragma once
// A regular grid of elevation samples, as produced by tools/prepare_lola.py
// or tools/make_synthetic.py.
//
// File format (two files with the same base name):
//   name.hdr  plain text, one "key value" per line:
//             width <int>      samples along x (columns, the u direction)
//             height <int>     samples along y (rows, the v direction)
//             spacing_m <num>  ground distance between samples, in metres
//             (any other keys, e.g. source or center_lat, are kept as metadata)
//   name.raw  width * height little-endian float32 heights in metres,
//             row by row, row 0 = southern edge (smallest y).

#include <map>
#include <string>
#include <vector>

namespace selene {

struct HeightGrid {
    int width = 0;
    int height = 0;
    double spacing = 1.0;               // metres between samples
    std::vector<float> z;               // metres, size width * height
    std::map<std::string, std::string> meta;

    float at(int x, int y) const { return z[size_t(y) * width + x]; }
    double extentX() const { return spacing * (width - 1); }   // metres
    double extentY() const { return spacing * (height - 1); }
    void range(float& lo, float& hi) const;

    // Load from "<base>.hdr" + "<base>.raw". Throws std::runtime_error on failure.
    static HeightGrid load(const std::string& basePath);
};

} // namespace selene
