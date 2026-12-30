# StarViewer – notes for Claude

StarViewer (formerly NV/NGQ) is a Qt5 + OpenGL C++ viewer for NOAA/NCAR model output (UFS, UFS increments, EAGLE global/LAM, MPI demo). It runs on HPC inside an Apptainer/Singularity container.

## Layout
- `src/`: CMake project (`src/CMakeLists.txt`). Entry point is `src/main/main.cpp` (`starviewer -yaml <file>`). The model comes from the YAML `application.model` key and is mapped in `src/main/mainwindow.cpp` → `modelparserFactory.h`.
- Per-model modules: `src/ufs`, `src/ufsincr`, `src/eagle*`, `src/mpidemo`. Readers are in `src/ncreader`. Shared rendering lives in `geometry`, `view`, `translator`, `contour`, `marchingCube`, `windvector`, `lic`, `trajectory`, `coastline`, `stateboundary`, `topography`.
- `yamlfiles/`: run configs (they still contain hard-coded `/scratch*` paths, which are being removed). Static data is in `data/` (earth.bmp, GSHHG shapefiles via LFS) and `colormaps/`.
- `starviewer.sif` (LFS, about 550 MB) is a prebuilt image. Its reproducible recipe is `harness/container/starviewer.def` / `Dockerfile`.
- `harness/`: the plan → generate → evaluate → document harness. See `harness/README.md`.

## Build / run (always inside the container)
```bash
harness/scripts/sv-container.sh build             # → build/main/starviewer
harness/scripts/sv-container.sh smoke <yaml>      # headless run + screenshot
xvfb-run -a build/main/starviewer -yaml <yaml> -batch -o out.png   # headless export, one BATCH line on stdout
```
The legacy `bld.sh` is the in-container cmake invocation that `sv-container.sh build` wraps.

## Known technical debt
- `QGLWidget` + fixed-function GL/GLU/GLUT. Qt5-only. C++11.
- `-Wl,--allow-multiple-definition` in `src/main/CMakeLists.txt` hides duplicate symbols.
- Unit tests are minimal: `src/tests/` (`test_readers`, `test_lister`), built with `-DSV_BUILD_TESTS=ON` (optionally `-DSV_SANITIZE=ON` for ASan/UBSan) and run with `ctest`. See `doc/developer-guide.md`.
- Batch export (`-batch -o`, see `doc/user-guide.md`) needs an X server (Xvfb); no EGL/off-screen rendering yet. EAGLE-LAM view is wrong (N2).

## Harness agents
`sv-planner`, `sv-generator`, `sv-evaluator`, `sv-documenter` (in `.claude/agents/`). Run them all with `/sv-harness <goal>`.
