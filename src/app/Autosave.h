#pragma once
// Autosave. While there are unsaved changes, a copy of the design is saved in saves\Backups every
// few minutes, with a small .json file that says where it came from.
// Saving or closing normally deletes the copy. So if there is one when the app starts, the last
// run crashed, and the app offers to bring the work back.

#include <filesystem>
#include <optional>
#include <string>

#include "app/Project.h"

namespace aw::autosave {

struct Info {
    std::filesystem::path originalFile;  // the design's own file; empty if it was never saved
    std::string projectName;
    std::string savedAt;                 // local time, "2026-12-18 21:04"
};

// Writes `file` (an .awproj) and its .json beside it.
bool write(const std::filesystem::path& file, const Project& project, const Info& info, std::string& error);

// What the .json next to `file` says. Empty if it is missing or damaged.
Info readInfo(const std::filesystem::path& file);

// The newest autosave*.awproj in `dir`, if any.
std::optional<std::filesystem::path> findNewest(const std::filesystem::path& dir);

// Deletes one autosave (and its .json), or all of them in `dir` except `keep`.
void remove(const std::filesystem::path& file);
void removeAll(const std::filesystem::path& dir, const std::filesystem::path& keep = {});

// Local time now as "YYYY-MM-DD HH:MM".
std::string nowText();

}  // namespace aw::autosave
