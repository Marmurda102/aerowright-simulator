#pragma once
// Offscreen render target for the 3D viewport: draws with 4x multisampling,
// then resolves into a plain texture that ImGui shows as an image.

#include <glad/gl.h>

namespace aw {

class Framebuffer {
public:
    Framebuffer() = default;
    ~Framebuffer();
    Framebuffer(const Framebuffer&) = delete;
    Framebuffer& operator=(const Framebuffer&) = delete;

    // Recreates the buffers if the size changed. samples = 1 disables MSAA.
    void resize(int width, int height, int samples = 4);
    void bind() const;      // draw into the multisampled buffer
    void resolve() const;   // copy into the texture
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
