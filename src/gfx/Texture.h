#pragma once
#include <string>

namespace selene {

// An RGB(A) image texture loaded with stb_image. Row 0 of the file is the top (north) edge;
// it is flipped on load so texture coordinate v = 0 is the southern edge, matching the surface.
class Texture2D {
public:
    ~Texture2D();
    bool load(const std::string& path);   // false (and no texture) if the file is missing or unreadable
    void release();
    void bind(int unit) const;
    bool valid() const { return tex_ != 0; }
    int width() const { return w_; }
    int height() const { return h_; }

private:
    unsigned tex_ = 0;
    int w_ = 0, h_ = 0;
};

} // namespace selene
