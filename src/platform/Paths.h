#pragma once
// Where the app keeps its files: all in its own folder.
// - Next to the .exe: the shaders. They come with the zip.
// - saves\ next to the .exe: everything the user makes. It isn't in the zip, so a new version
//   never touches it.
// If that folder can't be written to, such as in Program Files, Documents\Aerowright is used
// instead.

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

// appDir\saves if it can be written to, otherwise `fallback`. Makes the folder too.
std::filesystem::path chooseSavesDir(const std::filesystem::path& appDir, const std::filesystem::path& fallback);

// A path as text, for the screen and messages.
std::string toUtf8(const std::filesystem::path& path);

}  // namespace aw::paths
