#pragma once
// The standard Windows Open and Save windows for .awproj project files.
// Both block until the user picks a file or cancels (nothing chosen = empty).
// COM must be started on the calling thread (App does this at start-up).

#include <filesystem>
#include <optional>
#include <string>

struct GLFWwindow;

namespace aw::dialogs {

// The window starts in startFolder every time, so files stay together unless the
// user picks another place. A startFolder that doesn't exist is skipped.
std::optional<std::filesystem::path> openProject(GLFWwindow* owner, const std::filesystem::path& startFolder);
std::optional<std::filesystem::path> saveProject(GLFWwindow* owner, const std::filesystem::path& startFolder,
                                                 const std::filesystem::path& suggestedFile);
// Opens a folder in File Explorer.
void openFolder(const std::filesystem::path& folder);

// Save window for exported data: json = true for a .json file, else .csv.
std::optional<std::filesystem::path> saveExport(GLFWwindow* owner, const std::filesystem::path& startFolder,
                                                const std::wstring& suggestedName, bool json);

}  // namespace aw::dialogs
