#include "terrain/HeightGrid.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace selene {

void HeightGrid::range(float& lo, float& hi) const {
    lo = hi = z.empty() ? 0.0f : z[0];
    for (float v : z) { lo = std::min(lo, v); hi = std::max(hi, v); }
}

HeightGrid HeightGrid::load(const std::string& basePath) {
    HeightGrid g;
    std::ifstream hdr(basePath + ".hdr");
    if (!hdr) throw std::runtime_error("cannot open " + basePath + ".hdr");
    std::string line;
    while (std::getline(hdr, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream ss(line);
        std::string key, value;
        ss >> key;
        std::getline(ss >> std::ws, value);
        g.meta[key] = value;
    }
    try {
        g.width = std::stoi(g.meta.at("width"));
        g.height = std::stoi(g.meta.at("height"));
        g.spacing = std::stod(g.meta.at("spacing_m"));
    } catch (const std::exception&) {
        throw std::runtime_error(basePath + ".hdr must define width, height and spacing_m");
    }
    if (g.width < 4 || g.height < 4) throw std::runtime_error("grid must be at least 4 x 4");

    std::ifstream raw(basePath + ".raw", std::ios::binary);
    if (!raw) throw std::runtime_error("cannot open " + basePath + ".raw");
    g.z.resize(size_t(g.width) * g.height);
    raw.read(reinterpret_cast<char*>(g.z.data()), std::streamsize(g.z.size() * sizeof(float)));
    if (raw.gcount() != std::streamsize(g.z.size() * sizeof(float)))
        throw std::runtime_error(basePath + ".raw is smaller than width * height floats");

    for (float v : g.z)
        if (!std::isfinite(v)) throw std::runtime_error(basePath + ".raw contains NaN/inf; fill gaps first");
    return g;
}

} // namespace selene
