#include "app/App.h"

#include <algorithm>
#include <chrono>
#include <cstdio>

#include <glad/gl.h>
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <implot.h>

#include "app/Balance.h"
#include "app/Log.h"
#include "app/Mass.h"
#include "app/Screenshot.h"
#include "app/Version.h"
#include "core/Parallel.h"
#include "platform/Paths.h"
#include "ui/Home.h"
#include "ui/Layout.h"
#include "ui/Panels.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <objbase.h>
#endif

namespace aw {
namespace {

void showFatalError(const std::string& message) {
    logError(message);
#ifdef _WIN32
    MessageBoxA(nullptr, message.c_str(), "Aerowright", MB_OK | MB_ICONERROR);
#else
    std::fprintf(stderr, "%s\n", message.c_str());
#endif
}

void glfwErrorCallback(int code, const char* description) {
    logError("GLFW error " + std::to_string(code) + ": " + description);
}

#ifndef NDEBUG
void APIENTRY glDebugCallback(GLenum, GLenum type, GLuint, GLenum severity, GLsizei, const GLchar* message, const void*) {
    if (severity == GL_DEBUG_SEVERITY_NOTIFICATION) return;
    const std::string text = std::string("OpenGL: ") + message;
    if (type == GL_DEBUG_TYPE_ERROR) logError(text); else logWarning(text);
}
#endif

}  // namespace

App::App(AppOptions options) : options_(std::move(options)) {}

// Close everything in the right order: first what uses the graphics card, then the window.
App::~App() {
    if (ctx_.curveWork) ctx_.curveWork->stop = true;
    if (imguiReady_) {
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplGlfw_Shutdown();
        ImPlot::DestroyContext();
        ImGui::DestroyContext();
    }
    ctx_.tunnel.reset();
    ctx_.scene.reset();
    ctx_.viewportBuffer.reset();
    ctx_.tunnelPicture.reset();
    ctx_.homePicture.reset();
    ctx_.flowStop = ctx_.sectionStop = true;
    if (ctx_.aeroJob.valid()) ctx_.aeroJob.wait();
    if (ctx_.flowJob.valid()) ctx_.flowJob.wait();
    if (ctx_.sectionJob.valid()) ctx_.sectionJob.wait();
    if (window_) glfwDestroyWindow(window_);
    glfwTerminate();
#ifdef _WIN32
    if (instanceMutex_) CloseHandle(static_cast<HANDLE>(instanceMutex_));
    if (comReady_) CoUninitialize();
#endif
}

// Opens the window and gets the graphics card ready (OpenGL 4.6).
bool App::initWindow() {
    glfwSetErrorCallback(glfwErrorCallback);
    if (!glfwInit()) {
        showFatalError("Could not start the window system (GLFW).");
        return false;
    }
    const bool hidden = !options_.screenshotPath.empty();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 6);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#ifndef NDEBUG
    glfwWindowHint(GLFW_OPENGL_DEBUG_CONTEXT, GLFW_TRUE);
#endif
    glfwWindowHint(GLFW_VISIBLE, hidden ? GLFW_FALSE : GLFW_TRUE);
    glfwWindowHint(GLFW_SCALE_TO_MONITOR, GLFW_TRUE);

    window_ = glfwCreateWindow(options_.width, options_.height, "Aerowright", nullptr, nullptr);
    if (!window_) {
        showFatalError("Aerowright needs a graphics card that supports OpenGL 4.6.\n\n"
                       "Update your graphics driver (Intel, NVIDIA or AMD) and try again.");
        return false;
    }
    glfwMakeContextCurrent(window_);
    if (!gladLoadGL(glfwGetProcAddress)) {
        showFatalError("Could not load OpenGL functions. Update your graphics driver and try again.");
        return false;
    }
    glfwSwapInterval(1);
    if (!hidden) glfwMaximizeWindow(window_);

#ifndef NDEBUG
    glEnable(GL_DEBUG_OUTPUT);
    glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
    glDebugMessageCallback(glDebugCallback, nullptr);
#endif

    ctx_.glRenderer = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
    ctx_.glVersion = reinterpret_cast<const char*>(glGetString(GL_VERSION));
    float xs = 1.0f, ys = 1.0f;
    glfwGetWindowContentScale(window_, &xs, &ys);
    ctx_.dpiScale = xs > 0.0f ? xs : 1.0f;
    return true;
}

// Sets up the library that draws the panels and buttons (Dear ImGui).
void App::initImGui() {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImPlot::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable | ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigWindowsMoveFromTitleBarOnly = true;
    if (options_.screenshotPath.empty() && !options_.freshLayout) {
        // The layout has a new name since the 3D editor moved to the front, so everyone gets the
        // new one once.
        iniPath_ = paths::toUtf8(paths::settingsDir() / "layout-v5.ini");
        io.IniFilename = iniPath_.c_str();
    } else {
        io.IniFilename = nullptr;  // pictures and checks always use the normal layout
    }
    if (automated()) ctx_.settings.units = options_.units;
    if (automated()) ctx_.theme = options_.lightTheme ? ThemeKind::Light : ThemeKind::Dark;
    if (options_.tunnelCase >= 0) {
        ctx_.tunnelLive = true;
        ctx_.project.tunnel.testCase = std::clamp(options_.tunnelCase, 0, 2);
        if (options_.tunnelView >= 0) ctx_.project.tunnel.sliceView = options_.tunnelView == 1 ? 1 : 0;
        ctx_.tunnelRestart = true;
    }
    ctx_.plotsTab = options_.plotsTab;
    if (options_.selectPart >= 0) ctx_.selectedPart = options_.selectPart;
    ctx_.tunnel3d = options_.tunnel3d || options_.airframeView < 0;
    if (options_.airframeView >= 0) ctx_.tunnelView = std::clamp(options_.airframeView, 0, kTunnelViewCount - 1);
    if (!options_.panel.empty()) {
        for (const auto& [name, shown] : {std::pair{ui::kResultsWindow, &ctx_.panels.results}, {ui::kPlotsWindow, &ctx_.panels.plots}, {ui::kConsoleWindow, &ctx_.panels.console}, {ui::kSpanWindow, &ctx_.panels.span}, {ui::kBalanceWindow, &ctx_.panels.balance}, {ui::kEnvelopeWindow, &ctx_.panels.envelope}, {ui::kStructureWindow, &ctx_.panels.structure}}) {
            if (options_.panel == name) *shown = true;
        }
        ctx_.focusPanel = options_.panel;
    }
    if (options_.tunnelTest >= 0) {
        ctx_.tunnelTestRequest = true;  // which test is set after the design loads
        ctx_.tunnelTestInstant = true;
    }
    ctx_.fonts = loadFonts(ctx_.dpiScale);
    applyTheme(ctx_.theme, ctx_.dpiScale, ctx_.sceneStyle);
    ImGui_ImplGlfw_InitForOpenGL(window_, true);
    ImGui_ImplOpenGL3_Init("#version 460");
    imguiReady_ = true;
}

int App::run() {
#ifdef _WIN32
    // Windows needs this for its Open and Save windows.
    comReady_ = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE));
#endif
    setUrgency(Urgency::Window);
    loadAppSettings();
    if (!initWindow()) return 2;
    initImGui();
    installFileHooks();

    ctx_.scene = std::make_unique<SceneRenderer>();
    ctx_.viewportBuffer = std::make_unique<Framebuffer>();
    if (!ctx_.scene->init(paths::executableDir() / "shaders")) {
        logError("3D view unavailable: shaders failed to load (see messages above).");
    }
    ctx_.tunnelPicture = std::make_unique<ModelPicture>();
    ctx_.homePicture = std::make_unique<ModelPicture>();
    if (!ctx_.tunnelPicture->init(paths::executableDir() / "shaders") || !ctx_.homePicture->init(paths::executableDir() / "shaders")) {
        logError("Tunnel picture unavailable: shaders failed to load (see messages above).");
    }

    logInfo(std::string("Aerowright ") + AEROWRIGHT_VERSION + " started.");
    logInfo("Graphics: " + ctx_.glRenderer + ", OpenGL " + ctx_.glVersion);
    if (!automated()) {
        logInfo("Saves: " + paths::toUtf8(paths::savesDir()));
        checkForRecovery();
    }
    if (!options_.openFile.empty()) openProject(options_.openFile);
    // Start on the home screen, unless a design was opened.
    ctx_.showHome = options_.home || (!automated() && ctx_.settings.showHomeAtStart && options_.openFile.empty());
    ctx_.homeCard = std::min(options_.homeCard, 3);
    if (options_.templateIndex != 1000) {
        ctx_.project = makeDesign(options_.templateIndex);
        if (options_.addWing && ctx_.project.firstBody()) ctx_.project.parts.push_back(makeWingFor(ctx_.project));
        if (auto code = parseNaca4(options_.naca)) {
            for (Part& part : ctx_.project.parts) {
                if (part.kind == PartKind::Wing) part.airfoil = *code;
            }
        }
        for (std::size_t i = 0; options_.addWing && i < ctx_.project.parts.size(); ++i) {
            if (ctx_.project.parts[i].kind != PartKind::Wing) continue;
            fitJetsToWing(ctx_.project, static_cast<int>(i));
            break;
        }
        if (options_.angle < 1e8) ctx_.project.conditions.angleOfAttack = options_.angle;
        if (options_.tunnelCase >= 0) ctx_.project.tunnel.testCase = std::clamp(options_.tunnelCase, 0, 2);
        ctx_.resetHistory();
        if (options_.selectPart >= 0) ctx_.selectedPart = options_.selectPart;
        ctx_.projectChanged = true;
        ctx_.fitCameraRequested = true;
    }
    if (options_.tunnelTest >= 0) ctx_.project.tunnel.testWhat = std::clamp(options_.tunnelTest, 0, 2);
    ctx_.homeStartKind = options_.homeCard >= 4 ? options_.homeCard - 4 : -1;
    if (options_.guideTab >= 0) {
        ctx_.showHome = false;
        ctx_.showGuide = true;
        ctx_.guideTab = std::min(options_.guideTab, 1);
    }
    if (options_.tutorialStep >= 0) {
        ctx_.showHome = false;
        ctx_.tutorialStep = std::min(options_.tutorialStep, ui::kTutorialSteps - 1);
    }

    // For pictures: draw into this instead of on the screen.
    std::unique_ptr<Framebuffer> capture;
    int framesLeft = options_.screenshotFrames;

    auto last = std::chrono::steady_clock::now();
    while (!ctx_.exitRequested) {
        glfwPollEvents();
        if (glfwWindowShouldClose(window_)) {
            // Closing the window works like File > Exit, so it asks about unsaved changes.
            glfwSetWindowShouldClose(window_, GLFW_FALSE);
            if (automated()) break;
            ctx_.fileRequest = FileAction::Exit;
        }
        int fbW = 0, fbH = 0;
        glfwGetFramebufferSize(window_, &fbW, &fbH);
        if (fbW == 0 || fbH == 0) {  // minimised
            glfwWaitEvents();
            continue;
        }
        const auto now = std::chrono::steady_clock::now();
        ctx_.frameMs = 0.9f * ctx_.frameMs + 0.1f * std::chrono::duration<float, std::milli>(now - last).count();
        last = now;

        frame();

        const bool capturing = !options_.screenshotPath.empty();
        if (capturing) {
            if (!capture) capture = std::make_unique<Framebuffer>();
            capture->resize(fbW, fbH, 1);
            capture->bind();
        } else {
            Framebuffer::unbind();
        }
        glViewport(0, 0, fbW, fbH);
        glClearColor(0.1f, 0.1f, 0.1f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        if (capturing && --framesLeft <= 0) {
            glBindFramebuffer(GL_READ_FRAMEBUFFER, capture->resolvedFramebuffer());
            const bool ok = saveFramebufferPng(options_.screenshotPath, fbW, fbH);
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            capture.reset();
            return ok ? 0 : 3;
        }
        if (!capturing && ctx_.screenshotRequested) {
            ctx_.screenshotRequested = false;
            saveScreenshotOfBackBuffer();
        }
        glfwSwapBuffers(window_);
    }
    return 0;
}

void App::saveScreenshotOfBackBuffer() {
    int w = 0, h = 0;
    glfwGetFramebufferSize(window_, &w, &h);
    const auto file = newScreenshotPath();
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glReadBuffer(GL_BACK);
    if (saveFramebufferPng(file, w, h)) {
        logInfo("Screenshot saved: " + paths::toUtf8(file));
    } else {
        logError("Could not save screenshot to " + paths::toUtf8(file));
    }
}

// The lift and drag behind the flight numbers and the balance. It takes about 35 calculations, too
// slow for every frame, so it runs in the background when the design changes.
void App::updatePolar() {
    if (ctx_.polarJob.valid() && ctx_.polarJob.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        ctx_.polar = ctx_.polarJob.get();
        ctx_.polarKey = ctx_.polarJobKey;
    }
    if (ctx_.polarJob.valid() || !ctx_.project.hasLiftingPart()) return;
    const auto& c = ctx_.project.conditions;
    char buf[96];
    std::snprintf(buf, sizeof(buf), "|%.3g|%.0f|%.1f", c.airspeed, c.altitude, c.temperatureOffset);
    const std::string key = ctx_.aeroModel.shapeKey() + buf;
    if (key == ctx_.polarKey) return;
    ctx_.polarJobKey = key;
    const aero::FlowConditions flow = ctx_.aeroModel.conditions(ctx_.project, ctx_.results);
    if (automated()) {  // screenshots: have it straight away
        ctx_.polar = computePolar(ctx_.aeroModel, flow);
        ctx_.polar.tail = tailEffect(ctx_.project, flow);
        addLowestLift(ctx_.polar, ctx_.aeroModel, flow);
        ctx_.polarKey = key;
        return;
    }
    ctx_.polarJob = std::async(std::launch::async, [model = ctx_.aeroModel, project = ctx_.project, flow] {
        setUrgency(Urgency::Background);
        DragPolar polar = computePolar(model, flow);
        polar.tail = tailEffect(project, flow);
        addLowestLift(polar, model, flow);
        return polar;
    });
}

// The graphs beside the tunnel. They are worked out in the background, a rough curve first. While
// something is being dragged, each rough curve is shown before the next one starts.
void App::updateCurve() {
    constexpr int kPoints = 105;  // -4 to 22 degrees in quarters of a degree
    const auto& c = ctx_.project.conditions;
    const TunnelSettings& ts = ctx_.project.tunnel;
    const int w = std::clamp(ts.testWhat, 0, 2);
    char buf[160];
    std::snprintf(buf, sizeof(buf), "|%d|%.6g|%.6g|%.6g|%.6g|%.6g|%.4g", w, ts.testFrom[w], ts.testTo[w], w == 0 ? 0.0 : c.angleOfAttack,
                  w == 1 ? 0.0 : c.airspeed, w == 2 ? 0.0 : c.altitude, c.temperatureOffset);
    ctx_.curveKeyNow = ctx_.aeroModel.shapeKey() + buf;

    if (ctx_.curveJob.valid()) {
        if (ctx_.curveJobKey != ctx_.curveKeyNow) ctx_.curveWork->stop = true;
        const bool finished = ctx_.curveJob.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
        {
            const std::lock_guard<std::mutex> hold(ctx_.curveWork->lock);
            if (ctx_.curveWork->ready) ctx_.curve = std::move(*ctx_.curveWork->ready);
            ctx_.curveWork->ready.reset();
        }
        if (!finished) return;
        ctx_.curveKey = ctx_.curveJob.get() ? ctx_.curveJobKey : "";
    }
    if (!ctx_.panels.graphs || ctx_.showHome || ctx_.project.empty() || ctx_.tunnelTest.running() || ctx_.curveKeyNow == ctx_.curveKey) return;
    TunnelTest next;
    next.start(ctx_.project, ctx_.aeroModel.conditions(ctx_.project, ctx_.results), ctx_.results.geometry.meanAeroChord, kPoints);
    ctx_.curveJobKey = ctx_.curveKeyNow;
    ctx_.curveWork = std::make_shared<AppContext::CurveWork>();
    ctx_.curveJob = std::async(std::launch::async, [model = ctx_.aeroModel, next, work = ctx_.curveWork] {
        return next.runCurve(model, work->stop, [&](const TunnelTest& points) {
            const std::lock_guard<std::mutex> hold(work->lock);
            work->ready = points;
        });
    });
    if (automated()) ctx_.curveJob.wait();  // screenshots: picked up on the next frame
}

// The stress and bend of the main wing, and the design drawn with it bent. Quick enough for every
// frame.
void App::updateWing() {
    auto& w = ctx_.wing;
    Project& p = ctx_.project;
    static int meshDone = -1, sceneMesh = -1, sceneWing = -2;
    static float scaleDone = 1.0f;
    static std::vector<double> drawnDone, stressDone;
    w.active = false;
    if (std::none_of(p.parts.begin(), p.parts.end(), [](const Part& q) { return q.kind == PartKind::Wing; })) p.spar.cap = 0.0;  // the next wing gets its own size
    if (p.kind == DesignKind::Airframe && p.mass > 0.0 && ctx_.polar.ok && ctx_.polar.wingLoad.ok) {
        const bool settled = !ctx_.polarJob.valid() && !ctx_.projectChanged;
        if (p.spar.cap <= 0.0 && settled) {
            p.spar.cap = fittingCap(p, ctx_.polar.wingLoad);
            if (p.spar.cap <= 0.0) p.spar.cap = thickestCap(p);  // nothing that fits holds; the panel says so
        }
        w.spar = wingSpar(p);
        w.strength = wingStrength(w.spar, p, ctx_.polar.wingLoad);
        w.bend = bendWing(w.spar, p, ctx_.tunnelTest.running() ? ctx_.tunnelTest.currentResult() : ctx_.aero);
        w.active = w.bend.ok;
    } else {
        w.spar = {};
        w.strength = {};
        w.bend = {};
    }
    if (w.active) {
        const std::vector<double>& to = w.bend.shape.angle;
        if (w.drawn.size() != to.size()) w.drawn = to;
        const double step = automated() ? 1.0 : 1.0 - std::exp(-std::min(static_cast<double>(ImGui::GetIO().DeltaTime), 0.1) / 0.08);
        for (std::size_t i = 0; i < to.size(); ++i) {
            w.drawn[i] += step * (to[i] - w.drawn[i]);
            if (std::abs(w.drawn[i] - to[i]) < 1e-7) w.drawn[i] = to[i];
        }
        const bool seen = ctx_.tunnelShown || (ctx_.editorShown && w.onScreen);
        if (seen && (meshDone != ctx_.meshRevision || scaleDone != w.scale || drawnDone != w.drawn || stressDone != w.bend.stress)) {
            meshDone = ctx_.meshRevision;
            scaleDone = w.scale;
            drawnDone = w.drawn;
            stressDone = w.bend.stress;
            WingBend shown = w.bend;
            shown.shape.angle = w.drawn;
            w.mesh = bentMesh(ctx_.results, p, w.spar, shown, w.scale);
            w.colours = stressColours(ctx_.results, p, w.spar, w.bend);
            ++w.revision;
        }
        if (w.mesh.positions.size() != ctx_.results.wingMesh.positions.size()) w.active = false;  // not worked out yet
    }
    // The 3D editor shows it while the Structure panel is in front.
    const int wing = w.active && w.onScreen ? 4 * w.revision + (w.bent ? 1 : 0) + (w.coloured ? 2 : 0) : -1;
    if (ctx_.scene && (sceneMesh != ctx_.meshRevision || sceneWing != wing)) {
        sceneMesh = ctx_.meshRevision;
        sceneWing = wing;
        ctx_.scene->setMesh(wing >= 0 && w.bent ? w.mesh : ctx_.results.wingMesh, wing >= 0 && w.coloured ? &w.colours : nullptr);
    }
}

void App::frame() {
    processFileRequests();
    autosaveTick();
    if (ctx_.projectChanged) {
        syncMounts(ctx_.project);  // engines follow the wings they hang from
        updateMass(ctx_.project);
        ProjectResults next = evaluate(ctx_.project);
        const Mesh &was = ctx_.results.wingMesh, &is = next.wingMesh;
        const bool sameMesh = was.positions == is.positions && was.normals == is.normals && was.indices == is.indices &&
                              was.edgeLines == is.edgeLines && ctx_.results.partTriangles == next.partTriangles;
        ctx_.results = std::move(next);
        if (!sameMesh) {
            if (ctx_.scene) ctx_.scene->setMesh(ctx_.results.wingMesh);
            ++ctx_.meshRevision;
        }
        const std::string shape = ctx_.aeroModel.shapeKey();
        ctx_.aeroModel.prepare(ctx_.project);
        if (shape == ctx_.aeroModel.shapeKey() && ctx_.aero.ok && !automated()) {
            ctx_.aeroWanted = true;
        } else {  // another shape: everything on the screen needs its result now
            if (ctx_.aeroJob.valid()) ctx_.aeroJob.get();
            ctx_.aeroWanted = false;
            ctx_.aeroJobModel.reset();
            ctx_.aero = ctx_.aeroModel.solve(ctx_.aeroModel.conditions(ctx_.project, ctx_.results), 8);
            ++ctx_.aeroRevision;
        }
        ctx_.projectChanged = false;
    }
    if (ctx_.aeroJob.valid() && ctx_.aeroJob.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        ctx_.aero = ctx_.aeroJob.get();
        ++ctx_.aeroRevision;
    }
    if (ctx_.aeroWanted && !ctx_.aeroJob.valid()) {
        ctx_.aeroWanted = false;
        if (!ctx_.aeroJobModel) ctx_.aeroJobModel = std::make_shared<const AeroModel>(ctx_.aeroModel);
        ctx_.aeroJob = std::async(std::launch::async, [model = ctx_.aeroJobModel, flow = ctx_.aeroModel.conditions(ctx_.project, ctx_.results)] {
            setUrgency(Urgency::Window);
            return model->solve(flow, 4);
        });
    }
    updatePolar();
    updateCurve();
    if (ctx_.tunnelTestRequest) {
        ctx_.tunnelTestRequest = false;
        ctx_.tunnelTestKey = ctx_.curveKeyNow;
        ctx_.tunnelTest.start(ctx_.project, ctx_.aeroModel.conditions(ctx_.project, ctx_.results), ctx_.results.geometry.meanAeroChord);
        ctx_.tunnelTestStart = glfwGetTime();
        if (ctx_.tunnelTestInstant) ctx_.tunnelTest.runAll(ctx_.aeroModel);
        ctx_.tunnelTestInstant = false;
    }
    if (ctx_.tunnelTest.running()) ctx_.tunnelTest.advance(ctx_.aeroModel, glfwGetTime() - ctx_.tunnelTestStart);
    updateWing();
    if (!ctx_.results.wingMesh.positions.empty() &&
        (ctx_.boundsRevision != ctx_.meshRevision || ctx_.fitCameraRequested || ctx_.fitCameraSmoothly)) {
        ctx_.boundsRevision = ctx_.meshRevision;
        glm::vec3 lo(1e9f), hi(-1e9f);
        for (const auto& p : ctx_.results.wingMesh.positions) {
            lo = glm::min(lo, p);
            hi = glm::max(hi, p);
        }
        const glm::vec3 centre = 0.5f * (lo + hi);
        const float radius = 0.5f * glm::length(hi - lo);
        ctx_.camera.setSubject(centre, radius);
        if (ctx_.fitCameraRequested) ctx_.camera.fit(centre, radius);
        else if (ctx_.fitCameraSmoothly) ctx_.camera.fit(centre, radius, true);
        ctx_.fitCameraRequested = ctx_.fitCameraSmoothly = false;
    }
    ctx_.camera.update(std::min(0.05f, 0.001f * ctx_.frameMs));
    if (ctx_.themeChanged) {
        applyTheme(ctx_.theme, ctx_.dpiScale, ctx_.sceneStyle);
        ctx_.themeChanged = false;
        ctx_.settingsChanged = true;
    }

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    if (automated() && !(options_.mouse.empty() && options_.keys.empty())) {
        // For pictures: one click or drag every 14 frames.
        static int frame = 0;
        const int at = frame - 8, step = at / 14, part = at % 14;
        ++frame;
        if (at >= 0 && step < static_cast<int>(options_.mouse.size())) {
            const auto& m = options_.mouse[static_cast<std::size_t>(step)];
            const float f = std::clamp((static_cast<float>(part) - 3.0f) / 5.0f, 0.0f, 1.0f);
            ImGuiIO& io = ImGui::GetIO();
            io.AddMousePosEvent(m[0] + f * (m[2] - m[0]), m[1] + f * (m[3] - m[1]));
            if (part == 2) io.AddMouseButtonEvent(0, true);
            if (part == 9) io.AddMouseButtonEvent(0, false);
        }
        const int after = at - 14 * static_cast<int>(options_.mouse.size());
        ImGuiIO& io = ImGui::GetIO();
        if (after == 12 && options_.wheel != 0.0f) io.AddMouseWheelEvent(0.0f, options_.wheel);
        if (after == 2 && !options_.typed.empty()) io.AddInputCharactersUTF8(options_.typed.c_str());
        if (after == 6 && !options_.typed.empty()) io.AddKeyEvent(ImGuiKey_Enter, true);
        if (after == 8 && !options_.typed.empty()) io.AddKeyEvent(ImGuiKey_Enter, false);
        // For pictures: one key every 12 frames.
        const int key = after - 16;
        if (key >= 0 && key / 12 < static_cast<int>(options_.keys.size()) && (key % 12 == 0 || key % 12 == 3)) {
            const std::string& name = options_.keys[static_cast<std::size_t>(key / 12)];
            const bool down = key % 12 == 0;
            if (name.find("Ctrl+") != std::string::npos) io.AddKeyEvent(ImGuiMod_Ctrl, down);
            if (name.find("Shift+") != std::string::npos) io.AddKeyEvent(ImGuiMod_Shift, down);
            const std::string last = name.substr(name.rfind('+') + 1);
            for (int k = ImGuiKey_NamedKey_BEGIN; k < ImGuiKey_NamedKey_END; ++k) {
                if (last == ImGui::GetKeyName(static_cast<ImGuiKey>(k))) io.AddKeyEvent(static_cast<ImGuiKey>(k), down);
            }
        }
    }
    ImGui::NewFrame();
    {
        // Frames don't take exactly equally long, which would make moving dots shake. So move by the
        // usual time of a frame, and catch up with the clock little by little.
        static float usual = 1.0f / 60.0f, behind = 0.0f;
        const float took = std::min(ImGui::GetIO().DeltaTime, 0.1f);
        usual += 0.1f * (took - usual);
        behind += took - usual;
        ctx_.motionDt = std::clamp(usual + 0.1f * behind, 0.0f, 0.05f);
        behind = std::clamp(behind - 0.1f * behind, -0.1f, 0.1f);
    }
    drawMainWindow();
    ImGui::Render();

    // The home screen shows no design, so there is no name in the title. A "*" means unsaved
    // changes.
    const std::string title =
        ctx_.showHome ? "Aerowright" : ctx_.project.name + (ctx_.projectDirty ? " *" : "") + "  -  Aerowright " + AEROWRIGHT_VERSION;
    static std::string lastTitle;
    if (title != lastTitle) {
        glfwSetWindowTitle(window_, title.c_str());
        lastTitle = title;
    }
}

void App::drawMainWindow() {
    if (!ctx_.showHome) ui::handleShortcuts(ctx_);
    ctx_.editorShown = ctx_.tunnelShown = ctx_.editorActive = false;  // the panels say so again below
    if (ctx_.tunnelRestart) {
        ctx_.tunnelRestart = false;
        ctx_.tunnel.reset();
        ctx_.tunnelError.clear();
        const TunnelSettings& ts = ctx_.project.tunnel;
        const auto shaders = paths::executableDir() / "shaders";
        if (ts.testCase == 2 && ctx_.project.empty()) {
            ctx_.tunnelError = "Add a wing first: the design is empty.";
        } else if (ts.testCase == 2) {
            if (ctx_.projectChanged) {  // the shape has to be up to date
                ctx_.results = evaluate(ctx_.project);
                if (ctx_.scene) ctx_.scene->setMesh(ctx_.results.wingMesh);
                ++ctx_.meshRevision;  // (the lift and drag follow in the next frame)
            }
            lbm::ShapeTunnelSetup setup;
            setup.angleOfAttack = ctx_.project.conditions.angleOfAttack;
            setup.pivot = ctx_.project.main().position + glm::dvec3(0.25 * ctx_.project.main().wing.rootChord, 0.0, 0.0);
            setup.airspeed = ctx_.project.conditions.airspeed;
            setup.density = ctx_.results.air.density;
            setup.kinematicViscosity = ctx_.results.air.kinematicViscosity;
            setup.referenceArea = ctx_.results.referenceArea;
            // When both halves are the same, simulate only one.
            setup.halfModel = std::all_of(ctx_.project.parts.begin(), ctx_.project.parts.end(), [](const Part& p) { return p.mirror; });
            setup.cellBudget = ts.cellsPerDiameter == 40 ? 12'000'000 : 4'000'000;
            const double t0 = glfwGetTime();
            ctx_.tunnel = TunnelSession::startShape(ctx_.results.wingMesh, setup, shaders, ctx_.tunnelError);
            if (ctx_.tunnel) {
                const auto& run = ctx_.tunnel->shape();
                const auto& d = run.domain;
                logInfo("Wind tunnel: wing in " + std::to_string(d.nx()) + " x " + std::to_string(d.ny()) + " x " + std::to_string(d.nz()) +
                        " cells (" + std::to_string(run.triangles) + " triangles), set up in " +
                        std::to_string(static_cast<int>(1000.0 * (glfwGetTime() - t0))) + " ms.");
            }
            ctx_.tunnelDesign = designKey(ctx_.project);
            ctx_.tunnelStale = false;
            ctx_.tunnelLiftEstimate = roughWingLift(ctx_.project, ctx_.results.geometry);
        } else {
            ctx_.tunnel = TunnelSession::startCylinder(ts.testCase == 0 ? lbm::CylinderCase::Dfg2D1 : lbm::CylinderCase::Dfg2D2,
                                                       ts.cellsPerDiameter, shaders, ctx_.tunnelError);
        }
        if (!ctx_.tunnel) logError("Wind tunnel: " + ctx_.tunnelError);
    }
    if (ctx_.tunnel && ctx_.showTunnel && ctx_.tunnelLive) {
        ctx_.tunnel->advance();
        // Live air shows speed, seen from the side, with flow lines.
        ctx_.tunnel->updatePicture(0, 0, ctx_.project.tunnel.slicePosition, false, true);
        if (ctx_.tunnel->isShape() && !ctx_.tunnelStale && ctx_.projectDirty) ctx_.tunnelStale = designKey(ctx_.project) != ctx_.tunnelDesign;
    }
    if (ctx_.showHome) {
        ui::drawHome(ctx_);
    } else {
        ui::drawMenuBar(ctx_);
        ui::drawStatusBar(ctx_);
        static int sinceArranged = 100;  // in frames
        sinceArranged = ui::dockSpaceWithDefaultLayout(ctx_.resetLayoutRequested) ? 0 : sinceArranged + 1;
        ctx_.resetLayoutRequested = false;

        if (ctx_.panels.airframe) ui::drawAirframePanel(ctx_);
        else ctx_.wholeSelected = false;  // its highlight can't be seen
        if (ctx_.panels.properties) ui::drawPropertiesPanel(ctx_);
        // The order of the tabs: the editor, then the tunnel; the tests, then the rest.
        if (ctx_.panels.viewport) ui::drawViewportPanel(ctx_);
        if (ctx_.showTunnel) ui::drawTunnelPanel(ctx_);
        if (ctx_.panels.graphs) ui::drawGraphsPanel(ctx_);
        if (ctx_.panels.balance) ui::drawBalancePanel(ctx_);
        else ctx_.balanceShown = false;
        if (ctx_.panels.envelope) ui::drawEnvelopePanel(ctx_);
        if (ctx_.panels.structure) ui::drawStructurePanel(ctx_);
        else ctx_.wing.onScreen = false;
        if (ctx_.panels.span) ui::drawSpanPanel(ctx_);
        if (ctx_.panels.results) ui::drawResultsPanel(ctx_);
        if (ctx_.panels.plots) ui::drawPlotsPanel(ctx_);
        if (ctx_.panels.console) ui::drawConsolePanel(ctx_);
        // After a new layout: put these two in front, once they exist.
        if (sinceArranged == 3) ImGui::SetWindowFocus(ui::kGraphsWindow);
        if (sinceArranged == 5) ImGui::SetWindowFocus(ui::kViewportWindow);
        if (sinceArranged > 5 && ctx_.focusTests) {  // first, so the panel below ends up in front
            ImGui::SetWindowFocus(ui::kGraphsWindow);
            ctx_.focusTests = false;
        } else if (sinceArranged > 5 && !ctx_.focusPanel.empty() && ImGui::FindWindowByName(ctx_.focusPanel.c_str()) != nullptr) {
            ImGui::SetWindowFocus(ctx_.focusPanel.c_str());
            ctx_.focusPanel.clear();
        }
        ui::drawGuide(ctx_);
        ui::drawTutorial(ctx_);
    }
    ui::drawDialogs(ctx_);
    // An edit is finished once nothing is being dragged or typed into.
    if (ctx_.editPending && !ctx_.nudging && !ImGui::IsAnyItemActive() && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) ctx_.commitEdit();
}

}  // namespace aw
