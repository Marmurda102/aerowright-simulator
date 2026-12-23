#pragma once
// Autosave and crash recovery. While there are unsaved changes, the design is
// copied every few minutes to saves\Backups as an .awproj
// with a small .json beside it (which file it came from, when). A clean exit,
// a save, or New / Open deletes the copy, so a copy found at start-up means
// the last run crashed or was killed: the app offers to restore it.

#include <filesystem>
#include <optional>
#include <string>

#include "app/Project.h"

namespace aw::autosave {

struct Info {
    std::filesystem::path originalFile;  // the .awproj being edited; empty if never saved
    std::string projectName;
    std::string savedAt;                 // local time, "2026-12-18 21:04"
};

// Writes `file` (an .awproj) and its .json beside it.
bool write(const std::filesystem::path& file, const Project& project, const Info& info, std::string& error);

// What the .json beside `file` says (empty fields if it's missing or damaged).
Info readInfo(const std::filesystem::path& file);

// The newest autosave*.awproj in `dir`, if any.
std::optional<std::filesystem::path> findNewest(const std::filesystem::path& dir);

// Deletes one autosave (and its .json), or all of them in `dir` except `keep`.
void remove(const std::filesystem::path& file);
void removeAll(const std::filesystem::path& dir, const std::filesystem::path& keep = {});

// Local time now as "YYYY-MM-DD HH:MM".
std::string nowText();

}  // namespace aw::autosave
