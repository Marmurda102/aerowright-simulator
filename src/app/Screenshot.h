#pragma once

#include <filesystem>

namespace aw {

// Reads the currently bound read framebuffer (bottom-left origin) and writes a
// PNG with the top row first. Returns false if the file couldn't be written.
bool saveFramebufferPng(const std::filesystem::path& file, int width, int height);

// saves\Screenshots\Aerowright_YYYYMMDD_HHMMSS.png
std::filesystem::path newScreenshotPath();

}  // namespace aw
