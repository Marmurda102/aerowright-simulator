#pragma once

#include <filesystem>

namespace aw {

// Saves what was just drawn as a PNG. False if the file can't be written.
bool saveFramebufferPng(const std::filesystem::path& file, int width, int height);

// saves\Screenshots\Aerowright_YYYYMMDD_HHMMSS.png
std::filesystem::path newScreenshotPath();

}  // namespace aw
