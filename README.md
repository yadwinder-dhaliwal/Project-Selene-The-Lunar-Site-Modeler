# Project Selene: The Lunar Site Modeler

CPSC 589 term project, Yadwinder Dhaliwal. Terrain-aware modeling of lunar sites and infrastructure,
built on real LOLA elevation data of the lunar south pole around Shackleton crater.

This snapshot covers **Weeks 1 to 3 of the plan (Oct 14 to Nov 3)**: project setup, the data
pipeline, the raw terrain view, B-spline basics, and least-squares fitting of a bicubic B-spline
surface to the elevation data.

## What works now

| Plan item | Status | Where |
|---|---|---|
| CMake project, window, ImGui panel, orbit camera | Done | `CMakeLists.txt`, `src/app/` |
| LOLA crop and convert script (Python + GDAL) | Done | `tools/prepare_lola.py` |
| Synthetic test terrain (runs before real data exists) | Done | `tools/make_synthetic.py`, `data/synthetic_shackleton.*` |
| Raw elevation grid rendered as a mesh (baseline) | Done | `src/gfx/TerrainRenderer.cpp` |
| B-spline basis functions, knot vectors, de Boor curve evaluation | Done, unit-tested | `src/spline/BSpline.*` |
| Bicubic tensor-product surface: evaluation, derivatives, normals, tessellation | Done, unit-tested | `src/spline/BSplineSurface.*` |
| Separable least-squares fit (rows, then columns) with error statistics | Done, unit-tested | `src/spline/LeastSquaresFit.*` |
| Phong shading with Sun azimuth and elevation sliders | Done | `shaders/terrain.*` |
| Fit-error view (colour by distance between surface and data) | Done (extra) | `shaders/terrain.frag` |

Next (Weeks 4 to 6): LROC texture through (u, v), knot insertion and multiresolution editing,
ray-cast picking, then the Nov 23 progress presentation.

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
```

The app finds `shaders/` and `data/` through the project folder path baked in at build time,
so it runs from any build directory. Pass a dataset to open it directly: `selene.exe data\shackleton`.

### Controls

- Left drag: rotate. Right or middle drag: pan. Mouse wheel: zoom.
- **View**: raw data, fitted surface, or fit error; control net overlay; wireframe; height colours; vertical scale.
- **B-spline fit**: control points per side (refits when you release the slider), tessellation
  resolution, RMS and maximum error in metres.
- **Sun**: azimuth, elevation (try the 1.5 degree polar Sun), ambient light.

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

## Tests

`selene_tests` (also run by `ctest`) checks partition of unity, A2.2 against the Cox-de Boor recursion,
derivatives against finite differences, de Boor against the basis sum, end-point interpolation,
linear precision of the Greville placement, surface tessellation against direct evaluation,
the Cholesky solver, exact reproduction of a bicubic polynomial by the fit, and that the error falls
as control points are added.

## Layout

```
src/spline/     B-spline curves and surfaces, least-squares fitting (no OpenGL)
src/terrain/    height grid loading
src/gfx/        shaders, meshes, terrain renderer
src/app/        window, camera, ImGui panel
shaders/        GLSL 4.1
tools/          data preparation scripts (Python)
data/           prepared terrain (.hdr + .raw)
tests/          unit tests
thirdparty/     GLFW 3.4, GLM 1.0.1, Dear ImGui 1.91.9b, glad (GL 4.1 core)
```

## Credits

- LOLA data: Barker, M. K. et al. (2023), *Planetary Science Journal* 4, 183, https://doi.org/10.3847/PSJ/acf3e1, via NASA PGDA.
- Algorithms: Piegl and Tiller, *The NURBS Book*, 2nd ed.
- Libraries: GLFW (zlib), GLM (MIT), Dear ImGui (MIT), glad (MIT/public domain generated code).