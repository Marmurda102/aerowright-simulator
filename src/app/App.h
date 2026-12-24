#pragma once
// The Aerowright window, its main loop, and the state the panels share.

#include <array>
#include <atomic>
#include <algorithm>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include <future>

#include "app/DisplayUnits.h"
#include "app/Aero.h"
#include "app/Flight.h"
#include "app/FlowLines.h"
#include "app/SectionPicture.h"
#include "app/TunnelTest.h"
#include "app/Project.h"
#include "app/Settings.h"
#include "app/Tunnel.h"
#include "render/Camera.h"
#include "render/Framebuffer.h"
#include "render/ModelPicture.h"
#include "render/SceneRenderer.h"
#include "ui/Theme.h"

struct GLFWwindow;

namespace aw {

struct AppOptions {
    std::filesystem::path screenshotPath;  // set: render hidden, save a PNG, exit (used for automated checks)
    int width = 1600;
    int height = 900;
    int screenshotFrames = 10;  // frames to run first so layout and fonts settle
    bool freshLayout = false;   // ignore the saved window layout
    DisplayUnits units;         // screenshots: --units kt,ft
    bool lightTheme = true;     // screenshots: --theme dark turns it off
    bool home = false;          // screenshots: show the home menu
    int homeCard = 0;           // screenshots: open a home card (see main.cpp)
    int templateIndex = 1000;   // screenshots: start from this template (1000 = no)
    bool addWing = false;       // screenshots: and add the suggested wing
    int tutorialStep = -1;      // screenshots: show this tutorial step
    int guideTab = -1;          // screenshots: open the guide on this tab
    int tunnelView = -1;        // wing picture: 0 = side, 1 = top, -1 = as saved
    int tunnelCase = -1;        // >= 0: open the wind tunnel's Live air view and start this case (0 = Re 20, 1 = Re 100, 2 = wing)
    bool tunnel3d = false;      // the Airframe tunnel in 3D (as it is unless airframeView is set)
    std::string typed;          // screenshots: typed after the clicks, then Enter
    float wheel = 0.0f;         // screenshots: wheel steps after the clicks
    int airframeView = -1;      // >= 0: the Airframe tunnel's view (0 left .. 5 back)
    std::string panel;          // screenshots: open this panel and bring it to the front
    std::vector<std::array<float, 4>> mouse;  // screenshots: clicks and drags to make first, {from x, y, to x, y}
    int plotsTab = -1;          // screenshots: show the Views panel on this tab (0 above, 1 side, 2 front, 3 airfoil)
    int selectPart = -1;        // screenshots: select this part
    std::string naca;           // screenshots: give the wings this NACA code
    double angle = 1e9;         // screenshots: this angle of attack (1e9 = keep)
    int tunnelTest = -1;        // >= 0: open the wind tunnel and run a whole timed test (0 = angle, 1 = airspeed, 2 = altitude)
    std::vector<std::string> keys;   // screenshots: press these after the clicks, such as "Ctrl+C"
    std::filesystem::path openFile;  // .awproj to open at start (also works with --screenshot)
};

// File menu actions. The menu only asks; App does them between frames, since
// the Windows Open / Save windows block while they're shown.
enum class FileAction { None, New, Open, OpenPath, Save, SaveAs, Exit };
enum class UnsavedChoice { None, Save, DontSave, Cancel };
enum class RecoveryChoice { None, Restore, Discard };

// Everything the panels read and change.
struct AppContext {
    Project project;
    ProjectResults results;
    bool projectChanged = true;  // re-evaluate before the next draw
    AeroModel aeroModel;         // lift and drag engine (real speed)
    aero::AeroResult aero;       // at the project's test conditions
    // Lift and drag summed up for the flight numbers, worked out on a worker thread.
    DragPolar polar;
    std::future<DragPolar> polarJob;
    std::string polarKey, polarJobKey;

    // The file behind the design.
    std::filesystem::path projectPath;  // empty until first saved
    bool projectDirty = false;          // changed since the last save
    bool autosaveDirty = false;         // changed since the last autosave
    Settings settings;
    bool settingsChanged = false;       // write settings.json soon

    FileAction fileRequest = FileAction::None;  // set by menus, shortcuts, drag and drop
    std::filesystem::path fileRequestPath;      // for OpenPath
    int newPreset = 0;                          // for New: index into designTemplates(); -1 blank wing, -2 blank airframe
    std::optional<Project> pendingDesign;       // for New: this design instead of a template (e.g. a wing sent to Airfoil)
    // "Save changes?" prompt before New / Open / Exit throws away edits.
    bool openUnsavedPrompt = false;
    UnsavedChoice unsavedChoice = UnsavedChoice::None;
    // "Restore unsaved work?" prompt after a crash.
    bool openRecoveryPrompt = false;
    std::string recoveryText;
    RecoveryChoice recoveryChoice = RecoveryChoice::None;
    // Simple message box (errors when saving or opening).
    std::string messageTitle, messageText;
    bool openMessage = false;

    // Call after the user changes the design.
    void markEdited() {
        projectChanged = true;
        projectDirty = true;
        autosaveDirty = true;
        editPending = true;
    }

    // Undo / redo. Every finished edit (a typed value, a drag let go, a part
    // added) is one step; App records it once the mouse is let go.
    std::vector<Project> undoStack, redoStack;
    Project committed;         // the design after the last finished edit
    bool editPending = false;  // changed since then
    static constexpr std::size_t kMaxUndo = 200;
    void commitEdit() {
        if (!editPending) return;
        editPending = false;
        undoStack.push_back(std::move(committed));
        if (undoStack.size() > kMaxUndo) undoStack.erase(undoStack.begin());
        redoStack.clear();
        committed = project;
    }
    bool undo() {
        commitEdit();
        if (undoStack.empty()) return false;
        redoStack.push_back(project);
        project = std::move(undoStack.back());
        undoStack.pop_back();
        restored();
        return true;
    }
    bool redo() {
        if (redoStack.empty()) return false;
        undoStack.push_back(project);
        project = std::move(redoStack.back());
        redoStack.pop_back();
        restored();
        return true;
    }
    // A different design was loaded (New, Open): forget the history.
    void resetHistory() {
        undoStack.clear();
        redoStack.clear();
        committed = project;
        editPending = false;
        selectedPart = 0;
    }
    void showMessage(std::string title, std::string text) {
        messageTitle = std::move(title);
        messageText = std::move(text);
        openMessage = true;
    }

    OrbitCamera camera;
    SceneOptions sceneOptions;
    SceneStyle sceneStyle;
    // GL objects: created after the window, destroyed before it.
    std::unique_ptr<SceneRenderer> scene;
    std::unique_ptr<Framebuffer> viewportBuffer;
    std::unique_ptr<ModelPicture> tunnelPicture;  // the plane in the Airframe tunnel, coloured by pressure
    std::unique_ptr<ModelPicture> homePicture;    // the flying wing on the home page
    // The Airframe wind tunnel's flat picture: which side it's seen from,
    // and its flow lines (worked out on a worker thread).
    int tunnelView = 0;  // TunnelView
    bool tunnel3d = true;       // seen in 3D instead, with its own camera
    OrbitCamera tunnelCamera;
    bool fitTunnelCamera = false;
    int plotsTab = -1;   // screenshots: bring this tab of the Views panel forward once
    TunnelFlow flow;
    std::future<TunnelFlow> flowJob;
    std::string flowKey, flowJobKey;
    int meshRevision = 0;  // goes up whenever the design's mesh is rebuilt
    bool fitCameraRequested = true;    // frame the design at once (a new one was opened)
    bool fitCameraSmoothly = false;    // the user pressed Fit or F
    int boundsRevision = -1;           // the mesh the camera last measured

    PanelVisibility panels;
    ThemeKind theme = ThemeKind::Light;
    bool themeChanged = false;
    float dpiScale = 1.0f;
    Fonts fonts;

    bool resetLayoutRequested = false;
    bool screenshotRequested = false;
    bool exitRequested = false;
    bool showAbout = false;
    bool showGettingStarted = false;
    bool showShortcuts = false;
    int selectedPart = 0;  // index in project.parts
    bool wholeSelected = false;  // the design's name is selected in the parts list: Delete removes everything
    std::vector<Part> clipboard;  // copied parts; only in the app, and kept when another design is opened
    bool nudging = false;         // an arrow key is moving a part: one undo step until it is let go
    // Which of the two middle panels are on the screen, as of the last frame, and
    // whether the mouse or the keyboard is in the editor. For the keys.
    bool editorShown = false, tunnelShown = false, editorActive = false;
    // 3D editor: drag handles on the selected part.
    bool showHandles = true;
    int dragHandle = -1;      // the handle being dragged (-1 = none)
    double dragRaw = 0.0;     // its value before snapping
    glm::dvec3 dragRawPos{0.0};  // Move: the position before snapping

    void restored() {
        committed = project;
        editPending = false;
        projectChanged = true;
        projectDirty = true;
        autosaveDirty = true;
        selectedPart = std::clamp(selectedPart, 0, std::max(0, static_cast<int>(project.parts.size()) - 1));
    }

    // Particle wind tunnel (live air). GL object: destroyed before the window.
    std::unique_ptr<TunnelSession> tunnel;
    bool showTunnel = true;
    std::string focusPanel;            // bring this panel to the front once it's drawn
    bool focusTests = false;           // ...and the Tests panel just before it
    bool tunnelLive = false;           // Live air (GPU particles) instead of the real-speed picture
    TunnelTest tunnelTest;             // the timed test
    double tunnelTestStart = 0.0;      // glfwGetTime() when it started
    bool tunnelTestRequest = false;    // start one before the next frame
    bool tunnelTestInstant = false;    // ...and record it all at once (automated screenshots)
    std::string tunnelTestKey;         // the design and settings it was run for
    // The same sweep, kept up to date by itself for the graphs: worked out on a worker thread.
    TunnelTest curve;
    struct CurveWork {
        std::atomic<bool> stop{false};
        std::mutex lock;
        std::optional<TunnelTest> ready;  // a finer curve than the one shown, to pick up
    };
    std::shared_ptr<CurveWork> curveWork;
    std::future<bool> curveJob;       // true: every point was recorded
    std::string curveKey, curveJobKey, curveKeyNow;
    // What the graphs show: a timed test until something changes, else the curve.
    [[nodiscard]] const TunnelTest& shownTest() const {
        return tunnelTest.running() || (!tunnelTest.empty() && tunnelTestKey == curveKeyNow) ? tunnelTest : curve;
    }
    int exportRequest = 0;             // 1 = CSV, 2 = JSON: App shows the save window between frames
    // Real-speed picture, computed on a worker thread.
    SectionPicture sectionPicture;
    std::future<SectionPicture> sectionJob;
    std::string sectionKey, sectionJobKey;
    bool tunnelRestart = false;  // (re)start with the chosen case before the next frame
    std::string tunnelError;
    std::string tunnelDesign;          // the design the running wing test was started with (to spot edits)
    bool tunnelStale = false;          // the design changed since the wing test started
    double tunnelLiftEstimate = 0.0;   // rough-formula CL for the wing test, for comparison

    // Home menu and tutorial.
    bool showHome = false;
    int homeCard = 0;          // 0 = menu, 1 = help, 2 = settings, 3 = start (new design)
    int homeStartKind = -1;    // in the start card: -1 = choosing a section, 0 = Airfoil, 1 = Airframe
    void closeHome() {
        showHome = false;
        homeCard = 0;
        homeStartKind = -1;
    }
    int tutorialStep = -1;     // >= 0: the tutorial is showing this step
    int tutorialFocused = -1;  // the step whose window was last brought to the front
    // Where the tutorial points: panels note where each named spot is drawn.
    struct ScreenRect {
        float x0 = 0.0f, y0 = 0.0f, x1 = 0.0f, y1 = 0.0f;
        int frame = -1;  // the frame it was drawn in
    };
    std::map<std::string, ScreenRect> tutorialTargets;
    std::string tutorialTarget;       // the spot the current step points at
    bool tutorialScroll = false;      // scroll it into view (once a step)
    bool tutorialSelectTab = false;   // open its tab (once a step)
    bool showGuide = false;           // Help > Guide to every value
    int guideTab = 0;                 // 0 = every value, 1 = tips

    std::string glRenderer;
    std::string glVersion;
    float frameMs = 0.0f;
};

class App {
public:
    explicit App(AppOptions options);
    ~App();
    App(const App&) = delete;
    App& operator=(const App&) = delete;

    int run();  // returns the process exit code

private:
    bool initWindow();
    void initImGui();
    void updatePolar();
    void updateCurve();
    void frame();
    void drawMainWindow();
    void saveScreenshotOfBackBuffer();

    // Files (AppFiles.cpp)
    bool automated() const { return !options_.screenshotPath.empty(); }
    void loadAppSettings();
    void storeAppSettings();
    void processFileRequests();
    void doFileAction(FileAction action, const std::filesystem::path& path);
    bool saveProject(bool chooseFile);
    bool openProject(const std::filesystem::path& path);
    void newProject();
    void showFirstPanel();
    void autosaveTick();
    void writeAutosave();
    void deleteAutosave();
    void checkForRecovery();
    void resolveRecovery();
    void installFileHooks();
    static void onDrop(GLFWwindow* window, int count, const char** paths);

    AppOptions options_;
    GLFWwindow* window_ = nullptr;
    AppContext ctx_;
    std::string iniPath_;
    bool imguiReady_ = false;
    bool comReady_ = false;

    FileAction pendingAction_ = FileAction::None;  // waiting on the "Save changes?" answer
    std::filesystem::path pendingPath_;
    double lastAutosaveTime_ = 0.0;
    std::filesystem::path autosaveFile_;      // this run's autosave
    std::filesystem::path recoveryFile_;      // left over from a run that crashed
    void* instanceMutex_ = nullptr;
};

}  // namespace aw
