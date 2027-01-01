# Building Aerowright

## Build and test

Needs CMake 3.25+, Ninja and a C++20 compiler (tested with MinGW-w64 GCC 16). CMake downloads the libraries.

```powershell
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
.\build\debug\Aerowright.exe
```

## Accuracy checks

To rebuild the [validation page](https://aerowright.dev/validation) (needs Python and matplotlib):

```powershell
cmake --build --preset release --target aerowright_accuracy
cmd /c "build\release\tests\aerowright_accuracy.exe > build\curves.json"
python tools\make-validation-page.py
```

To check live air (needs a graphics card):

```powershell
.\build\release\Aerowright.exe --validate lbm --out build\validation
```

## Make the download zip

```powershell
powershell -ExecutionPolicy Bypass -File packaging\package.ps1
```

Builds, runs the tests and writes `dist\Aerowright-<version>-win64.zip`.

The documentation is built with `python tools\make-documentation.py` (needs typst, pypdf, pymupdf and Pillow).

## Command line

| Option | What it does |
|---|---|
| `design.awproj` | Open a design |
| `--validate lbm` | Check live air against published results. `src/app/Validate.h` lists the other suites |
| `--out folder` | Where `--validate` writes its report |
| `--screenshot out.png` | Save a picture without showing a window, then exit |
| `--size 1600x900` | Window size, with `--screenshot` |
| `--frames 10` | Frames to run before the picture |
| `--template N` | Start from example design N |
| `--theme dark` | Start in the dark theme |
| `--fresh-layout` | Ignore the saved window layout |

The rest are in `src/main.cpp`.

## Layout

```
src/core/         constants, units, standard atmosphere
src/geometry/     airfoils, wing and body meshes
src/solvers/aero/ airfoil section and vortex lattice
src/solvers/lbm/  live air, on the CPU and the GPU
src/solvers/structure/  wing bending
src/render/       OpenGL: shaders, camera, scene, pictures
src/ui/           home screen, panels, theme
src/app/          main loop, designs, files, settings, timed tests, validation
src/platform/     Windows paths, file writing, Open and Save windows
shaders/          GLSL, shipped next to the .exe
tests/            Catch2 tests and published data
tools/            scripts for the documentation, the website and checking the example designs
docs/             source of the documentation, and the pictures in the README
website/          the website, aerowright.dev
packaging/        zip script and the README in the zip
third_party/      generated OpenGL loader (glad)
```

## Conventions

- SI units inside. Converted only for display.
- Axes: +x downstream, +y right, +z up.
- Files are saved in `saves` next to the .exe, or in `Documents\Aerowright` if that folder is locked.
- Designs (`.awproj`) are zips holding `project.json`.

## Other licenses

- `tests/data/naca2415_uiuc*.csv`: UIUC Low-Speed Airfoil Test program (M. Selig, University of Illinois), license in `tests/data/uiuc`.
- Source Sans 3, the website's font: license in `website/fonts`.
