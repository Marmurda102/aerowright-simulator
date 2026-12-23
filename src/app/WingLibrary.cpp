#include "app/WingLibrary.h"

#include <algorithm>
#include <system_error>

#include "app/ProjectFile.h"
#include "platform/FileIO.h"

namespace aw {
namespace {

constexpr const char* kExtension = ".awwing";
constexpr std::size_t kMaxWingBytes = 4u * 1024u * 1024u;

// A file name made only of plain letters, digits, spaces, '-' and '_'.
std::string fileStem(const std::string& name) {
    std::string out;
    for (char c : name) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ' || c == '-' || c == '_';
        if (ok) out += c;
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    while (!out.empty() && out.front() == ' ') out.erase(out.begin());
    if (out.size() > 60) out.resize(60);
    return out.empty() ? "Wing" : out;
}

}  // namespace

std::vector<SavedWing> listSavedWings(const std::filesystem::path& folder) {
    std::vector<SavedWing> wings;
    std::error_code ec;
    if (!std::filesystem::is_directory(folder, ec)) return wings;
    for (const auto& entry : std::filesystem::directory_iterator(folder, ec)) {
        if (!entry.is_regular_file(ec) || entry.path().extension() != kExtension) continue;
        Part part;
        std::string error;
        if (loadWing(entry.path(), part, error)) wings.push_back({part.name, entry.path()});
    }
    std::sort(wings.begin(), wings.end(), [](const SavedWing& a, const SavedWing& b) { return a.name < b.name; });
    return wings;
}

std::filesystem::path saveWing(const std::filesystem::path& folder, const Part& wing, std::string& error) {
    if (wing.isBody()) {
        error = "only wings, tails and fins can be saved to My wings";
        return {};
    }
    std::error_code ec;
    std::filesystem::create_directories(folder, ec);
    const std::string stem = fileStem(wing.name);
    std::filesystem::path file = folder / (stem + kExtension);
    for (int n = 2; std::filesystem::exists(file, ec) && n < 1000; ++n) file = folder / (stem + " " + std::to_string(n) + kExtension);
    Project holder;
    holder.name = wing.name;
    holder.kind = DesignKind::Airfoil;
    Part copy = wing;
    copy.position = glm::dvec3(0.0);
    holder.parts = {copy};
    if (!fileio::writeFileAtomic(file, projectToJson(holder), error)) return {};
    return file;
}

bool loadWing(const std::filesystem::path& file, Part& out, std::string& error) {
    const auto text = fileio::readFile(file, kMaxWingBytes);
    if (!text) {
        error = "the file could not be read";
        return false;
    }
    Project holder;
    if (!projectFromJson(*text, holder, error)) return false;
    if (holder.parts.empty() || holder.parts.front().isBody()) {
        error = "the file has no wing in it";
        return false;
    }
    out = holder.parts.front();
    return true;
}

Project designForWing(const Part& wing, const TestConditions& conditions) {
    Project p;
    p.name = wing.name;
    p.kind = DesignKind::Airfoil;
    Part copy = wing;
    copy.position = glm::dvec3(0.0);
    p.parts = {copy};
    p.conditions = conditions;
    return p;
}

}  // namespace aw
