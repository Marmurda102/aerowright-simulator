#include "app/Settings.h"

#include <algorithm>
#include <cwctype>

#include <nlohmann/json.hpp>

#include "platform/FileIO.h"

namespace aw {
namespace {

using nlohmann::json;

constexpr int kSettingsVersion = 4;  // goes up when the normal theme or layout changes

std::string toUtf8(const std::filesystem::path& p) {
    const auto u8 = p.u8string();
    return {u8.begin(), u8.end()};
}
std::filesystem::path fromUtf8(const std::string& s) {
    return std::filesystem::path(std::u8string(s.begin(), s.end()));
}

// Windows paths ignore letter case, so C:\A.awproj and c:\a.AWPROJ are one file.
bool samePath(const std::filesystem::path& a, const std::filesystem::path& b) {
    auto key = [](const std::filesystem::path& p) {
        std::wstring s = p.lexically_normal().wstring();
#ifdef _WIN32
        for (auto& ch : s) ch = static_cast<wchar_t>(std::towlower(ch));
#endif
        return s;
    };
    return key(a) == key(b);
}

template <typename T>
void read(const json& obj, const char* key, T& out) {
    const auto it = obj.find(key);
    if (it == obj.end()) return;
    try {
        out = it->get<T>();
    } catch (const json::exception&) {
        // wrong type: keep the default
    }
}

}  // namespace

Settings loadSettings(const std::filesystem::path& file) {
    Settings s;
    const auto text = fileio::readFile(file, 1024 * 1024);
    if (!text) return s;
    const json doc = json::parse(*text, nullptr, /*allow_exceptions=*/false);
    if (!doc.is_object()) return s;

    // Version 1 always saved "dark", even if nobody had picked it. Those start in the light theme
    // once.
    int version = 1;
    read(doc, "settingsVersion", version);
    std::string theme = "light";
    if (version >= 2) read(doc, "theme", theme);
    s.lightTheme = theme != "dark";
    std::string speed, height;
    read(doc, "speedUnit", speed);
    read(doc, "heightUnit", height);
    parseSpeedUnit(speed, s.units.speed);  // unknown: keeps the default
    parseHeightUnit(height, s.units.height);
    read(doc, "autosaveMinutes", s.autosaveMinutes);
    s.autosaveMinutes = std::clamp(s.autosaveMinutes, 0, 60);
    read(doc, "showHomeAtStart", s.showHomeAtStart);
    read(doc, "tutorialSeen", s.tutorialSeen);

    if (const auto it = doc.find("panels"); version >= 4 && it != doc.end() && it->is_object()) {
        read(*it, "airframe", s.panels.airframe);
        read(*it, "properties", s.panels.properties);
        read(*it, "viewport", s.panels.viewport);
        read(*it, "graphs", s.panels.graphs);
        read(*it, "balance", s.panels.balance);
        read(*it, "envelope", s.panels.envelope);
        read(*it, "structure", s.panels.structure);
        read(*it, "span", s.panels.span);
        read(*it, "results", s.panels.results);
        read(*it, "plots", s.panels.plots);
        read(*it, "console", s.panels.console);
    }
    if (const auto it = doc.find("recentFiles"); it != doc.end() && it->is_array()) {
        for (auto entry = it->rbegin(); entry != it->rend(); ++entry) {  // oldest first, so the newest ends on top
            if (entry->is_string()) addRecentFile(s, fromUtf8(entry->get<std::string>()));
        }
    }
    return s;
}

bool saveSettings(const std::filesystem::path& file, const Settings& s, std::string& error) {
    json recent = json::array();
    for (const auto& p : s.recentFiles) recent.push_back(toUtf8(p));
    const json doc = {
        {"settingsVersion", kSettingsVersion},
        {"theme", s.lightTheme ? "light" : "dark"},
        {"speedUnit", s.units.speedName()},
        {"heightUnit", s.units.heightName()},
        {"autosaveMinutes", s.autosaveMinutes},
        {"showHomeAtStart", s.showHomeAtStart},
        {"tutorialSeen", s.tutorialSeen},
        {"panels",
         {{"airframe", s.panels.airframe},
          {"properties", s.panels.properties},
          {"viewport", s.panels.viewport},
          {"graphs", s.panels.graphs},
          {"balance", s.panels.balance},
          {"envelope", s.panels.envelope},
          {"structure", s.panels.structure},
          {"span", s.panels.span},
          {"results", s.panels.results},
          {"plots", s.panels.plots},
          {"console", s.panels.console}}},
        {"recentFiles", recent},
    };
    return fileio::writeFileAtomic(file, doc.dump(2), error);
}

void addRecentFile(Settings& settings, const std::filesystem::path& file) {
    if (file.empty()) return;
    removeRecentFile(settings, file);
    settings.recentFiles.insert(settings.recentFiles.begin(), file);
    if (settings.recentFiles.size() > kMaxRecentFiles) settings.recentFiles.resize(kMaxRecentFiles);
}

void removeRecentFile(Settings& settings, const std::filesystem::path& file) {
    auto& list = settings.recentFiles;
    list.erase(std::remove_if(list.begin(), list.end(), [&](const auto& p) { return samePath(p, file); }), list.end());
}

}  // namespace aw
