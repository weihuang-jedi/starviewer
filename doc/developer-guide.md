# StarViewer developer guide

This guide covers the source layout, building, running the unit tests and sanitizers, and making synthetic test data.
The legacy HTML guide is in [`doc/index.html`](index.html) and [`doc/userGuide/`](userGuide/).

Everything here runs **inside the container**. The wrapper `harness/scripts/sv-container.sh` picks Apptainer,
Singularity, Docker or Podman (override with `SV_RUNTIME=`) and runs the command from the repository root, with
`STARVIEWERHOME` set to the repository path inside the container. Container setup is described in
[`harness/README.md`](../harness/README.md).

```bash
SV=harness/scripts/sv-container.sh
```

> Verification status: everything in "Unit tests and sanitizers" and "Synthetic test data" was run in the
> 2026-12-09 harness cycle (eval report `harness/reports/20261209-review-phaseA-eval.md`) with Docker and the
> `starviewer:sif-test` image (Ubuntu 22.04, GCC 11.4, CMake 3.22.1, Qt 5.15.3). The same commands under
> Apptainer have **not** been verified.

## Source layout

| Path | Contents |
|---|---|
| `src/CMakeLists.txt` | Top-level CMake project, build options (`SV_SANITIZE`, `SV_BUILD_TESTS`) |
| `src/main/` | `main.cpp` (`starviewer -yaml <file>`), `mainwindow.cpp` (maps `application.model` to a `ModelType`), `modelparserFactory.h`, one `*parser.cpp` per model |
| `src/ufs`, `src/ufsincr`, `src/eagle`, `src/eagleglobal`, `src/eaglelam`, `src/mpidemo` | Per-model controller, geometry, viewer, translator |
| `src/ncreader/` | NetCDF readers (`ncReader`, `EagleReader`, `EagleGlobalReader`, `NCBaseReader`, UFS grid/increment readers) |
| `src/shared/` | Shared helpers: `yamlhandler`, `colorTable`, `lister` (display-list cache), `texturekeeper`, `util.h`, ... |
| `src/geometry`, `src/view`, `src/translator`, `src/contour`, `src/marchingCube`, `src/windvector`, `src/lic`, `src/trajectory`, `src/coastline`, `src/stateboundary`, `src/topography` | Shared rendering |
| `src/tests/` | Unit tests (`sv_tests`), built only with `-DSV_BUILD_TESTS=ON` |
| `harness/` | Plan, generate, evaluate and document harness: container recipes, scripts, test data, reports |

## Build

```bash
$SV build          # -> build/main/starviewer, log in harness/out/build.log
```

`sv-container.sh build` runs CMake on `src/` into `build/` with the NetCDF paths and GL link flags for the container
(the legacy `bld.sh` does the same job). The default build type is `Release`; set `SV_BUILD_TYPE=Debug` to change it.

## Unit tests and sanitizers

Two CMake options were added in `src/CMakeLists.txt`. Both are **OFF** by default, so the default build is unchanged.

| Option | Effect |
|---|---|
| `-DSV_SANITIZE=ON` | Adds `-fsanitize=address,undefined -fno-omit-frame-pointer` to the C, C++ and Fortran compile flags and to the executable/shared/module link flags, so every target, including `starviewer`, is built with AddressSanitizer and UndefinedBehaviorSanitizer |
| `-DSV_BUILD_TESTS=ON` | Calls `enable_testing()` and builds `src/tests/`, so the tests can be run with `ctest` |

A bare `cmake -S src -B <dir>` now works without the `-DNetCDF_*` arguments that `sv-container.sh build` passes:
if `NetCDF_LIBRARIES` / `NetCDF_INCLUDE_DIRS` are not given, CMake searches for `libnetcdf`, `libnetcdf_c++4` and
`netcdf.h` itself. `starviewer` also links `OpenGL::GL` and GLU explicitly.

### The tests

| ctest name | Executable | What it checks | Needs |
|---|---|---|---|
| `test_readers` | `sv_tests` (`src/tests/test_readers.cpp`) | `ncReader` on `ufs_synth.nc` (dimensions, variable lists, field sizes, `pressfc` min/max, `time_iso` string); `EagleReader` and `EagleGlobalReader` constructed and destroyed 3 times each on the synthetic EAGLE files | NetCDF only; the synthetic files below |
| `test_lister` | `sv_test_lister` (`src/tests/test_lister.cpp`) | `Lister` display-list id bounds: out-of-range indices return 0 instead of reading outside the array | Links Qt Widgets and GL, but needs no display or GL context |

There is no test framework: each executable prints failed `CHECK`s to stderr and returns non-zero on failure.

`test_readers` reads its files from `$SV_TESTDATA`, or from `harness/testdata/` (relative to `src/..`) when that
variable is not set. **Generate the data first** (see below), otherwise the test fails.

### Run the tests with ASan/UBSan

```bash
$SV testdata
$SV exec 'cmake -S src -B build-asan -DSV_SANITIZE=ON -DSV_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Debug \
  && cmake --build build-asan -j8 \
  && ASAN_OPTIONS=detect_leaks=1 ctest --test-dir build-asan --output-on-failure'
```

Expected result (as verified): `100% tests passed, 0 tests failed out of 2`, with no `ERROR: AddressSanitizer`
and no `runtime error:` lines. The reader tests must be leak-clean **without** any suppression file.
`build-asan/` is in `.gitignore`.

To build and run the tests without sanitizers, drop `-DSV_SANITIZE=ON` (not separately verified in the harness run).

### Running the ASan `starviewer` binary

The ASan build above also produces `build-asan/main/starviewer`. Qt, Mesa and fontconfig leak at exit, so use the
LeakSanitizer suppression file `harness/compare/lsan.supp` for GUI runs. It suppresses only third-party libraries
(`libQt5*`, `libGLX_mesa`, `libgallium*`, `libfontconfig`), so StarViewer's own leaks stay visible.

```bash
$SV exec 'export ASAN_OPTIONS=detect_leaks=1:abort_on_error=0 LSAN_OPTIONS=suppressions=harness/compare/lsan.supp \
  QT_X11_NO_MITSHM=1 LIBGL_ALWAYS_SOFTWARE=1 DISPLAY=:99 XDG_RUNTIME_DIR=$(mktemp -d); \
  Xvfb :99 -screen 0 1600x1000x24 & sleep 2; \
  timeout 30 build-asan/main/starviewer -yaml harness/testdata/ufs-synth-config.yaml'
```

Look for `ERROR: AddressSanitizer` or `runtime error:` in the output. `timeout` stops the GUI after 30 s.

Notes:
- In the harness run, the ASan binary started and rendered the UFS and EAGLE-LAM synthetic configs with no ASan or
  UBSan report, and its screenshots were pixel-identical to the normal build. The harness used a private copy of
  `smoke_test.sh` with the binary path changed; the checked-in `harness/scripts/smoke_test.sh` always runs
  `build/main/starviewer`. The command above is an equivalent manual run and was not itself executed verbatim.
- The GUI has no Quit action, so a run like this is ended by a signal. Destructors (where several of the fixed
  double-free bugs lived) therefore **do not run** in a GUI session; only the unit tests exercise reader
  destruction. See "Known issues" in [`CHANGELOG.md`](../CHANGELOG.md).

## Synthetic test data

`harness/scripts/make_test_data.py` writes small NetCDF files with analytic fields, so results can be checked
against exact numbers. `sv-container.sh testdata` runs it (it needs `python3-netCDF4`, which is in the
`starviewer:sif-test` image) and writes to `harness/testdata/` (git-ignored):

| File | Read by | Contents |
|---|---|---|
| `ufs_synth.nc` + `ufs-synth-config.yaml` | `ncReader` (`model: ufs`) | Global 192x96 lat-lon grid (lat 89 to -89, north to south like UFS), 32 levels, `time_iso` = `2025-01-01T06:00:00Z`; 2-D `pressfc`, `tmp2m`; 3-D `tmp`, `ugrd`, `vgrd`, `spfh` |
| `eagle_lam_synth.nc` | `EagleReader` (`model: eaglelam`) | 64x48 Lambert conformal grid, 50 km spacing over CONUS; `x`, `y` (m), `time` (int64), 2-D `longitude`/`latitude`, scalar `CRS` with `grid_mapping_name = "lambert_conformal_conic"` attributes, `t2m(time,y,x)` |
| `eagle_global_synth.nc` | `EagleGlobalReader` (`model: eagleglobal`) | 144x73 regular lat-lon grid; `time` (int64), 1-D `longitude`/`latitude`, `t2m(time,latitude,longitude)` |

Options (they are mutually exclusive):

| Command | Writes |
|---|---|
| `python3 harness/scripts/make_test_data.py --root <repo> --out harness/testdata` | All three files and the UFS YAML (default; this is what `sv-container.sh testdata` does) |
| `... --eagle` | Only `eagle_lam_synth.nc` and `eagle_global_synth.nc` |
| `... --no-eagle` | Only `ufs_synth.nc` and `ufs-synth-config.yaml` |

`--root` is the repository path as seen inside the container; it is written into the YAML. Example:

```bash
$SV exec 'python3 harness/scripts/make_test_data.py --root "$STARVIEWERHOME" --out harness/testdata --eagle'
```

No YAML is generated for the EAGLE files. A minimal EAGLE-LAM config, as used in the harness run (replace
`<repo>` with the repository path inside the container):

```yaml
application:
  name: StarViewer
  model: eaglelam
  version: 0.0.1
earth:
  name: <repo>/data/earth.bmp
coastline:
  name: <repo>/data/gshhg-shp-2.3.7/GSHHS_shp
  resolution: c
input:
  directory: <repo>/harness/testdata
  data:
    - eagle_lam_synth.nc
```

### Reference values

Check StarViewer's "Variable Info" panel, or the independent `$SV stats <nc> <var> [lev]`, against these:

| File | Variable | min | max | mean |
|---|---|---|---|---|
| `ufs_synth.nc` | `pressfc` | 99245.2890625 | 102124.359375 | 100325.701389 |
| `eagle_lam_synth.nc` | `t2m` | 279.2105407714844 | 298.97528076171875 | 288.286376953125 |
| `eagle_global_synth.nc` | `t2m` | 249.920654296875 | 304.0 | 274.6575342465753 |

The synthetic `CRS` attributes (38.5 / 262.5 / [38.5, 38.5]) are the same as the reader's hard-coded fallbacks, so
`test_readers` cannot yet tell "read from the file" from "fell back to defaults".

## Coding rules for memory and bounds (from this cycle)

- Arrays returned by readers (`getFloat`, `getDouble`, `get_fv`, `get_dv`) are allocated with `new[]`. Release them
  with `delete[]` and set the pointer to `nullptr`. Never use `free()` on them.
- Before you release an array, check who else holds a pointer to it. For example, the EAGLE-LAM viewer keeps
  the displayed field, and `EAGLELAM_Geometry` owns `lon`/`lat` once they have been handed over.
- Reader `close()` is idempotent (it sets `ncid = -1`), and `~NCBaseReader` closes the file and frees `_dimsize`.
- Bounds guards are `if ((n < 0) || (n >= size))`. The old `&&` form never fired.
- Use `inv_range(lo, hi)` from `src/shared/util.h` instead of `1.0 / (max - min)`. It returns 0 for a constant field.
- The display-list cache is now live: `BaseTranslator::paintGL` clears `NV_STATUS_CHANGED` after drawing. Anything
  that changes what a cached list shows (variable, time, level, colormap texture) must set `NV_STATUS_CHANGED` or
  reset the `Lister`, and lists must be stored and looked up with the same index.

## Adding a new model (outline, from reading the code)

Not exercised in this cycle. These are the places that dispatch on the model:

1. `src/shared/nvoptions.h`: add a value to the `ModelType` enum.
2. `src/main/mainwindow.cpp`: map the `application.model` string to it, and add a `case` in the per-model `switch`.
3. `src/main/modelparserFactory.h`: return the new parser, and add `src/main/<model>parser.{h,cpp}` to `src/main/CMakeLists.txt`.
4. Add a reader in `src/ncreader/` (prefer deriving from `NCBaseReader`) and a test in `src/tests/test_readers.cpp`
   with a synthetic file from `make_test_data.py`.
5. Add a model module (`src/<model>/`) only if an existing one can't be reused.

## Harness

From Claude Code in the repository root, run `/sv-harness <goal>` (for example `/sv-harness review`). Plans are
written to `harness/plans/`, evaluation reports to `harness/reports/`, and run artefacts to `harness/out/`.
See [`harness/README.md`](../harness/README.md).
