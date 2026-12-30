// Aerowright entry point.
//
// Command line:
//   Aerowright.exe                         normal start
//   Aerowright.exe design.awproj           open a project (also how "Open with" passes it)
//   Aerowright.exe --screenshot out.png    render the default view hidden, save it, exit
//          [--size 1600x900] [--frames 10]
//   Aerowright.exe --tunnel 1              open the wind tunnel and start a case (0 = Re 20, 1 = Re 100, 2 = my wing)
//          [--tunnel-view side|top]      (wing picture)
//   Aerowright.exe --airframe-view 2       the Airframe tunnel seen from: 0 left, 1 right, 2 top, 3 bottom, 4 nose, 5 back
//   Aerowright.exe --tunnel-test angle     open the wind tunnel and run a whole timed test (angle, speed or altitude)
//   Aerowright.exe --fresh-layout          ignore the saved window layout this time
//   Aerowright.exe --theme light           start in the light theme
//   Aerowright.exe --home                  screenshots: show the home menu
//   Aerowright.exe --guide 1               screenshots: open the guide (0 every value, 1 tips)
//   Aerowright.exe --tutorial 3            screenshots: show tutorial step 3
//   Aerowright.exe --validate lbm          run the particle tunnel checks, write a report, exit
//          [--out folder] [--lattice-speed 0.02]  (exit code 0 only if every check passed; see app/Validate.h)

#include <array>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "app/App.h"
#include "app/Validate.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>

// Ask laptops with two graphics cards to use the faster one.
extern "C" {
__declspec(dllexport) unsigned long NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

namespace {

// Read the command line so that any letters work in file names.
std::vector<std::string> arguments(int argc, char** argv) {
    std::vector<std::string> out;
#ifdef _WIN32
    (void)argc;
    (void)argv;
    int count = 0;
    LPWSTR* wide = CommandLineToArgvW(GetCommandLineW(), &count);
    for (int i = 1; wide && i < count; ++i) {
        const int n = WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, nullptr, 0, nullptr, nullptr);
        std::string s(static_cast<std::size_t>(n > 0 ? n - 1 : 0), '\0');
        if (n > 1) WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, s.data(), n, nullptr, nullptr);
        out.push_back(std::move(s));
    }
    LocalFree(wide);
#else
    for (int i = 1; i < argc; ++i) out.emplace_back(argv[i]);
#endif
    return out;
}

}  // namespace

int main(int argc, char** argv) {
    aw::AppOptions options;
    aw::ValidateOptions validate;
    bool validating = false;
    const auto args = arguments(argc, argv);
    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string& a = args[i];
        const bool hasValue = i + 1 < args.size();
        if (a == "--screenshot" && hasValue) {
            const std::string& v = args[++i];
            options.screenshotPath = std::filesystem::path(std::u8string(v.begin(), v.end()));
        } else if (a == "--size" && hasValue) {
            int w = 0, h = 0;
            if (std::sscanf(args[++i].c_str(), "%dx%d", &w, &h) == 2 && w > 0 && h > 0) {
                options.width = w;
                options.height = h;
            }
        } else if (a == "--frames" && hasValue) {
            options.screenshotFrames = std::max(1, std::atoi(args[++i].c_str()));
        } else if (a == "--theme" && hasValue) {
            options.lightTheme = args[++i] == "light";
        } else if (a == "--tunnel-view" && hasValue) {
            options.tunnelView = args[++i] == "top" ? 1 : 0;
        } else if (a == "--home") {
            options.home = true;
        } else if (a == "--template" && hasValue) {  // screenshots: start from designTemplates()[N] (-1/-2 blank)
            options.templateIndex = std::stoi(args[++i]);
            options.addWing = false;
        } else if (a == "--template-wing" && hasValue) {  // the same, plus the suggested wing
            options.templateIndex = std::stoi(args[++i]);
            options.addWing = true;
        } else if (a == "--home-card" && hasValue) {  // screenshots: 1 help, 2 settings, 3 start, 4 start > airfoil, 5 start > airframe
            options.home = true;
            options.homeCard = std::stoi(args[++i]);
        } else if (a == "--tutorial" && hasValue) {
            options.tutorialStep = std::stoi(args[++i]);
        } else if (a == "--validate" && hasValue) {
            validating = true;
            validate.suite = args[++i];
        } else if (a == "--lattice-speed" && hasValue) {
            validate.latticeSpeed = std::atof(args[++i].c_str());
        } else if (a == "--wing" && hasValue) {
            validate.wing = std::atoi(args[++i].c_str());
        } else if (a == "--cells" && hasValue) {
            validate.cells = static_cast<std::size_t>(std::max(1000L, std::atol(args[++i].c_str())));
        } else if (a == "--pitch" && hasValue) {
            validate.pitch = std::atof(args[++i].c_str());
        } else if (a == "--out" && hasValue) {
            const std::string& v = args[++i];
            validate.outDir = std::filesystem::path(std::u8string(v.begin(), v.end()));
        } else if (a == "--tunnel-test" && hasValue) {
            const std::string what = args[++i];
            options.tunnelTest = what == "speed" || what == "airspeed" ? 1 : what == "altitude" ? 2 : 0;
        } else if (a == "--click" && hasValue) {  // screenshots: "x,y" clicks, "x,y,x2,y2" drags; can be repeated
            std::array<float, 4> m{};
            const int got = std::sscanf(args[++i].c_str(), "%f,%f,%f,%f", &m[0], &m[1], &m[2], &m[3]);
            if (got == 2) m[2] = m[0], m[3] = m[1];
            if (got == 2 || got == 4) options.mouse.push_back(m);
        } else if (a == "--type" && hasValue) {  // screenshots: type this after the clicks, then Enter
            options.typed = args[++i];
        } else if (a == "--keys" && hasValue) {  // screenshots: "Ctrl+C", then the next; can be repeated
            options.keys.push_back(args[++i]);
        } else if (a == "--wheel" && hasValue) {  // screenshots: turn the wheel after the clicks
            options.wheel = std::strtof(args[++i].c_str(), nullptr);
        } else if (a == "--tunnel-3d") {
            options.tunnel3d = true;
        } else if (a == "--panel" && hasValue) {  // screenshots: open this panel, by the name on its tab
            options.panel = args[++i];
        } else if (a == "--guide" && hasValue) {
            options.guideTab = std::atoi(args[++i].c_str());
        } else if (a == "--airframe-view" && hasValue) {
            options.airframeView = std::atoi(args[++i].c_str());
        } else if (a == "--plots" && hasValue) {
            options.plotsTab = std::atoi(args[++i].c_str());
        } else if (a == "--naca" && hasValue) {
            options.naca = args[++i];
        } else if (a == "--units" && hasValue) {  // kt,ft
            const std::string both = args[++i];
            const std::size_t comma = both.find(',');
            aw::parseSpeedUnit(both.substr(0, comma), options.units.speed);
            if (comma != std::string::npos) aw::parseHeightUnit(both.substr(comma + 1), options.units.height);
        } else if (a == "--angle" && hasValue) {
            options.angle = std::atof(args[++i].c_str());
        } else if (a == "--select" && hasValue) {
            options.selectPart = std::atoi(args[++i].c_str());
        } else if (a == "--tunnel" && hasValue) {
            options.tunnelCase = std::atoi(args[++i].c_str());
        } else if (a == "--fresh-layout") {
            options.freshLayout = true;
        } else if (!a.starts_with("--")) {
            options.openFile = std::filesystem::path(std::u8string(a.begin(), a.end()));
        }
    }
    if (validating) return aw::runValidation(validate);
    aw::App app(options);
    return app.run();
}
