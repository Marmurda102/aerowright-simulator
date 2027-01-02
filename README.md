<p align="center">
  <a href="https://aerowright.dev"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/readme/logo-dark.svg"><img src="docs/readme/logo-light.svg" alt="Aerowright" width="440"></picture></a>
</p>

<p align="center">Wind tunnel simulator for airfoils and airframes</p>

<p align="center">
  <a href="https://github.com/Marmurda102/aerowright-simulator/actions/workflows/build.yml"><img src="https://img.shields.io/github/actions/workflow/status/Marmurda102/aerowright-simulator/build.yml?branch=main&amp;label=build&amp;logo=github&amp;style=flat-square" alt="Build"></a>
  <a href="https://github.com/Marmurda102/aerowright-simulator/releases/latest"><img src="https://img.shields.io/github/v/release/Marmurda102/aerowright-simulator?label=release&amp;color=blue&amp;style=flat-square" alt="Release"></a>
  <a href="https://aerowright.dev/download"><img src="https://img.shields.io/badge/windows-10%20%7C%2011-blue?style=flat-square" alt="Windows 10 or 11"></a>
  <a href="docs/BUILDING.md"><img src="https://img.shields.io/badge/C%2B%2B-20-blue?logo=cplusplus&amp;style=flat-square" alt="C++20"></a>
  <a href="LICENSE"><img src="https://img.shields.io/github/license/Marmurda102/aerowright-simulator?label=license&amp;color=green&amp;style=flat-square" alt="MIT license"></a>
</p>

<p align="center">
  <a href="https://aerowright.dev/download"><img src="docs/readme/download.svg" alt="Download" height="42"></a>
  <a href="https://aerowright.dev"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/readme/website-dark.svg"><img src="docs/readme/website-light.svg" alt="Website" height="42"></picture></a>
  <a href="https://aerowright.dev/handbook"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/readme/handbook-dark.svg"><img src="docs/readme/handbook-light.svg" alt="Handbook" height="42"></picture></a>
  <a href="https://aerowright.dev/documentation"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/readme/documentation-dark.svg"><img src="docs/readme/documentation-light.svg" alt="Documentation" height="42"></picture></a>
</p>

<p align="center">
  <img src="website/images/flying-wing.webp" alt="Surface pressure and streamlines on a flying wing" width="100%">
</p>

Design a wing or a whole airplane and test it in a wind tunnel. Free for Windows.

<img src="website/images/tunnel.webp" align="right" width="54%" alt="A light plane in the wind tunnel, with its lift and drag graphs">

### Wind tunnel

Set the airspeed, pitch and altitude, and see the lift, drag and stall.

<br clear="both">
<br>

<img src="docs/readme/airfoil.webp" align="left" width="54%" alt="Pressure and streamlines around an airfoil as it tilts from 0 to 20 degrees">

### Airfoils

A NACA 2412 pitching from 0° to 20°, until it stalls.

<br clear="both">
<br>

<img src="website/images/editor.webp" align="right" width="54%" alt="An airliner in the 3D editor">

### 3D editor

Start from one of 24 example designs, or from nothing.

<br clear="both">
<br>

<img src="website/images/handbook/structure.webp" align="left" width="44%" alt="A light plane's wing bending under load, coloured by stress">

### Wing bending

How far the wing bends, and how many g it takes to break it.

<br clear="both">
<br>

<img src="website/images/handbook/live.webp" align="right" width="44%" alt="Live air moving around a wing section">

### Live air

Watch the wake form behind a wing.

<br clear="both">
<br>

## Accuracy

<a href="https://aerowright.dev/validation"><img src="website/images/graphs/tapered-wing-lift.png" align="right" width="46%" alt="Measured and calculated lift of a tapered wing"></a>

Compared with wind tunnel tests from NASA, NACA and other published sources. See the [validation page](https://aerowright.dev/validation).

<br clear="both">

## How it works

Written in C++20 and OpenGL 4.6.

| Part | Method |
|---|---|
| Air | U.S. Standard Atmosphere 1976 |
| Airfoil section | Panel method with a boundary layer |
| Wing and airframe | Vortex lattice, using the airfoil's drag and stall |
| Live air | Lattice Boltzmann |

## Build it yourself

You need CMake 3.25+, Ninja and a C++20 compiler.

```powershell
cmake --preset release
cmake --build --preset release
.\build\release\Aerowright.exe
```

More in [docs/BUILDING.md](docs/BUILDING.md).

## License

[MIT](LICENSE), except the Aerowright name and logo, which belong to Marsaad Khan, and the
[UIUC airfoil data](tests/data/uiuc) used in the tests, which has its own license.
