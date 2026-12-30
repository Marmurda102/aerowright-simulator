#pragma once
// Saving and opening designs (.awproj). The file is a zip with a project.json inside, which holds
// every part and number exactly. It also has a version number, so old files keep opening.

#include <filesystem>
#include <string>
#include <string_view>

#include "app/Project.h"

namespace aw {

inline constexpr int kProjectFormatVersion = 2;  // 2: several parts
inline constexpr const char* kProjectExtension = ".awproj";

// The text in project.json, and back again. If something is wrong, `out` isn't touched and `error`
// says why.
std::string projectToJson(const Project& project);
bool projectFromJson(std::string_view text, Project& out, std::string& error);

bool saveProjectFile(const std::filesystem::path& path, const Project& project, std::string& error);
bool loadProjectFile(const std::filesystem::path& path, Project& out, std::string& error);

// True for "name.awproj" in any letter case.
bool hasProjectExtension(const std::filesystem::path& path);

}  // namespace aw
