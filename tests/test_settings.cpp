// settings.json: round trip, damaged files, and the recent files list.

#include <filesystem>
#include <fstream>
#include <random>

#include <catch2/catch_test_macros.hpp>

#include "app/Settings.h"
#include "platform/Paths.h"

using namespace aw;
namespace fs = std::filesystem;

namespace {

struct TempDir {
    fs::path path;
    TempDir() {
        std::random_device rd;
        path = fs::temp_directory_path() / ("aerowright_settings_" + std::to_string(rd()) + std::to_string(rd()));
        fs::create_directories(path);
    }
    ~TempDir() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

}  // namespace

TEST_CASE("settings round trip", "[settings]") {
    TempDir dir;
    const fs::path file = dir.path / "settings.json";
    Settings s;
    s.lightTheme = false;
    s.units = {SpeedUnit::Knots, HeightUnit::Feet};
    s.panels.graphs = false;
    s.panels.console = true;
    s.autosaveMinutes = 5;
    s.showHomeAtStart = false;
    s.tutorialSeen = true;
    addRecentFile(s, fs::path(u8"C:/Designs/\u00e9t\u00e9.awproj"));
    addRecentFile(s, "C:/Designs/b.awproj");

    std::string error;
    REQUIRE(saveSettings(file, s, error));
    const Settings loaded = loadSettings(file);
    REQUIRE_FALSE(loaded.lightTheme);  // a dark theme someone picked stays
    REQUIRE(loaded.units.speed == SpeedUnit::Knots);
    REQUIRE(loaded.units.height == HeightUnit::Feet);
    REQUIRE_FALSE(loaded.panels.graphs);
    REQUIRE(loaded.panels.console);
    REQUIRE(loaded.panels.viewport);
    REQUIRE(loaded.autosaveMinutes == 5);
    REQUIRE_FALSE(loaded.showHomeAtStart);
    REQUIRE(loaded.tutorialSeen);
    REQUIRE(loaded.recentFiles == s.recentFiles);  // same order, newest first
}

TEST_CASE("missing or damaged settings give the defaults", "[settings]") {
    TempDir dir;
    const Settings missing = loadSettings(dir.path / "nope.json");
    REQUIRE(missing.lightTheme);
    REQUIRE(missing.units.speed == SpeedUnit::MetresPerSecond);
    REQUIRE(missing.units.height == HeightUnit::Metres);
    REQUIRE(missing.recentFiles.empty());
    REQUIRE(missing.autosaveMinutes == 2);
    REQUIRE(missing.showHomeAtStart);  // new users see the home menu
    REQUIRE_FALSE(missing.tutorialSeen);

    const fs::path file = dir.path / "settings.json";
    std::ofstream(file) << "{ this is not json";
    const Settings damaged = loadSettings(file);
    REQUIRE(damaged.lightTheme);
    REQUIRE(damaged.panels.graphs);

    std::ofstream(file, std::ios::trunc) << R"({"settingsVersion": 4, "theme": 7, "autosaveMinutes": "soon", "panels": {"span": true}})";
    const Settings partly = loadSettings(file);
    REQUIRE(partly.lightTheme);
    REQUIRE(partly.autosaveMinutes == 2);
    REQUIRE(partly.panels.span);

    // Before the light theme was the default, "dark" was saved without anyone picking it.
    std::ofstream(file, std::ios::trunc) << R"({"settingsVersion": 1, "theme": "dark"})";
    REQUIRE(loadSettings(file).lightTheme);
    std::ofstream(file, std::ios::trunc) << R"({"settingsVersion": 2, "theme": "dark"})";
    REQUIRE_FALSE(loadSettings(file).lightTheme);

    // Panels shown or hidden before the wind tunnel layout don't carry over to it.
    std::ofstream(file, std::ios::trunc) << R"({"settingsVersion": 3, "panels": {"console": true, "viewport": false}})";
    REQUIRE_FALSE(loadSettings(file).panels.console);
    REQUIRE(loadSettings(file).panels.viewport);
}

TEST_CASE("recent files: newest first, no repeats, at most ten", "[settings]") {
    Settings s;
    for (int i = 0; i < 15; ++i) addRecentFile(s, "C:/d/file" + std::to_string(i) + ".awproj");
    REQUIRE(s.recentFiles.size() == kMaxRecentFiles);
    REQUIRE(s.recentFiles.front() == fs::path("C:/d/file14.awproj"));

    addRecentFile(s, "C:/d/file10.awproj");  // already there: moves to the top
    REQUIRE(s.recentFiles.size() == kMaxRecentFiles);
    REQUIRE(s.recentFiles.front() == fs::path("C:/d/file10.awproj"));
    REQUIRE(s.recentFiles[1] == fs::path("C:/d/file14.awproj"));

#ifdef _WIN32
    addRecentFile(s, "c:/D/FILE12.AWPROJ");  // same file on Windows, different letter case
    REQUIRE(s.recentFiles.size() == kMaxRecentFiles);
    REQUIRE(s.recentFiles.front() == fs::path("c:/D/FILE12.AWPROJ"));
#endif

    removeRecentFile(s, "C:/d/file10.awproj");
    REQUIRE(s.recentFiles.size() == kMaxRecentFiles - 1);
}

TEST_CASE("saves go beside the app, or to the fallback when its folder is locked", "[paths]") {
    TempDir dir;
    const fs::path app = dir.path / "app", other = dir.path / "Documents" / "Aerowright";
    fs::create_directories(app);
    REQUIRE(paths::chooseSavesDir(app, other) == app / "saves");
    REQUIRE(fs::is_directory(app / "saves"));
    REQUIRE(fs::is_empty(app / "saves"));  // the write check leaves nothing behind
    REQUIRE_FALSE(fs::exists(other));

    // What's already saved is left alone.
    std::ofstream(app / "saves" / "wing.awwing") << "mine";
    REQUIRE(paths::chooseSavesDir(app, other) == app / "saves");
    REQUIRE(fs::file_size(app / "saves" / "wing.awwing") == 4);

    // No saves folder can be made here (a file has its name), as in a locked folder.
    const fs::path locked = dir.path / "locked";
    fs::create_directories(locked);
    std::ofstream(locked / "saves") << "in the way";
    REQUIRE(paths::chooseSavesDir(locked, other) == other);
    REQUIRE(fs::is_directory(other));
}
