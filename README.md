# Aerowright

Wind tunnel simulator for airfoils and airframes. For Windows, written in C++20 with OpenGL 4.6.

[Download](https://aerowright.dev/download) · [Handbook](https://aerowright.dev/handbook) · [Documentation](https://aerowright.dev/documentation) · [Validation](https://aerowright.dev/validation)

![A light plane in the wind tunnel, with its lift and drag graphs](website/images/tunnel.webp)

## What it does

- **Wind tunnel:** the air and pressure around a wing or a whole airframe at any airspeed, pitch and altitude.
- **Numbers and graphs:** lift, drag, lift / drag and stall, recalculated as the design or the wind changes.
- **Performance:** stall speed, top speed, climb and the pitch for level flight, from the mass and engines.
- **Timed tests:** sweeps of pitch, airspeed or altitude, exported as CSV or JSON.
- **3D editor:** wings, tails, fins, bodies and engines, typed in or dragged. 24 example designs are included.
- **Live air:** a separate simulation of the air moving around a wing, on the graphics card.

![Surface pressure and streamlines on a flying wing](website/images/flying-wing.webp)

The [documentation](https://aerowright.dev/documentation) covers every control, the method and the limits of the results.

## Method

| Part | Method |
|---|---|
| Air | U.S. Standard Atmosphere 1976, Sutherland viscosity |
| Airfoil section | Hess-Smith panel method coupled to a boundary layer (Thwaites, Michel, Head) |
| Wing and airframe | Vortex lattice, with the section's drag and stall on every strip |
| Live air | Lattice Boltzmann (D3Q19, regularized collision) in an OpenGL compute shader |

The solvers are written from scratch in this repository.

## Accuracy

The [validation page](https://aerowright.dev/validation) compares lift and drag with published wind tunnel tests and gives the differences.
The same comparisons run as tests (`tests/test_accuracy.cpp`). To rebuild the page (needs Python and matplotlib):

```powershell
cmake --build --preset release --target aerowright_accuracy
cmd /c "build\release\tests\aerowright_accuracy.exe > build\curves.json"
python tools\make-validation-page.py
```

Live air is checked against published cylinder, sphere and airfoil results. This needs a graphics card and writes a report:

```powershell
.\build\release\Aerowright.exe --validate lbm --out build\validation
```

## Build

Needs CMake 3.25+, Ninja and a C++20 compiler (tested with MinGW-w64 GCC 16).
Libraries are downloaded automatically the first time CMake runs.

```powershell
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
.\build\debug\Aerowright.exe
```

## Make the download zip

```powershell
powershell -ExecutionPolicy Bypass -File packaging\package.ps1
```

Builds Release, runs the tests (stops if any fail), and writes
`dist\Aerowright-<version>-win64.zip` plus a `.sha256` checksum. The .exe is
self-contained: it only needs DLLs that come with Windows 10 and 11.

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

`src/main.cpp` has the rest, which are used for taking pictures.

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
docs/             source of the documentation
website/          the website, aerowright.dev
packaging/        zip script and the README in the zip
third_party/      generated OpenGL loader (glad)
```

## Conventions

- SI units everywhere inside; convert only for display.
- World axes: +x downstream (the wind blows along +x), +y to the left wing tip, +z up.
- Everything the app writes goes in `saves` next to the .exe: `Designs`, `Wings`,
  `Exports`, `Screenshots`, `Settings` and `Backups` (crash recovery). If the app's
  folder can't be written to, the same folders go in `Documents\Aerowright`.
- Project files (`.awproj`) are zips holding `project.json`: SI units, full 64-bit
  numbers and a `formatVersion` so older files keep opening. Missing values get
  their defaults; files from a newer format are refused with a clear message.

## License

MIT, see [LICENSE](LICENSE). Free to use, change and share.

The Aerowright name and logo are not part of the license. They belong to Marsaad Khan: do not use them for
another product, or to suggest that Aerowright is behind it.

The files `tests/data/naca2415_uiuc*.csv` are not covered by it. They were produced under the UIUC Low-Speed
Airfoil Test program (M. Selig, University of Illinois) and have their own license, in `tests/data/uiuc`.
The website's font, Source Sans 3, has its license in `website/fonts`.
