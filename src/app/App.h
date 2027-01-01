#pragma once
// The app's window, its main loop, and everything the panels share.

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
#include "app/Structure.h"
#include "app/Tunnel.h"
#include "render/Camera.h"
#include "render/Framebuffer.h"
#include "render/ModelPicture.h"
#include "render/SceneRenderer.h"
#include "ui/Theme.h"

struct GLFWwindow;

namespace aw {

struct AppOptions {
    std::filesystem::path screenshotPath;  // if set: draw hidden, save a picture and close (for checks)
    int width = 1600;
    int height = 900;
    int screenshotFrames = 10;  // frames to draw first, so everything settles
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
    int tunnelCase = -1;        // 0 or more: open live air and start this test (0 and 1 = cylinder, 2 = wing)
    bool tunnel3d = false;      // the tunnel in 3D (as it is, unless airframeView is set)
    std::string typed;          // screenshots: typed after the clicks, then Enter
    float wheel = 0.0f;         // screenshots: wheel steps after the clicks
    int airframeView = -1;      // 0 or more: the side the tunnel is seen from (0 left .. 5 back)
    std::string panel;          // screenshots: open this panel and bring it to the front
    std::vector<std::array<float, 4>> mouse;  // screenshots: clicks and drags to make first, {from x, y, to x, y}
    int plotsTab = -1;          // screenshots: show the Views panel on this tab (0 above, 1 side, 2 front, 3 airfoil)
    int selectPart = -1;        // screenshots: select this part
    std::string naca;           // screenshots: give the wings this NACA code
    double angle = 1e9;         // screenshots: this pitch (1e9 = leave it)
    int tunnelTest = -1;        // 0 or more: run a whole test (0 = pitch, 1 = airspeed, 2 = altitude)
    std::vector<std::string> keys;   // screenshots: press these after the clicks, such as "Ctrl+C"
    std::filesystem::path openFile;  // .awproj to open at start (also works with --screenshot)
};

// What the File menu can do. The menu only asks, and the app does it between two frames, because
// Windows' own Open and Save windows stop everything while they are open.
enum class FileAction { None, New, Open, OpenPath, Save, SaveAs, Exit };
enum class UnsavedChoice { None, Save, DontSave, Cancel };
enum class RecoveryChoice { None, Restore, Discard };

// Everything the panels show and change.
struct AppContext {
    Project project;
    ProjectResults results;
    bool projectChanged = true;  // work everything out again before drawing
    AeroModel aeroModel;         // works out the lift and drag
    aero::AeroResult aero;       // at the current settings
    int aeroRevision = 0;        // goes up with every new result
    // While only the wind changes, the next result is worked out beside the window, so that a drag
    // stays smooth.
    std::future<aero::AeroResult> aeroJob;
    std::shared_ptr<const AeroModel> aeroJobModel;  // a copy for that, made once per shape
    bool aeroWanted = false;                        // the wind has changed since the last one started
    // The lift and drag at many pitches, for the flight numbers. Worked out in the background.
    DragPolar polar;
    std::future<DragPolar> polarJob;
    std::string polarKey, polarJobKey;

    // The file behind the design.
    std::filesystem::path projectPath;  // empty until first saved
    bool projectDirty = false;          // changed since the last save
    bool autosaveDirty = false;         // changed since the last autosave
    Settings settings;
    bool settingsChanged = false;       // the settings need saving

    FileAction fileRequest = FileAction::None;  // set by menus, shortcuts, drag and drop
    std::filesystem::path fileRequestPath;      // for OpenPath
    int newPreset = 0;                          // for New: which preset; -1 = empty wing, -2 = empty airframe
    std::optional<Project> pendingDesign;       // for New: this design instead of a preset
    // The "Save changes?" question, before unsaved work is lost.
    bool openUnsavedPrompt = false;
    UnsavedChoice unsavedChoice = UnsavedChoice::None;
    // The "Restore unsaved work?" question, after a crash.
    bool openRecoveryPrompt = false;
    std::string recoveryText;
    RecoveryChoice recoveryChoice = RecoveryChoice::None;
    // A small message, for errors.
    std::string messageTitle, messageText;
    bool openMessage = false;

    // Call this after every change to the design.
    void markEdited() {
        projectChanged = true;
        projectDirty = true;
        autosaveDirty = true;
        editPending = true;
    }

    // Undo and redo. One finished change is one step, such as a typed value or a drag that was let
    // go.
    std::vector<Project> undoStack, redoStack;
    Project committed;         // the design after the last finished change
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
    // Drawing things. They only exist while the window does.
    std::unique_ptr<SceneRenderer> scene;
    std::unique_ptr<Framebuffer> viewportBuffer;
    std::unique_ptr<ModelPicture> tunnelPicture;  // the plane in the Airframe tunnel, coloured by pressure
    std::unique_ptr<ModelPicture> homePicture;    // the flying wing on the home page
    // The tunnel's flat picture: the side it is seen from, and its air lines (worked out in the
    // background).
    int tunnelView = 0;  // TunnelView
    bool tunnel3d = true;       // seen in 3D instead, with its own camera
    OrbitCamera tunnelCamera;
    bool fitTunnelCamera = false;
    int plotsTab = -1;   // screenshots: bring this tab of the Views panel forward once
    TunnelFlow flow;
    std::future<TunnelFlow> flowJob;
    std::string flowKey, flowJobKey;
    std::atomic<bool> flowStop{false};  // gives up on lines that are no longer needed
    int meshRevision = 0;  // goes up whenever the shape is built again
    bool fitCameraRequested = true;    // show the whole design at once
    bool fitCameraSmoothly = false;    // the user pressed Fit or F
    int boundsRevision = -1;           // the shape the camera last looked at

    // The main wing under load (Structure.h), worked out every frame.
    struct WingView {
        WingSpar spar;
        WingStrength strength;
        WingBend bend;
        Mesh mesh;                   // the design with the wing bent
        std::vector<float> colours;  // how close each point is to breaking (1 = breaks)
        int revision = 0;            // goes up whenever mesh or colours change
        bool active = false;         // it belongs to the design as it is now
        bool onScreen = false;       // the Structure panel is in front
        bool bent = true, coloured = true;  // the user's choices there
        float scale = 1.0f;          // draws the bend this many times larger
        std::vector<double> drawn;   // the bend on the screen follows the real one smoothly
        [[nodiscard]] bool stressShown() const { return active && onScreen && coloured; }
        [[nodiscard]] bool bendShown() const { return active && bent; }
    } wing;
    bool balanceShown = false;  // the Balance panel is in front: its marks are on the plane in the tunnel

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
    // Which of the two middle panels were on screen in the last frame, and whether the editor is
    // in use. Decides what the keys do.
    bool editorShown = false, tunnelShown = false, editorActive = false;
    // The handles on the selected part in the 3D editor.
    bool showHandles = true;
    int dragHandle = -1;      // the handle being dragged (-1 = none)
    double dragRaw = 0.0;     // its value before it snaps to a round number
    glm::dvec3 dragRawPos{0.0};  // Move: the place before it snaps

    void restored() {
        committed = project;
        editPending = false;
        projectChanged = true;
        projectDirty = true;
        autosaveDirty = true;
        selectedPart = std::clamp(selectedPart, 0, std::max(0, static_cast<int>(project.parts.size()) - 1));
    }

    // Live air.
    std::unique_ptr<TunnelSession> tunnel;
    bool showTunnel = true;
    std::string focusPanel;            // bring this panel to the front
    bool focusTests = false;           // ...and the Tests panel just before it
    bool tunnelLive = false;           // show live air instead of the normal picture
    TunnelTest tunnelTest;             // the timed test
    double tunnelTestStart = 0.0;      // when it started
    bool tunnelTestRequest = false;    // start one before the next frame
    bool tunnelTestInstant = false;    // ... and finish it at once (for pictures)
    std::string tunnelTestKey;         // the design and settings it was run with
    // The same test, kept up to date for the graphs. Worked out in the background.
    TunnelTest curve;
    struct CurveWork {
        std::atomic<bool> stop{false};
        std::mutex lock;
        std::optional<TunnelTest> ready;  // a finer curve that is ready to show
    };
    std::shared_ptr<CurveWork> curveWork;
    std::future<bool> curveJob;       // true when it got through every point
    std::string curveKey, curveJobKey, curveKeyNow;
    // What the graphs show: a finished test until something changes, and otherwise the curve.
    [[nodiscard]] const TunnelTest& shownTest() const {
        return tunnelTest.running() || (!tunnelTest.empty() && tunnelTestKey == curveKeyNow) ? tunnelTest : curve;
    }
    int exportRequest = 0;             // 1 = CSV, 2 = JSON
    // The normal picture, worked out in the background.
    SectionPicture sectionPicture;
    std::future<SectionPicture> sectionJob;
    std::string sectionKey, sectionJobKey;
    std::atomic<bool> sectionStop{false};
    // The pictures are drawn rougher and more often while this is true: a test is running, or the
    // design or the wind has just changed.
    bool tunnelBusy = false;
    bool tunnelRestart = false;  // start it (again) before the next frame
    std::string tunnelError;
    std::string tunnelDesign;          // the design it was started with
    bool tunnelStale = false;          // the design has changed since then
    double tunnelLiftEstimate = 0.0;   // a rough guess of the lift, to compare with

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
    // Where the tutorial points. The panels write down where everything is.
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
    float motionDt = 0.0f;  // the time to move things on by in this frame [s], evened out so that they glide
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
    void updateWing();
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
