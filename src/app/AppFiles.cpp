// The part of the app that handles files: settings, New, Open, Save, recent files, autosave, and
// getting work back after a crash.

#include "app/App.h"

#include <algorithm>
#include <cctype>
#include <system_error>
#include <vector>

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include "app/Autosave.h"
#include "app/Log.h"
#include "app/ProjectFile.h"
#include "platform/FileDialog.h"
#include "platform/FileIO.h"
#include "platform/Paths.h"
#include "ui/Layout.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace aw {
namespace {

namespace fs = std::filesystem;

App* g_app = nullptr;  // for files dropped on the window

fs::path settingsFile() { return paths::settingsDir() / "settings.json"; }

fs::path fromUtf8(const char* text) {
    const std::string s(text);
    return fs::path(std::u8string(s.begin(), s.end()));
}

// A project name made safe to use as a file name.
std::string fileNameFor(std::string name) {
    for (char& ch : name) {
        if (std::string_view("<>:\"/\\|?*").find(ch) != std::string_view::npos || static_cast<unsigned char>(ch) < 32) {
            ch = '_';
        }
    }
    while (!name.empty() && (name.back() == ' ' || name.back() == '.')) name.pop_back();
    return name.empty() ? "Untitled" : name;
}

// Where the Open window starts.
fs::path openStartFolder(const fs::path& current) {
    std::error_code ec;
    if (!current.empty() && fs::is_directory(current.parent_path(), ec)) return current.parent_path();
    return paths::designsDir();
}

}  // namespace

// ---------------------------------------------------------------------------
// Settings
// ---------------------------------------------------------------------------

void App::loadAppSettings() {
    if (automated()) return;  // pictures and checks never touch the user's settings
    ctx_.settings = loadSettings(settingsFile());
    ctx_.theme = ctx_.settings.lightTheme ? ThemeKind::Light : ThemeKind::Dark;
    ctx_.panels = ctx_.settings.panels;
}

void App::storeAppSettings() {
    if (automated()) return;
    ctx_.settings.lightTheme = ctx_.theme == ThemeKind::Light;
    ctx_.settings.panels = ctx_.panels;
    std::string error;
    if (!saveSettings(settingsFile(), ctx_.settings, error)) logWarning("Settings could not be saved: " + error + ".");
}

// ---------------------------------------------------------------------------
// File actions
// ---------------------------------------------------------------------------

void App::processFileRequests() {
    if (ctx_.recoveryChoice != RecoveryChoice::None) resolveRecovery();

    if (ctx_.unsavedChoice != UnsavedChoice::None) {
        const UnsavedChoice choice = ctx_.unsavedChoice;
        const FileAction action = pendingAction_;
        const fs::path path = pendingPath_;
        ctx_.unsavedChoice = UnsavedChoice::None;
        pendingAction_ = FileAction::None;
        pendingPath_.clear();
        if (choice == UnsavedChoice::Save) {
            if (saveProject(false)) doFileAction(action, path);  // cancelled or failed save: stay put
        } else if (choice == UnsavedChoice::DontSave) {
            doFileAction(action, path);
        }
    }

    // Something was picked in the File menu. If it would lose unsaved work, ask first.
    if (ctx_.fileRequest != FileAction::None) {
        const FileAction action = ctx_.fileRequest;
        const fs::path path = ctx_.fileRequestPath;
        ctx_.fileRequest = FileAction::None;
        ctx_.fileRequestPath.clear();
        const bool throwsAwayEdits = action == FileAction::New || action == FileAction::Open ||
                                     action == FileAction::OpenPath || action == FileAction::Exit;
        if (throwsAwayEdits && ctx_.projectDirty && !automated()) {
            pendingAction_ = action;
            pendingPath_ = path;
            ctx_.openUnsavedPrompt = true;
        } else {
            doFileAction(action, path);
        }
    }

    // Export the test: ask where to save it, then write the file.
    if (ctx_.exportRequest != 0) {
        const bool json = ctx_.exportRequest == 2;
        ctx_.exportRequest = 0;
        if (!ctx_.shownTest().empty() && !automated()) {
            const fs::path folder = paths::exportsDir();
            std::string what = sweepName(ctx_.shownTest().what());
            std::transform(what.begin(), what.end(), what.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
            const std::string name = fileNameFor(ctx_.project.name) + " - " + what + " test";
            const fs::path suggested(std::u8string(name.begin(), name.end()));
            if (const auto chosen = dialogs::saveExport(window_, folder, suggested.wstring(), json)) {
                std::string error;
                const std::string data = json ? ctx_.shownTest().toJson(ctx_.project.name) : ctx_.shownTest().toCsv();
                if (fileio::writeFileAtomic(*chosen, data, error)) {
                    logInfo("Exported " + std::to_string(ctx_.shownTest().samples().size()) + " test samples to " + paths::toUtf8(*chosen));
                } else {
                    logError("Could not export to " + paths::toUtf8(*chosen) + ": " + error + ".");
                    ctx_.showMessage("Could not export", paths::toUtf8(*chosen) + "\n\nThe file couldn't be written: " + error + ".");
                }
            }
        }
    }

    if (ctx_.settingsChanged) {
        storeAppSettings();
        ctx_.settingsChanged = false;
    }
}

void App::doFileAction(FileAction action, const fs::path& path) {
    switch (action) {
    case FileAction::None:
        break;
    case FileAction::New:
        newProject();
        break;
    case FileAction::Open:
        if (auto chosen = dialogs::openProject(window_, openStartFolder(ctx_.projectPath))) openProject(*chosen);
        break;
    case FileAction::OpenPath:
        openProject(path);
        break;
    case FileAction::Save:
        saveProject(false);
        break;
    case FileAction::SaveAs:
        saveProject(true);
        break;
    case FileAction::Exit:
        deleteAutosave();
        storeAppSettings();
        ctx_.exitRequested = true;
        break;
    }
}

// A new design opens in the wind tunnel; an empty one in the 3D editor, where it can be built.
void App::showFirstPanel() {
    ctx_.showTunnel = true;
    ctx_.focusPanel = ui::kViewportWindow;  // designs open in the 3D editor
    ctx_.tutorialFocused = -1;              // unless the tutorial is showing another panel
    ctx_.wholeSelected = false;
}

void App::newProject() {
    if (ctx_.pendingDesign) {
        ctx_.project = std::move(*ctx_.pendingDesign);
        ctx_.pendingDesign.reset();
    } else {
        ctx_.project = makeDesign(ctx_.newPreset);
    }
    ctx_.resetHistory();
    ctx_.tunnel.reset();  // it was started for the old design
    ctx_.projectPath.clear();
    ctx_.projectDirty = false;
    ctx_.autosaveDirty = false;
    ctx_.projectChanged = true;
    ctx_.fitCameraRequested = true;
    showFirstPanel();
    ctx_.selectedPart = 0;
    ctx_.wholeSelected = false;
    ctx_.closeHome();
    deleteAutosave();
    logInfo("New project: " + ctx_.project.name + ".");
}

bool App::openProject(const fs::path& path) {
    Project loaded;
    std::string error;
    if (!loadProjectFile(path, loaded, error)) {
        logError("Could not open " + paths::toUtf8(path) + ": " + error);
        ctx_.showMessage("Could not open project", paths::toUtf8(path.filename()) + "\n\n" + error);
        std::error_code ec;
        if (!automated() && !fs::exists(path, ec)) {
            removeRecentFile(ctx_.settings, path);
            ctx_.settingsChanged = true;
        }
        return false;
    }
    loaded.name = paths::toUtf8(path.stem());  // the name follows the file, even if it was renamed in Explorer
    ctx_.project = std::move(loaded);
    ctx_.resetHistory();
    ctx_.tunnel.reset();
    ctx_.projectPath = path;
    ctx_.projectDirty = false;
    ctx_.autosaveDirty = false;
    ctx_.projectChanged = true;
    ctx_.fitCameraRequested = true;
    showFirstPanel();
    ctx_.selectedPart = 0;
    ctx_.wholeSelected = false;
    ctx_.closeHome();
    deleteAutosave();
    if (!automated()) {
        addRecentFile(ctx_.settings, path);
        ctx_.settingsChanged = true;
    }
    logInfo("Opened " + paths::toUtf8(path));
    return true;
}

bool App::saveProject(bool chooseFile) {
    fs::path target = ctx_.projectPath;
    if (chooseFile || target.empty()) {
        const fs::path designs = paths::designsDir();

        fs::path suggested = ctx_.projectPath;
        if (suggested.empty()) {
            const std::string file = fileNameFor(ctx_.project.name) + kProjectExtension;
            suggested = fs::path(std::u8string(file.begin(), file.end()));
        }
        const auto chosen = dialogs::saveProject(window_, designs, suggested);
        if (!chosen) return false;
        target = *chosen;
        if (!hasProjectExtension(target)) target += kProjectExtension;
    }

    Project toSave = ctx_.project;
    toSave.name = paths::toUtf8(target.stem());
    std::string error;
    if (!saveProjectFile(target, toSave, error)) {
        logError("Could not save " + paths::toUtf8(target) + ": " + error + ".");
        ctx_.showMessage("Could not save project", paths::toUtf8(target) + "\n\nThe file couldn't be written: " + error +
                                                       ".\nTry File > Save As and pick another folder.");
        return false;
    }
    ctx_.project.name = toSave.name;
    ctx_.projectPath = target;
    ctx_.projectDirty = false;
    ctx_.autosaveDirty = false;
    deleteAutosave();
    addRecentFile(ctx_.settings, target);
    ctx_.settingsChanged = true;
    logInfo("Saved " + paths::toUtf8(target));
    return true;
}

void App::onDrop(GLFWwindow*, int count, const char** dropped) {
    if (!g_app || count <= 0) return;
    for (int i = 0; i < count; ++i) {
        const fs::path path = fromUtf8(dropped[i]);
        if (hasProjectExtension(path)) {
            g_app->ctx_.fileRequest = FileAction::OpenPath;
            g_app->ctx_.fileRequestPath = path;
            return;
        }
    }
    logWarning("Only Aerowright project files (.awproj) can be dropped onto the window.");
}

// ---------------------------------------------------------------------------
// Autosave and crash recovery
// ---------------------------------------------------------------------------

void App::autosaveTick() {
    if (automated() || autosaveFile_.empty() || !ctx_.autosaveDirty) return;
    const int minutes = ctx_.settings.autosaveMinutes;
    if (minutes <= 0) return;
    if (glfwGetTime() - lastAutosaveTime_ < minutes * 60.0) return;
    writeAutosave();
}

void App::writeAutosave() {
    lastAutosaveTime_ = glfwGetTime();
    autosave::Info info{ctx_.projectPath, ctx_.project.name, autosave::nowText()};
    std::string error;
    if (autosave::write(autosaveFile_, ctx_.project, info, error)) {
        ctx_.autosaveDirty = false;
    } else {
        logWarning("Autosave failed: " + error + ".");
    }
}

void App::deleteAutosave() {
    autosave::remove(autosaveFile_);
}

void App::checkForRecovery() {
    if (automated()) return;
#ifdef _WIN32
    // Only the first window looks for leftovers. A second one must not think the first one's
    // autosave is from a crash.
    instanceMutex_ = CreateMutexW(nullptr, FALSE, L"Local\\Aerowright.Instance");
    const bool firstInstance = GetLastError() != ERROR_ALREADY_EXISTS;
    const std::string name = firstInstance ? "autosave" : "autosave-" + std::to_string(GetCurrentProcessId());
#else
    const bool firstInstance = true;
    const std::string name = "autosave";
#endif
    const fs::path dir = paths::autosaveDir();
    autosaveFile_ = dir / (name + kProjectExtension);
    if (!firstInstance) return;

    const auto found = autosave::findNewest(dir);
    if (!found) return;
    const autosave::Info info = autosave::readInfo(*found);
    recoveryFile_ = *found;
    std::string text = "Aerowright closed without saving last time.\n\nAn autosaved copy of \"" +
                       (info.projectName.empty() ? std::string("your project") : info.projectName) + "\"";
    if (!info.savedAt.empty()) text += " from " + info.savedAt;
    text += " was found.";
    if (!info.originalFile.empty()) text += "\nIt was last saved as " + paths::toUtf8(info.originalFile) + ".";
    ctx_.recoveryText = text;
    ctx_.openRecoveryPrompt = true;
    logInfo("Found autosaved work from a run that didn't close properly.");
}

void App::resolveRecovery() {
    const RecoveryChoice choice = ctx_.recoveryChoice;
    ctx_.recoveryChoice = RecoveryChoice::None;
    const fs::path dir = paths::autosaveDir();
    if (choice == RecoveryChoice::Restore) {
        Project restored;
        std::string error;
        if (!loadProjectFile(recoveryFile_, restored, error)) {
            ctx_.showMessage("Could not restore", "The autosaved copy is damaged and can't be opened.\n\n" + error);
            return;  // keep the file, to look at it another time
        }
        ctx_.project = std::move(restored);
        ctx_.resetHistory();
        ctx_.tunnel.reset();
        // The backup only says where the design was. The first save asks, so it can never replace
        // a file by itself.
        ctx_.projectPath.clear();
        ctx_.projectChanged = true;
        ctx_.fitCameraRequested = true;
        showFirstPanel();
        ctx_.closeHome();
        ctx_.projectDirty = true;  // restored work isn't in a saved file yet
        ctx_.autosaveDirty = true;
        writeAutosave();  // make a new copy before the old one goes
        if (!ctx_.autosaveDirty) autosave::removeAll(dir, autosaveFile_);
        logInfo("Restored autosaved work. Save it with File > Save.");
    } else {
        autosave::removeAll(dir);
        logInfo("Discarded autosaved work.");
    }
    recoveryFile_.clear();
}

void App::installFileHooks() {
    g_app = this;
    glfwSetDropCallback(window_, &App::onDrop);
}

}  // namespace aw
