#include "platform/Paths.h"

#include <fstream>
#include <system_error>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shlobj.h>
#endif

namespace aw::paths {

std::filesystem::path executableDir() {
#ifdef _WIN32
    std::wstring buffer(MAX_PATH, L'\0');
    for (;;) {
        const DWORD n = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (n == 0) return std::filesystem::current_path();
        if (n < buffer.size()) {
            buffer.resize(n);
            break;
        }
        buffer.resize(buffer.size() * 2);
    }
    return std::filesystem::path(buffer).parent_path();
#else
    return std::filesystem::current_path();
#endif
}

namespace {

#ifdef _WIN32
std::filesystem::path knownFolder(REFKNOWNFOLDERID id) {
    std::filesystem::path result;
    PWSTR path = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_CREATE, nullptr, &path))) result = path;
    CoTaskMemFree(path);
    return result;
}
#endif

std::filesystem::path created(const std::filesystem::path& dir) {
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return dir;
}

// True if a file can be made in dir (which is created first).
bool canWriteIn(const std::filesystem::path& dir) {
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    if (!std::filesystem::is_directory(dir, ec)) return false;
    const std::filesystem::path probe = dir / ".write-test";
    bool written = false;
    {
        std::ofstream file(probe, std::ios::binary | std::ios::trunc);
        file << "ok";
        file.flush();
        written = file.good();
    }
    std::filesystem::remove(probe, ec);
    return written;
}

std::filesystem::path documentsFolder() {
#ifdef _WIN32
    const std::filesystem::path documents = knownFolder(FOLDERID_Documents);
    if (!documents.empty()) return documents / "Aerowright";
#endif
    return executableDir() / "saves";
}

}  // namespace

std::filesystem::path chooseSavesDir(const std::filesystem::path& appDir, const std::filesystem::path& fallback) {
    const std::filesystem::path beside = appDir / "saves";
    return canWriteIn(beside) ? beside : created(fallback);
}

std::filesystem::path savesDir() {
    static const std::filesystem::path dir = chooseSavesDir(executableDir(), documentsFolder());
    return dir;
}

std::filesystem::path settingsDir() { return created(savesDir() / "Settings"); }
std::filesystem::path autosaveDir() { return created(savesDir() / "Backups"); }
std::filesystem::path designsDir() { return created(savesDir() / "Designs"); }
std::filesystem::path wingsDir() { return created(savesDir() / "Wings"); }
std::filesystem::path exportsDir() { return created(savesDir() / "Exports"); }
std::filesystem::path screenshotsDir() { return created(savesDir() / "Screenshots"); }

std::string toUtf8(const std::filesystem::path& path) {
    const auto u8 = path.u8string();
    return {reinterpret_cast<const char*>(u8.data()), u8.size()};
}

}  // namespace aw::paths
