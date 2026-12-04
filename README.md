# Project Selene: The Lunar Site Modeler

CPSC 589 term project by Yadwinder Dhaliwal.

Selene turns real NASA elevation data of the lunar south pole (Shackleton crater) into an editable
B-spline surface. You can then plan a base on it: roads, landing pads, habitats, solar arrays and
antennas, all checked live against slope and safety rules.

## Features

- **Terrain:** a bicubic B-spline surface fitted to LOLA elevation data by least squares.
- **Multiresolution editing:** levels made by knot insertion. Sculpt big landforms at coarse levels
  and keep the fine detail.
- **Roads:** click points to make a smooth curve on the surface. A live preview shows the grade
  (limit 15°, NASA LTV maximum 20°). Drag points to reshape a road, then grade it with cut and fill.
- **Pads:** flatten the terrain and add a keep-out zone around each pad.
- **Structures:** habitats, solar arrays (they turn to face the Sun) and antennas.
- **Constraint checks:** steep roads, structures on slopes, objects inside keep-out zones. They are
  listed in a Violations window.
- **Sun and shadows:** move the Sun around the horizon to see the long polar shadows.
- **Save and load:** saves the site plan and the sculpted terrain.

## Build and run

All libraries are included in `thirdparty/`, so nothing else needs to be downloaded.

### Windows 11 (VS Code)

1. Install **Visual Studio 2022 Community** (or Build Tools) with the
   **Desktop development with C++** workload. This includes the compiler and CMake.
2. Install **VS Code** and the **C/C++** and **CMake Tools** extensions.
3. Open the project folder in VS Code.
4. When asked to select a kit, pick **Visual Studio Community 2022 Release - amd64**.
5. `Ctrl+Shift+P` → **CMake: Select Variant** → **Release**.
6. Click **Build** in the bottom bar (or press `F7`).
7. Select the **selene** target and click **▶** in the bottom bar to run it.

### Linux (VS Code)

1. Install the compiler and libraries (Ubuntu):
   ```
   sudo apt install build-essential cmake libx11-dev libxrandr-dev libxinerama-dev \
       libxcursor-dev libxi-dev libwayland-dev libxkbcommon-dev
   ```
2. Install **VS Code** and the **C/C++** and **CMake Tools** extensions.
3. Open the project folder in VS Code and pick the **GCC** kit when asked.
4. `Ctrl+Shift+P` → **CMake: Select Variant** → **Release**.
5. Click **Build** (or press `F7`), then select **selene** and click **▶** to run it.

Or from a terminal:

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/selene
```

The app opens fullscreen and loads `data/shackleton` (real data) if it exists, otherwise the
synthetic sample.

## Controls

| Key / mouse | Action |
|---|---|
| `1`–`8` | Tools: Navigate, Sculpt, Road, Pad, Habitat, Solar array, Erase, Antenna |
| Left drag (Navigate) | Rotate the camera |
| Right drag | Rotate (with a tool selected), pan (in Navigate) |
| Middle drag | Pan |
| Mouse wheel | Zoom |
| Left click | Use the selected tool |
| `Enter` | Finish the road |
| `Backspace` | Remove the last road point |
| `Shift` + click | Force a road point the vehicle cannot climb |
| Drag a road point | Move it |
| `Ctrl+Z` / `Ctrl+Y` | Undo / redo |
| `H` | Hide or show the panels (presentation mode) |
| `F11` | Fullscreen on or off |
| `Esc` | Menu: Resume, Save, Load, New site, Fullscreen, Quit |

## Real data (optional)

`data/shackleton` is already prepared. To make it again, or to use another area, install GDAL
(for example `conda install -c conda-forge gdal numpy matplotlib`) and run:

```
python tools/prepare_lola.py --dem LDEM_80S_40MPP_ADJ.TIF --size-km 30
```

The GeoTIFF is the LOLA south-pole elevation model from NASA PGDA:
https://pgda.gsfc.nasa.gov/products/90

## Tests

Two test programs are built along with the app:

- `selene_tests`: B-spline basics, de Boor evaluation and surface fitting
- `selene_site_tests`: knot insertion, multiresolution editing, roads, grading, pads, constraint checks, save/load

Run them from VS Code (select the target, then click ▶) or with `ctest --test-dir build`.

## Project layout

```
src/spline/    B-spline curves and surfaces, fitting, knot insertion, multiresolution
src/site/      roads, pads, structures, constraint checks, terrain editing
src/terrain/   loading the height data
src/gfx/       rendering: terrain, site objects, shadows, sky
src/app/       window, camera, user interface
shaders/       GLSL shaders
tools/         prepare_lola.py (data preparation)
data/          prepared terrain and saved sites
tests/         unit tests
thirdparty/    GLFW, GLM, Dear ImGui, glad, stb_image
```

## Credits

- LOLA data: Barker, M. K. et al. (2023), *Planetary Science Journal* 4, 183, via NASA PGDA.
- Piegl and Tiller, *The NURBS Book*, 2nd ed.
- Forsey and Bartels (1988), *Hierarchical B-spline refinement*.
- Williams (1978), *Casting curved shadows on curved surfaces* (shadow mapping).
- Catmull and Rom (1974), *A class of local interpolating splines* (road curves).
- Yuksel, Schaefer and Keyser (2011), *Parameterization and applications of Catmull-Rom curves*
  (the centripetal version used for roads, which avoids overshoots and loops).
- Libraries: GLFW, GLM, Dear ImGui, glad, stb_image.
