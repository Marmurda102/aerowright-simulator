#pragma once
// .awproj project files: a zip holding project.json, which stores every part
// and measurement at full 64-bit precision plus a format version, so files
// from older versions keep opening. Imported models and saved results will
// go in the same zip later.

#include <filesystem>
#include <string>
#include <string_view>

#include "app/Project.h"

namespace aw {

inline constexpr int kProjectFormatVersion = 2;  // 2: several parts
inline constexpr const char* kProjectExtension = ".awproj";

// project.json text, and back. fromJson leaves `out` untouched on failure and
// says why in `error` (plain words, shown to the user).
std::string projectToJson(const Project& project);
bool projectFromJson(std::string_view text, Project& out, std::string& error);

bool saveProjectFile(const std::filesystem::path& path, const Project& project, std::string& error);
bool loadProjectFile(const std::filesystem::path& path, Project& out, std::string& error);

// True for "name.awproj" in any letter case.
bool hasProjectExtension(const std::filesystem::path& path);

}  // namespace aw
