#include "app/Autosave.h"

#include <ctime>
#include <system_error>
#include <vector>

#include <nlohmann/json.hpp>

#include "app/ProjectFile.h"
#include "platform/FileIO.h"

namespace aw::autosave {
namespace {

using nlohmann::json;

std::filesystem::path infoPath(const std::filesystem::path& file) {
    auto p = file;
    p.replace_extension(".json");
    return p;
}

std::string toUtf8(const std::filesystem::path& p) {
    const auto u8 = p.u8string();
    return {u8.begin(), u8.end()};
}

bool isAutosaveFile(const std::filesystem::path& p) {
    return hasProjectExtension(p) && toUtf8(p.stem()).rfind("autosave", 0) == 0;
}

}  // namespace

bool write(const std::filesystem::path& file, const Project& project, const Info& info, std::string& error) {
    if (!saveProjectFile(file, project, error)) return false;
    const json doc = {
        {"originalFile", toUtf8(info.originalFile)},
        {"projectName", info.projectName},
        {"savedAt", info.savedAt},
    };
    return fileio::writeFileAtomic(infoPath(file), doc.dump(2), error);
}

Info readInfo(const std::filesystem::path& file) {
    Info info;
    const auto text = fileio::readFile(infoPath(file), 64 * 1024);
    if (!text) return info;
    const json doc = json::parse(*text, nullptr, /*allow_exceptions=*/false);
    if (!doc.is_object()) return info;
    const auto str = [&](const char* key) {
        const auto it = doc.find(key);
        return it != doc.end() && it->is_string() ? it->get<std::string>() : std::string();
    };
    const std::string original = str("originalFile");
    info.originalFile = std::filesystem::path(std::u8string(original.begin(), original.end()));
    info.projectName = str("projectName");
    info.savedAt = str("savedAt");
    return info;
}

std::optional<std::filesystem::path> findNewest(const std::filesystem::path& dir) {
    std::optional<std::filesystem::path> newest;
    std::filesystem::file_time_type newestTime{};
    std::error_code ec;
    for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        if (!it->is_regular_file(ec) || !isAutosaveFile(it->path())) continue;
        const auto t = it->last_write_time(ec);
        if (ec) continue;
        if (!newest || t > newestTime) {
            newest = it->path();
            newestTime = t;
        }
    }
    return newest;
}

void remove(const std::filesystem::path& file) {
    if (file.empty()) return;
    std::error_code ec;
    std::filesystem::remove(file, ec);
    std::filesystem::remove(infoPath(file), ec);
}

void removeAll(const std::filesystem::path& dir, const std::filesystem::path& keep) {
    std::error_code ec;
    std::vector<std::filesystem::path> doomed;
    for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        const auto& p = it->path();
        if (isAutosaveFile(p) && (keep.empty() || p.filename() != keep.filename())) doomed.push_back(p);
    }
    for (const auto& p : doomed) autosave::remove(p);
}

std::string nowText() {
    const std::time_t now = std::time(nullptr);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    char text[32];
    std::strftime(text, sizeof(text), "%Y-%m-%d %H:%M", &local);
    return text;
}

}  // namespace aw::autosave
