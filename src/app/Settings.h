#pragma once
// App settings, kept in saves\Settings\settings.json (the window layout
// sits next to it in layout.ini). Nothing here belongs to a design: designs
// live in .awproj files.

#include <filesystem>
#include <string>
#include <vector>

#include "app/DisplayUnits.h"

namespace aw {

struct PanelVisibility {
    bool airframe = true;
    bool properties = true;
    bool viewport = true;
    bool graphs = true;
    bool span = false;  // these four open from the View menu
    bool results = false;
    bool plots = false;
    bool console = false;
};

inline constexpr std::size_t kMaxRecentFiles = 10;

struct Settings {
    bool lightTheme = true;
    DisplayUnits units;  // what speeds and heights are shown in
    PanelVisibility panels;
    std::vector<std::filesystem::path> recentFiles;  // newest first
    int autosaveMinutes = 2;                          // 0 turns autosave off
    bool showHomeAtStart = true;  // open on the home menu (Start, Tutorial, Help, Settings)
    bool tutorialSeen = false;    // the tutorial was offered once
};

// Defaults for anything missing; a damaged file gives all defaults.
Settings loadSettings(const std::filesystem::path& file);
bool saveSettings(const std::filesystem::path& file, const Settings& settings, std::string& error);

// Puts `file` at the top of the list (moving it if it's already there) and
// keeps at most kMaxRecentFiles.
void addRecentFile(Settings& settings, const std::filesystem::path& file);
void removeRecentFile(Settings& settings, const std::filesystem::path& file);

}  // namespace aw
