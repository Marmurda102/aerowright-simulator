#pragma once
// Windows' own Open and Save windows. The app waits until a file is picked (nothing = cancelled).

#include <filesystem>
#include <optional>
#include <string>

struct GLFWwindow;

namespace aw::dialogs {

// It always starts in startFolder, so files stay together. A folder that doesn't exist is skipped.
std::optional<std::filesystem::path> openProject(GLFWwindow* owner, const std::filesystem::path& startFolder);
std::optional<std::filesystem::path> saveProject(GLFWwindow* owner, const std::filesystem::path& startFolder,
                                                 const std::filesystem::path& suggestedFile);
// Opens a folder in File Explorer.
void openFolder(const std::filesystem::path& folder);

// Save window for exported data: json = true for a .json file, else .csv.
std::optional<std::filesystem::path> saveExport(GLFWwindow* owner, const std::filesystem::path& startFolder,
                                                const std::wstring& suggestedName, bool json);

}  // namespace aw::dialogs
