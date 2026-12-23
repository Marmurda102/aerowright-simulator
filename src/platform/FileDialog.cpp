#include "platform/FileDialog.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shobjidl.h>
#include <shellapi.h>

#define GLFW_INCLUDE_NONE
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>
#endif

namespace aw::dialogs {

#ifdef _WIN32
namespace {

const COMDLG_FILTERSPEC kFilters[] = {
    {L"Aerowright project (*.awproj)", L"*.awproj"},
};

// Releases a COM pointer when it goes out of scope.
template <typename T>
struct ComPtr {
    T* p = nullptr;
    ~ComPtr() {
        if (p) p->Release();
    }
    T** operator&() { return &p; }
    T* operator->() const { return p; }
    explicit operator bool() const { return p != nullptr; }
};

void setStartFolder(IFileDialog* dialog, const std::filesystem::path& folder) {
    std::error_code ec;
    if (folder.empty() || !std::filesystem::is_directory(folder, ec)) return;
    ComPtr<IShellItem> item;
    if (SUCCEEDED(SHCreateItemFromParsingName(folder.c_str(), nullptr, IID_PPV_ARGS(&item)))) {
        dialog->SetFolder(item.p);  // always there, whatever folder was picked last
    }
}

std::optional<std::filesystem::path> show(IFileDialog* dialog, GLFWwindow* owner) {
    HWND hwnd = owner ? glfwGetWin32Window(owner) : nullptr;
    if (FAILED(dialog->Show(hwnd))) return std::nullopt;  // includes Cancel
    ComPtr<IShellItem> result;
    if (FAILED(dialog->GetResult(&result))) return std::nullopt;
    PWSTR path = nullptr;
    if (FAILED(result->GetDisplayName(SIGDN_FILESYSPATH, &path))) return std::nullopt;
    std::filesystem::path chosen(path);
    CoTaskMemFree(path);
    return chosen;
}

}  // namespace

std::optional<std::filesystem::path> openProject(GLFWwindow* owner, const std::filesystem::path& startFolder) {
    ComPtr<IFileOpenDialog> dialog;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
        return std::nullopt;
    }
    DWORD flags = 0;
    dialog->GetOptions(&flags);
    dialog->SetOptions(flags | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST | FOS_PATHMUSTEXIST);
    dialog->SetFileTypes(1, kFilters);
    dialog->SetTitle(L"Open project");
    setStartFolder(dialog.p, startFolder);
    return show(dialog.p, owner);
}

std::optional<std::filesystem::path> saveProject(GLFWwindow* owner, const std::filesystem::path& startFolder,
                                                 const std::filesystem::path& suggestedFile) {
    ComPtr<IFileSaveDialog> dialog;
    if (FAILED(CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
        return std::nullopt;
    }
    DWORD flags = 0;
    dialog->GetOptions(&flags);
    dialog->SetOptions(flags | FOS_FORCEFILESYSTEM | FOS_OVERWRITEPROMPT | FOS_PATHMUSTEXIST);
    dialog->SetFileTypes(1, kFilters);
    dialog->SetDefaultExtension(L"awproj");
    dialog->SetTitle(L"Save project");
    if (suggestedFile.has_parent_path()) {
        // Save As on a file that was saved before: start next to it.
        std::error_code ec;
        ComPtr<IShellItem> item;
        if (std::filesystem::is_directory(suggestedFile.parent_path(), ec) &&
            SUCCEEDED(SHCreateItemFromParsingName(suggestedFile.parent_path().c_str(), nullptr, IID_PPV_ARGS(&item)))) {
            dialog->SetFolder(item.p);
        }
    } else {
        setStartFolder(dialog.p, startFolder);
    }
    dialog->SetFileName(suggestedFile.filename().c_str());
    return show(dialog.p, owner);
}

void openFolder(const std::filesystem::path& folder) {
    std::error_code ec;
    if (!std::filesystem::is_directory(folder, ec)) return;
    ShellExecuteW(nullptr, L"open", folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

std::optional<std::filesystem::path> saveExport(GLFWwindow* owner, const std::filesystem::path& startFolder,
                                                const std::wstring& suggestedName, bool json) {
    ComPtr<IFileSaveDialog> dialog;
    if (FAILED(CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
        return std::nullopt;
    }
    static const COMDLG_FILTERSPEC kCsv[] = {{L"Spreadsheet data (*.csv)", L"*.csv"}};
    static const COMDLG_FILTERSPEC kJson[] = {{L"JSON data (*.json)", L"*.json"}};
    DWORD flags = 0;
    dialog->GetOptions(&flags);
    dialog->SetOptions(flags | FOS_FORCEFILESYSTEM | FOS_OVERWRITEPROMPT | FOS_PATHMUSTEXIST);
    dialog->SetFileTypes(1, json ? kJson : kCsv);
    dialog->SetDefaultExtension(json ? L"json" : L"csv");
    dialog->SetTitle(L"Export test data");
    setStartFolder(dialog.p, startFolder);
    dialog->SetFileName(suggestedName.c_str());
    return show(dialog.p, owner);
}

#else

void openFolder(const std::filesystem::path&) {}
std::optional<std::filesystem::path> saveExport(GLFWwindow*, const std::filesystem::path&, const std::wstring&, bool) {
    return std::nullopt;
}
std::optional<std::filesystem::path> openProject(GLFWwindow*, const std::filesystem::path&) { return std::nullopt; }
std::optional<std::filesystem::path> saveProject(GLFWwindow*, const std::filesystem::path&, const std::filesystem::path&) {
    return std::nullopt;
}

#endif

}  // namespace aw::dialogs
