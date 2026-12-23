#pragma once
// Where Aerowright reads and writes files: all of it in the app's own folder.
// - Next to the .exe: shaders that ship in the zip (read only).
// - saves\ next to the .exe: everything the user makes, in Designs, Wings,
//   Exports, Screenshots, Settings and Backups. It is not in the zip, so
//   unzipping a new version over an old one never touches it.
// Where the app's folder can't be written to (Program Files, a locked USB
// stick), the same folders go in Documents\Aerowright instead.

#include <filesystem>
#include <string>

namespace aw::paths {

std::filesystem::path executableDir();
std::filesystem::path savesDir();        // the saves folder, created if missing
std::filesystem::path settingsDir();     // saves\Settings, created if missing
std::filesystem::path autosaveDir();     // saves\Backups, created if missing
std::filesystem::path designsDir();      // saves\Designs, created if missing
std::filesystem::path wingsDir();        // saves\Wings, created if missing
std::filesystem::path exportsDir();      // saves\Exports, created if missing
std::filesystem::path screenshotsDir();  // saves\Screenshots, created if missing

// appDir\saves if files can be written there, else `fallback`. Creates the one it picks.
std::filesystem::path chooseSavesDir(const std::filesystem::path& appDir, const std::filesystem::path& fallback);

// UTF-8 text for a path (for ImGui and log messages).
std::string toUtf8(const std::filesystem::path& path);

}  // namespace aw::paths
