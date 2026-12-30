#include "app/Screenshot.h"

#include <cstdio>
#include <ctime>
#include <vector>

#include <glad/gl.h>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WINDOWS_UTF8
#include <stb_image_write.h>

#include "platform/Paths.h"

namespace aw {

bool saveFramebufferPng(const std::filesystem::path& file, int width, int height) {
    if (width <= 0 || height <= 0) return false;
    std::vector<unsigned char> pixels(static_cast<std::size_t>(width) * height * 4);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    for (auto i = 3u; i < pixels.size(); i += 4) pixels[i] = 255;  // not see-through
    stbi_flip_vertically_on_write(1);
    const std::string utf8 = paths::toUtf8(file);
    return stbi_write_png(utf8.c_str(), width, height, 4, pixels.data(), width * 4) != 0;
}

std::filesystem::path newScreenshotPath() {
    const std::time_t now = std::time(nullptr);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    char name[64];
    std::strftime(name, sizeof(name), "Aerowright_%Y%m%d_%H%M%S.png", &local);
    return paths::screenshotsDir() / name;
}

}  // namespace aw
