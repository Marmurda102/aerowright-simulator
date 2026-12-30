#pragma once
// Draws the 3D view into a picture with smooth edges, which the app then shows in its panel.

#include <glad/gl.h>

namespace aw {

class Framebuffer {
public:
    Framebuffer() = default;
    ~Framebuffer();
    Framebuffer(const Framebuffer&) = delete;
    Framebuffer& operator=(const Framebuffer&) = delete;

    // Makes it again if the size changed. samples = 1 means no smoothing.
    void resize(int width, int height, int samples = 4);
    void bind() const;      // draw into it
    void resolve() const;   // smooth it and copy it into the picture
    static void unbind();

    [[nodiscard]] GLuint texture() const { return resolveTexture_; }
    [[nodiscard]] GLuint resolvedFramebuffer() const { return resolveFbo_; }
    [[nodiscard]] int width() const { return width_; }
    [[nodiscard]] int height() const { return height_; }

private:
    void destroy();
    GLuint msaaFbo_ = 0, msaaColor_ = 0, msaaDepth_ = 0;
    GLuint resolveFbo_ = 0, resolveTexture_ = 0, resolveDepth_ = 0;
    int width_ = 0, height_ = 0, samples_ = 0;
};

}  // namespace aw
