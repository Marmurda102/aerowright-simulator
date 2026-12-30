<p align="center">
  <a href="https://aerowright.dev"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/readme/logo-dark.svg"><img src="docs/readme/logo-light.svg" alt="Aerowright" width="440"></picture></a>
</p>

<p align="center">Wind tunnel simulator for airfoils and airframes</p>

<p align="center">
  <a href="https://aerowright.dev/download"><img src="docs/readme/download.svg" alt="Download" height="42"></a>
  <a href="https://aerowright.dev"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/readme/website-dark.svg"><img src="docs/readme/website-light.svg" alt="Website" height="42"></picture></a>
  <a href="https://aerowright.dev/handbook"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/readme/handbook-dark.svg"><img src="docs/readme/handbook-light.svg" alt="Handbook" height="42"></picture></a>
  <a href="https://aerowright.dev/documentation"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/readme/documentation-dark.svg"><img src="docs/readme/documentation-light.svg" alt="Documentation" height="42"></picture></a>
</p>

<p align="center">
  <img src="website/images/flying-wing.webp" alt="Surface pressure and streamlines on a flying wing" width="100%">
</p>

Aerowright is a free Windows program for designing a wing or a whole airplane and testing it in a wind tunnel.
The colors above are the air pressure on a flying wing, and the lines are the air going past it.

<img src="website/images/tunnel.webp" align="right" width="54%" alt="A light plane in the wind tunnel, with its lift and drag graphs">

### Wind tunnel

Set the airspeed, pitch and altitude, and the lift, drag and stall follow along.

The mass and engines count too, so you also get the stall speed, top speed and climb.

<br clear="both">
<br>

<img src="docs/readme/airfoil.webp" align="left" width="54%" alt="Pressure and streamlines around an airfoil as it tilts from 0 to 20 degrees">

### Airfoils

You can test just the cross-section of a wing.

This one is a NACA 2412, tilting from 0° to 20°. The dark patch at the back is where the air stops following the wing.

<br clear="both">
<br>

<img src="website/images/editor.webp" align="right" width="54%" alt="An airliner in the 3D editor">

### 3D editor

Pick one of the 24 example designs or start empty.

Drag the wings, tails, bodies and engines around, or type in the sizes.

<br clear="both">
<br>

<img src="website/images/handbook/structure.webp" align="left" width="44%" alt="A light plane's wing bending under load, coloured by stress">

### Wing bending

Shows how far the wing bends, where the stress is, and how many g it takes before it breaks.

<br clear="both">
<br>

<img src="website/images/handbook/live.webp" align="right" width="44%" alt="Live air moving around a wing section">

### Live air

Watch the air move past the wing and the wake form behind it.

<br clear="both">
<br>

## Accuracy

<a href="https://aerowright.dev/validation"><img src="website/images/graphs/tapered-wing-lift.png" align="right" width="46%" alt="Measured and calculated lift of a tapered wing"></a>

The results are compared with published wind tunnel tests, most of them by NASA and NACA.

The [validation page](https://aerowright.dev/validation) has every graph, including the ones that are further off.

<br clear="both">

## How it works

It's written in C++20 and drawn with OpenGL 4.6. The solvers are written from scratch and are all in this repository.

| Part | Method |
|---|---|
| Air | U.S. Standard Atmosphere 1976 |
| Airfoil section | Panel method with a boundary layer |
| Wing and airframe | Vortex lattice, using the airfoil's drag and stall |
| Live air | Lattice Boltzmann |

## Build it yourself

You need CMake 3.25 or newer, Ninja and a C++20 compiler (tested with MinGW-w64 GCC 16). CMake downloads the libraries the first time.

```powershell
cmake --preset release
cmake --build --preset release
.\build\release\Aerowright.exe
```

Tests, packaging, command line options and the folder layout are in [docs/BUILDING.md](docs/BUILDING.md).

## License

MIT, see [LICENSE](LICENSE). Free to use, change and share.

The Aerowright name and logo are not part of the license. They belong to Marsaad Khan: do not use them for
another product, or to suggest that Aerowright is behind it.

The files `tests/data/naca2415_uiuc*.csv` are not covered by it. They were produced under the UIUC Low-Speed
Airfoil Test program (M. Selig, University of Illinois) and have their own license, in `tests/data/uiuc`.
The website's font, Source Sans 3, has its license in `website/fonts`.
