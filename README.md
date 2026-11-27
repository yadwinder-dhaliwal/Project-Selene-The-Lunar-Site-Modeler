# Project Selene: The Lunar Site Modeler

CPSC 589 term project, Yadwinder Dhaliwal. Terrain-aware modeling of lunar sites and infrastructure,
built on real LOLA elevation data of the lunar south pole around Shackleton crater.

This snapshot covers **Tier 1 (foundation) and Tier 2 (site modeling)** of the proposal.

## What works now

### Tier 1: terrain as an editable multiresolution B-spline surface

| Plan item | Status | Where |
|---|---|---|
| CMake project, window, ImGui panels, orbit camera | Done | `CMakeLists.txt`, `src/app/` |
| LOLA crop and convert script (Python + GDAL), optional LROC image crop on the same grid | Done (image option untested on real files) | `tools/prepare_lola.py` |
| Synthetic test terrain and synthetic albedo image | Done | `tools/make_synthetic.py`, `data/synthetic_shackleton.*` |
| B-spline basis functions, de Boor, bicubic surfaces, separable least-squares fit | Done, unit-tested | `src/spline/BSpline.*`, `BSplineSurface.*`, `LeastSquaresFit.*` |
| Knot insertion / refinement (NURBS Book A5.4) | Done, unit-tested | `src/spline/Refinement.*` |
| Multiresolution hierarchy (Forsey and Bartels): levels by knot insertion, offsets per level | Done, unit-tested | `src/spline/Multires.*` |
| View any level; sculpt any level (coarse = landforms, fine = detail; detail rides along) | Done | `Sculpt` tool, `src/site/TerrainEdit.*` |
| Orbital image draped through the surface's (u, v) | Done | `src/gfx/Texture.*`, `shaders/terrain.frag` |
| Ray-cast picking returning (u, v) | Done, unit-tested | `raycastSurface` in `src/site/TerrainEdit.*` |
| Phong shading with Sun azimuth and elevation | Done | `shaders/terrain.*` |
| Undo / redo (Ctrl+Z, Ctrl+Y) of terrain and site | Done | `src/app/App.cpp` |

### Tier 2: site modeling

| Plan item | Status | Where |
|---|---|---|
| Roads: clicked points interpolated by a cubic B-spline c(t) in (u, v) (A9.1), draped as S(c(t)) ribbons | Done, unit-tested | `Road` tool, `src/site/Site.*`, `src/gfx/SiteRenderer.*` |
| Slope along and across the road from the surface's partial derivatives | Done, unit-tested | `sampleRoad` |
| Road grading: smoothed, grade-limited profile; control points beside the road pulled level with a smooth falloff | Done, unit-tested | `gradeRoad` |
| Pad brush: control points pulled toward a level or best-fit plane with falloff | Done, unit-tested | `Pad` tool, `flattenPad` |
| Keep-out zones: offset circle around each pad, draped on the surface | Done | `SiteRenderer` |
| Habitats (aligned to the surface normal) and solar arrays (vertical, turning to face the Sun) | Done | `Habitat` / `Solar array` tools |
| Live constraint checks in metric (u, v) space: road grade, roads/structures in keep-out zones, structure and pad slope, pads in each other's keep-out, structures on roads | Done, unit-tested | `checkSite` |
| Directional shadow mapping (fitted to the view, PCF) | Done | `src/gfx/ShadowMap.*`, `shaders/*.frag` |
| Cut-and-fill view and earthworks volumes against the unedited fit | Done (extra) | `Cut/fill` view, `earthworks` |
| Save / load site plans (`data/<dataset>.site`); pads and graded roads are re-applied on load | Done (extra) | `Site::save`, `Site::load` |

Not started: Tier 3 (example-based detail synthesis, line-of-sight coverage).

**Data note:** the bundled dataset and image are synthetic (`tools/make_synthetic.py`). The pipeline is real;
run `tools/prepare_lola.py` to work on real LOLA elevation (and, with `--image`, an LROC image).

## Build and run on Windows (Visual Studio 2022)

Everything the app needs is in `thirdparty/`, so no downloads or package managers are required.

1. Install Visual Studio 2022 with the **Desktop development with C++** workload (it includes CMake).
2. In Visual Studio choose **File > Open > Folder...** and open this folder. Visual Studio detects
   `CMakeLists.txt` and configures the project automatically.
3. In the toolbar's startup item dropdown pick **selene.exe**, then press **F5**.

Command-line alternative (Developer PowerShell for VS 2022):

```
cmake -S . -B build
cmake --build build --config Release
build\Release\selene.exe
build\Release\selene_tests.exe
build\Release\selene_site_tests.exe
```

The app finds `shaders/` and `data/` through the project folder path baked in at build time,
so it runs from any build directory. Pass a dataset to open it directly: `selene.exe data\shackleton`.

## Build and run on Linux

GLFW needs the usual X11/Wayland development packages (on Ubuntu: `sudo apt install build-essential cmake
libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libwayland-dev libxkbcommon-dev`).

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/selene
ctest --test-dir build
```

### Controls

- **Navigate** tool: left drag rotate, right or middle drag pan, wheel zoom.
- With any other tool: left click (or drag, for Sculpt) uses the tool, right drag rotates, middle or Shift + right drag pans.
- Keys **1 to 7** pick a tool: Navigate, Sculpt, Road, Pad, Habitat, Solar array, Erase.
- **Road**: click points, **Enter** finishes (and grades, if ticked), **Backspace** removes the last point, **Esc** cancels.
- **Ctrl+Z** undo, **Ctrl+Y** (or Ctrl+Shift+Z) redo.
- Left panel: data, view modes (raw, surface, fit error, cut/fill), orbital image, hierarchy (base control points,
  levels, shown level, edit level), Sun and shadows.
- Right panel (Site plan): tools and their settings, constraint rules, violation list (click one to fly to it),
  objects, display size of structures, save / load.

Structures are drawn larger than life by default (6x, adjustable) so they can be seen at the scale of a 24 km
terrain; constraint checks always use their real footprint.

## Real data: Shackleton crater from LOLA

The app opens `data/shackleton` automatically once it exists; until then it uses the synthetic sample.

1. Install Miniconda, then in the Anaconda Prompt:
   ```
   conda create -n selene -c conda-forge python gdal numpy matplotlib
   conda activate selene
   ```
2. From this folder, run one of:
   ```
   :: reads only the 24 km crop over the network (the file is a cloud-optimised GeoTIFF)
   python tools\prepare_lola.py --dem /vsicurl/https://pgda.gsfc.nasa.gov/data/LOLA_20mpp/LDEM_80S_40MPP_ADJ.TIF

   :: or, after downloading the file (about 685 MB) from https://pgda.gsfc.nasa.gov/products/90
   python tools\prepare_lola.py --dem C:\path\to\LDEM_80S_40MPP_ADJ.TIF
   ```
   This writes `data/shackleton.raw`, `data/shackleton.hdr` and a hillshade preview PNG.
   Defaults: centre 89.67 S, 129.78 E (USGS Gazetteer), 24 x 24 km, 40 m spacing.
   `LDEM_80S_80MPP_ADJ.TIF` (80 m/pixel, about 181 MB) is a quicker first try.

## How the fit works

The terrain is a bicubic tensor-product B-spline surface
S(u, v) = sum_i sum_j N_i,3(u) N_j,3(v) P_ij with clamped uniform knots.

- The x and y of each control point sit at the Greville abscissae, so x(u) and y(v) are exactly
  linear and S is a height field over the data footprint. The heights z are fitted.
- Because the data is a grid, the 2D least-squares problem separates: each data row is fitted along u,
  then each column of that result is fitted along v. Each step solves the normal equations
  (N^T N) x = N^T d with one Cholesky factorization reused for every row or column.
  This replaces the Eigen dependency mentioned in the proposal: the systems are small
  (at most a few hundred unknowns), so a dense Cholesky solver of about 30 lines is enough.
- Basis functions and derivatives use Algorithms A2.1 to A2.3 from *The NURBS Book*; curves are also
  evaluated with de Boor's algorithm, and the tests check both give the same points.

On the synthetic crater (601 x 601 samples) the RMS error drops from about 159 m with 8 x 8 control
points to about 8 m with 64 x 64, and each fit takes a few milliseconds.

## How multiresolution editing works

Level 0 is a coarse bicubic control grid (8 x 8 by default). Each finer level halves every knot span by knot
insertion, so n control points become 2n - 3 (8, 13, 23, 43, 83, 163, 323). Knot insertion reproduces the
coarse surface exactly, so each level stores only an *offset* per control point:
H(k+1) = refine(H(k)) + O(k+1). The levels are fitted to the data by least squares, and the offsets are the
differences, so the composed finest level equals the finest fit exactly.

Editing the offsets of level k moves landforms at that scale. Finer offsets are not touched, so craters and
other detail ride along on top of the change. The roads and pads edit the finest level by default. A B-spline
does not pass through its control points, so grading and flattening repeat a short correction loop: evaluate the
terrain at each affected control point and move it by the remaining (weighted) difference. Edits can only be as
sharp as the control spacing of the level they change (about 75 m at the finest default level).

## Tests

`selene_tests` checks the B-spline core: partition of unity, A2.2 against the Cox-de Boor recursion,
derivatives against finite differences, de Boor against the basis sum, end-point interpolation,
linear precision of the Greville placement, surface tessellation against direct evaluation,
the Cholesky solver, exact reproduction of a bicubic polynomial by the fit, and that the error falls
as control points are added.

`selene_site_tests` checks Tiers 1 and 2: knot refinement leaves curves unchanged and preserves the Greville
placement, interpolating curves pass through the clicked points, the composed hierarchy equals a direct fit,
coarse edits move the point under the cursor exactly while preserving fine relief, ray-cast picking,
pad flattening (level pad, local edit, earthworks), road grades against finite differences, grading reduces
grade and cross-slope, keep-out / slope / on-road checks (including service roads that end on a pad), and
site save/load. Both run under `ctest`.

## Layout

```
src/spline/     B-spline curves and surfaces, fitting, knot refinement, multiresolution hierarchy (no OpenGL)
src/site/       site plan, constraint checks, picking, terrain editing (no OpenGL)
src/terrain/    height grid loading
src/gfx/        shaders, meshes, terrain and site renderers, shadow map, textures
src/app/        window, camera, ImGui panel
shaders/        GLSL 4.1
tools/          data preparation scripts (Python)
data/           prepared terrain (.hdr + .raw)
tests/          unit tests
thirdparty/     GLFW 3.4, GLM 1.0.1, Dear ImGui 1.91.9b, glad (GL 4.1 core), stb_image
```

## Credits

- LOLA data: Barker, M. K. et al. (2023), *Planetary Science Journal* 4, 183, https://doi.org/10.3847/PSJ/acf3e1, via NASA PGDA.
- Algorithms: Piegl and Tiller, *The NURBS Book*, 2nd ed. (A2.1 to A2.3, A5.4, A9.1);
  Forsey and Bartels (1988), hierarchical B-spline refinement; Williams (1978), shadow mapping.
- Libraries: GLFW (zlib), GLM (MIT), Dear ImGui (MIT), glad (MIT/public domain generated code),
  stb_image (public domain / MIT).