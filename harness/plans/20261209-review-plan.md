# Plan: code review, upgrade path and new-model roadmap

Date: 2026-12-09. Planner: sv-planner. Goal from orchestrator: `review`.
No prior eval reports exist (`harness/reports/` is empty), so there are no carried-over failures.

**Relationship to the batch-export plan.** `harness/plans/20261208-batch-export-plan.md` (tasks B-T1..B-T5, findings F1..F20)
is a **prerequisite** for this plan and is not repeated here. Findings below are numbered R1.. so they do not clash with F1..F20.
Several acceptance criteria below use the batch helper `$B` and the `BATCH ...` stdout line defined there. If the batch plan has
not landed when a task here is picked up, the Generator must do B-T1..B-T5 first.

## 1. Summary

**Goal.** (a) Review `src/` (about 40k lines) for correctness, memory, robustness and portability defects not already covered by
the batch plan. (b) Give a costed, ordered upgrade path for CMake, C++ standard, Qt and OpenGL, and the container.
(c) Plan new model data support, starting with a generic CF lat-lon reader.

**In scope.** Memory-safety and logic fixes (Phase A), a minimal test target with sanitizers so the Evaluator can check them
(Phase A), CMake/C++17 modernisation (Phase B), `QGLWidget` → `QOpenGLWidget` and an off-screen path (Phase C),
generic CF reader as a new `cf` model (Phase D). Later phases (Qt6, cubed-sphere tiles, MPAS) are specified as designs with cost
estimates and first tasks only.

**Out of scope.** Anything already in the batch plan (CLI, `-batch`, `BaseTranslator` init, `ufs_controller` `free`, YAML exceptions,
unknown model). Full core-profile rewrite of every renderer (contours, LIC, marching cubes, trajectories, picking); only UFS 2-D
fill gets a modern path here. Replacing `ncReader::handle_error`'s `exit(-1)` globally (partially done in batch T5; the rest is T6 here
only for the paths new tests hit). Performance tuning beyond R12.

### Container facts (from `harness/container/sif-packages.txt`)
Ubuntu 22.04, GCC 11.4, CMake 3.22.1, **Qt 5.15.3 already** (so "Qt5 → 5.15 LTS" is done; the work is removing deprecated APIs),
NetCDF-C 4.8.1, netcdf-c++4 4.3.1, GDAL 3.4.1, PROJ 8.2.1, Mesa 23.2 (llvmpipe gives GL 4.5 core / 4.5 compat), GLU 9.0.2.
`qt6-base-dev` 6.2.4 is available from the same apt repo but not installed.

## 2. Review findings (new; F1..F20 are in the batch plan)

| id | file:line | severity | issue | fix |
|---|---|---|---|---|
| R1 | src/ncreader/eaglereader.cpp:22,27 | critical | `~EagleReader` does `delete[] _time;` and later `if (NULL != _time) delete[] _time;`: double delete on every EAGLE reader destruction (heap corruption) | Delete once, then set to `nullptr`; better, hold arrays in `std::vector`/`std::unique_ptr<T[]>` (T2) |
| R2 | src/ncreader/eagleglobalreader.cpp:20,25 | critical | Same double `delete[] _time` | Same as R1 (T2) |
| R3 | src/ncreader/ncreader.cpp:93,217-218 | major | `_time_iso = new char[_nchars]` is leaked when `getChar("time_iso")` overwrites it; `time_iso` is `char(time,nchars)` with no NUL terminator, so `_timestring = _time_iso` reads past the buffer (synthetic file has `nchars=20` = exact length of an ISO time) | Drop the first allocation; build the string with `std::string(_time_iso, strnlen(_time_iso, _nchars))` (first record only) (T2) |
| R4 | src/ncreader/ncreader.cpp:173-174, 19-35 | minor | `_ak`/`_bk` are never deleted; `nc_get_att_float` into a buffer sized from `ak` length is also used for `bk` without checking `bk`'s length (overflow if `bk` is longer) | Query `bk` length separately; free in destructor (T2) |
| R5 | src/ncreader/ncbasereader.h:18,85; ufsgridreader.cpp; ufsincrementreader.cpp | minor | `NCBaseReader` has a defaulted destructor; `_dimsize` is never freed by any subclass. `close()` is called from subclass destructors only | Free `_dimsize` and close the file in `~NCBaseReader` (guard double close with `ncid=-1`) (T2) |
| R6 | src/ncreader/eaglereader.cpp, eagleglobalreader.cpp, ncreader.cpp | major (debt) | Three readers re-implement `NCBaseReader` (open, `getFloat`, `getVarSize`, `handle_error`) instead of deriving from it. Bugs (R1/R2) are copy-pasted | Rebase `EagleReader`/`EagleGlobalReader`/`ncReader` on `NCBaseReader` (T3) |
| R7 | src/ncreader/eaglereader.cpp:203-210 | minor | `nc_get_att_float` return codes for `latitude_of_projection_origin`, `longitude_of_central_meridian`, `standard_parallel` are ignored, so missing attributes silently keep hard-coded 38.5/262.5 defaults; `standard_parallel` length is not checked (1-element attr → `buf[1]` garbage) | Check status, check `nc_inq_attlen`, warn on fallback (T2) |
| R8 | src/ncreader/* (all `getFloat`) | major | `nc_get_var_float` does not apply `scale_factor`/`add_offset` and nothing handles `_FillValue`/`missing_value`. Fine for UFS history, wrong for packed CF data (ERA5, many GRIB-converted files) and fill-valued LAM edges (colour range spoiled by 9.96921e36) | `NCBaseReader::getFloatUnpacked` that applies packing and maps fill to NaN; min/max skip NaN (T15, needed by CF reader) |
| R9 | src/eaglelam/eaglelam_controller.cpp:507-516, 60-80 | critical | `unset_vector()` `free`s `u`, `v`, `_value` without nulling them; the destructor frees them again (double free / UAF after toggling vectors off). All arrays come from `getFloat` (`new[]`), so `free` is also a mismatched deallocation | `delete[]` + `= nullptr` (T4) |
| R10 | src/control/controller.cpp:150,228,277; src/eagle/eagle_controller.cpp:145,222; src/eagleglobal/eagleglobal_controller.cpp:189,266; src/eaglelam/eaglelam_controller.cpp:66-80,511-515 | major | `free()` on arrays from `new[]` (remaining sites after batch F8, which only fixed `ufs_controller`) | `delete[]` everywhere `getFloat/getDouble/get_fv/get_dv` results are released (T4) |
| R11 | src/shared/lister.cpp:34,59,84,115,130,145; src/shared/texturekeeper.cpp:32,53,74,99,112,125; src/ufsincr/ufsincr_viewer.cpp:220; src/eagle/eagle_viewer.cpp:171; src/eagleglobal/eagleglobal_viewer.cpp:171 | major | Bounds guards are written `(n >= _nx) && (n < 0)`, which is never true, so out-of-range indices write/read past `calloc`'d arrays. (`ufs_viewer.cpp:141` is batch F12; the rest are new) | `||`; also bail out when the array is NULL in `get_*` (T5) |
| R12 | src/translator/basetranslator.cpp:126..751 (sets) vs no `set_cb(NV_STATUS_CHANGED,false)` anywhere; src/ufs/ufs_viewer.cpp:131-132 | major (perf) | `NV_STATUS_CHANGED` is set by every UI action and never cleared, so every `draw()` calls `reset()` → `Lister::reinitialize` deletes all display lists and the full field is re-tessellated every frame. Display-list caching is dead code | Clear the flag in `BaseTranslator::paintGL` after `draw()` (T5) |
| R13 | src/ufs/ufs_viewer.cpp:164 vs 310,369; src/ufsincr/ufsincr_viewer.cpp:252 vs 479,556 | major (latent) | Cache key mismatch: lists are stored at `k = nlev-(zsec+1)` but looked up at `zsec`. Today hidden by R12; fixing R12 alone would make slider level `a` show the cached image of level `nlev-1-a` | Look up with the same `k` (T5, must land together with R12) |
| R14 | src/ufs/ufs_viewer.cpp (`sv = 1.0/(_valmax-_valmin)`, 28 sites repo-wide) | minor | Constant field → division by zero → inf/NaN texture coordinates (black or random image) | `sv = (range > 0) ? 1/range : 0` via one helper (T5) |
| R15 | src/coastline/coastline.cpp:29,50 | major | `exit -1;` is an expression statement (compares the function pointer), **not** a call. A missing shapefile continues with `poDS == NULL` and crashes later | Throw a `std::runtime_error` with the path (caught by batch F16 handler → exit 3) (T6) |
| R16 | src/coastline/coastline.cpp:15-21; src/shared/colorTable.cpp:141-147; src/shared/earth.cpp:12; src/stateboundary/stateboundary.cpp:96; src/eagle/eagle_controller.cpp:55; src/eagleglobal/eagleglobal_controller.cpp:74; src/ufsincr/ufsincr_controller.cpp:71; src/view/pixel_viewer.cpp:60 | minor | `strcpy/strcat` of `getenv` into `char[1024]` (overflow), `throw(errno)` (an int), `NV_HOME` NULL unchecked. 66 `sprintf/strcpy/strcat` sites overall | One helper `sv::home_path(const std::string& rel)` returning `std::string`, throws `std::runtime_error` with a hint (T6) |
| R17 | src/topography/topography.cpp:20,150,489 | minor | Hard-coded `/Users/starviewer/work/nv/data/earthimages/...` | Use `sv::home_path("data/...")` or a YAML key; missing file → warning and topography disabled (T6) |
| R18 | src/{eagle,eagleglobal,eaglelam,mpidemo,ufs,ufsincr,widget}/CMakeLists.txt:16; src/picking/CMakeLists.txt:18 | major | Hard-coded `/apps/spack-managed/.../mesa-glu-.../include` (Hera-only); `include_directories(...)` global in picking | `find_package(OpenGL REQUIRED COMPONENTS OpenGL GLX)` + `OpenGL::GLU` (T8) |
| R19 | yamlfiles/*.yaml (ufs, ufsincr, eagle, eagleglobal, eaglelam, mpidemo, hercules-*); active.sh:34-40; shell-in-container.sh:79-80; tst.sh | major | `/scratch*`, `/work2` paths; `active.sh` exports **`STARVIWERHOME`** (typo, so the real variable is unset) and `LD_PRELOAD`s a personal conda `libstdc++` | YAML `${VAR}` expansion (T7); site files keep paths only through `${SV_DATA}` etc.; fix typo; move personal scripts to `tools/site/` with a header comment (T7) |
| R20 | src/main/CMakeLists.txt:24-37, 127-130 | major | Batch F19 restated as a task: `ncreader/*.cpp`, `geometry.cpp`, `spreadsheet.cpp` compiled into the exe **and** the static libs → duplicate symbols → `--allow-multiple-definition`, which also hides ODR violations between different definitions | Remove the duplicates, remove the flag; fix real duplicates found by the linker (T8) |
| R21 | src/*/CMakeLists.txt | major (debt) | Every module re-does `find_package(Qt5...)`, `find_library(GLU)`, lists ~20 `${CMAKE_SOURCE_DIR}/<module>` include dirs, links `${NetCDF_LIBRARIES}` from env vars set by `bld.sh`; `file(GLOB_RECURSE ... *.h)` picks up stray files (e.g. `ufs_3dviewer.cpp.cube` is safe only by luck) | Target-based CMake: one top-level `find_package`, imported targets, `target_link_libraries(... PUBLIC dep)` carries include dirs (T8/T9) |
| R22 | src/CMakeLists.txt:7 | minor | `CMAKE_CXX_STANDARD 11` without `CMAKE_CXX_STANDARD_REQUIRED`/`CMAKE_CXX_EXTENSIONS OFF`; no warning flags | C++17, required, no extensions, `-Wall -Wextra` (warnings only) (T9) |
| R23 | src/{ufs/ufs_viewer.h:40, eagle/eagle_viewer.h:38, eagleglobal/eagleglobal_viewer.h:37, shared/earth.h:26, shared/axis.h:14, topography/topography.h:25, view/pixel_viewer.h:43, shared/marker.h:17} | major | Draw helpers derive from `QGLWidget`/`QOpenGLWidget` but are never shown; each instance owns a hidden widget and its own GL context while actually drawing into the translator's current context. Wastes contexts, and texture/list IDs created in `initializeGL` of a hidden widget can belong to the wrong context | Make them plain classes that draw in the caller's current context (T11) |
| R24 | src/translator/basetranslator.h:41 and 22 files including `<QGLWidget>` | major (upgrade) | `QGLWidget` (deprecated since Qt 5.4, removed in Qt 6), `updateGL`, `renderText` (11 sites), `grabFrameBuffer` | Port to `QOpenGLWidget` with a Compatibility-profile `QSurfaceFormat` (T12) |
| R25 | src/main/mainwindow.cpp:12-17 | minor (upgrade) | `QDesktopWidget`/`QApplication::desktop()` (deprecated 5.15, removed Qt 6) | `QGuiApplication::primaryScreen()->availableGeometry()` (T10) |
| R26 | src/picking/selecting.cpp:60-69, picking.cpp:45-76 | minor (upgrade) | Picking uses `GL_SELECT`/`glRenderMode`/`gluPickMatrix`: compat-only and slow in llvmpipe | Keep for now (works in compat profile); later replace with CPU ray-sphere pick (lon/lat from ray) – listed in Phase C later work |
| R27 | src/ufs/ufs_translator.h:19-23,72-74; ufs_translator.cpp:437-484; src/shader/ | minor | Dead experimental core-profile code (`#if 0`, references `:/shaders/*.glsl` that do not exist, no `.qrc`); `src/shader/` is not in any CMakeLists | Remove the dead block in T12; T14 adds a real shader path with sources in `src/render/` and a `.qrc` |
| R28 | src/ufsincr/ufsincr_viewer.cpp:341-368 | minor | `#if 0` block with `glutSwapBuffers`/GLUT fonts; `freeglut3-dev` is in the container only for this dead code | Delete the block; drop freeglut from the dev image once nothing includes it (T10) |
| R29 | src/main/CMakeLists.txt:100-101, src/CMakeLists.txt | minor | OpenMP is required and linked, but every `#pragma omp` is commented out (10 sites). No thread-safety problem today, but a misleading dependency; enabling the commented `parallel for` around `glBegin` would be wrong (GL calls are not thread-safe) | Keep the dependency (cheap), add a comment; any future OpenMP must only parallelise CPU-side array fills (e.g. vertex buffers in T14), never GL calls |

Not a defect, recorded for planning: `src/shared/{dmapgci,gcinout,icfell}.f` are called from `locator` (`extern "C" gcinout_`), so the
Fortran language and `gfortran` link must stay until locator's great-circle code is rewritten in C++.

## 3. Tasks

Order and priority. Phase A fixes crashes that the Evaluator can see, so it comes first. Phase B makes the build honest
(no hidden duplicate symbols) before the big Qt/GL refactor. Phase C depends on B. Phase D needs A (R8 unpacking, T1 test target)
but not C, so it can run in parallel with C.

| # | ID | Pri | Title | Depends on |
|---|---|---|---|---|
| A | T1 | P0 | Test target `sv_tests` + `SV_SANITIZE` option + synthetic EAGLE test data | batch plan |
| A | T2 | P0 | Reader memory safety (R1–R5, R7) | T1 |
| A | T3 | P1 | Rebase EAGLE/UFS readers on `NCBaseReader` (R6) | T2 |
| A | T4 | P0 | Controller deallocation fixes (R9, R10) | T1 |
| A | T5 | P1 | Bounds guards, display-list cache, zero-range (R11–R14) | batch plan |
| A | T6 | P1 | Path helper, coastline no-op exit, topography paths (R15–R17) | batch plan |
| A | T7 | P1 | YAML `${VAR}` expansion and removal of HPC paths (R19) | T6 |
| B | T8 | P1 | CMake: remove duplicate sources and `--allow-multiple-definition`, OpenGL targets (R18, R20) | T2 |
| B | T9 | P2 | CMake target-based deps + C++17 + warnings (R21, R22) | T8 |
| C | T10 | P2 | Remove Qt-deprecated APIs; build with `QT_DISABLE_DEPRECATED_BEFORE=0x050F00` (R25, R28) | T9 |
| C | T11 | P2 | Draw helpers stop being widgets (R23) | T10 |
| C | T12 | P2 | `BaseTranslator`: `QGLWidget` → `QOpenGLWidget` (compat profile) (R24, R27) | T11 |
| C | T13 | P2 | Off-screen batch without X (`QT_QPA_PLATFORM=offscreen`/EGL) | T12 |
| C | T14 | P3 | Modern (VBO + shader) renderer for UFS 2-D fill, legacy kept | T12 |
| D | T15 | P1 | `NCBaseReader` unpacking + fill handling (R8) | T2 |
| D | T16 | P1 | Generic CF lat-lon reader `CFReader` + unit tests | T15 |
| D | T17 | P1 | `cf` model wiring (reuse UFS module through a reader interface) | T16 |
| Later | T18 | P3 | Qt6 dual build (`SV_QT_MAJOR=6`) | T12 |
| Later | T19 | P3 | FV3 native cubed-sphere tiles (`ufstile` model) | T17 |
| Later | T20 | P3 | MPAS unstructured mesh (design + reader first) | T17 |

### Common evaluator setup
Same as the batch plan (Git Bash on the Windows host, `SV=harness/scripts/sv-container.sh`, `SV_RUNTIME=docker`, `$B` batch helper).
New helpers introduced by T1:
```bash
$SV exec 'cmake -S src -B build-asan -DSV_SANITIZE=ON -DSV_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Debug && cmake --build build-asan -j8 && ctest --test-dir build-asan --output-on-failure'
ASAN='ASAN_OPTIONS=detect_leaks=1:abort_on_error=0 LSAN_OPTIONS=suppressions=harness/compare/lsan.supp'
```
Leak checks in GUI/batch runs are limited to "no ASan **error** report" (heap-use-after-free, double-free, overflow, alloc-dealloc-mismatch);
leaks from Qt/Mesa are suppressed. `ctest` reader tests must be leak-clean (no suppressions needed there: they do not touch Qt or GL).

---

### Phase A: correctness

#### T1: test target, sanitizer option, synthetic EAGLE data (P0)
- **Files:** `src/CMakeLists.txt` (options `SV_SANITIZE` → `-fsanitize=address,undefined -fno-omit-frame-pointer` on compile and link for all targets; `SV_BUILD_TESTS` → `enable_testing()` + `add_subdirectory(tests)`); new `src/tests/CMakeLists.txt`, `src/tests/test_readers.cpp` (plain `main`, `CHECK(cond)` macro, returns non-zero on failure; no test framework dependency); `harness/scripts/make_test_data.py` (add `--eagle` producing `harness/testdata/eagle_lam_synth.nc` and `eagle_global_synth.nc` with the dims/vars `EagleReader`/`EagleGlobalReader` read: `x`,`y`,`time`(int64),`longitude`,`latitude`, `CRS` with Lambert attributes, one field `t2m`); new `harness/compare/lsan.supp` (`leak:libQt5*`, `leak:libGLX_mesa`, `leak:libgallium*`, `leak:libfontconfig`).
  Note: `make_test_data.py` and `lsan.supp` live under `harness/`; the Generator is allowed to edit them for this task (they are test inputs, not reports).
- **Change.** `test_readers` opens `ufs_synth.nc` with `ncReader` and checks `nlon=192, nlat=96, nlev=32`, `v2d` contains `pressfc`, `getFloat("tmp")` length 192·96·32·1, min/max of `pressfc` equal the reference below; then destroys the reader. The EAGLE checks are added in T2 (they crash today, by design of the test).
  Test data path from `SV_TESTDATA` env or `${CMAKE_SOURCE_DIR}/../harness/testdata`.
- **Risk:** low. Default build is unchanged (options OFF).
- **Acceptance:**
  - A1.1 `$SV build` passes (default options, warning count unchanged).
  - A1.2 `$SV testdata` (extended) creates `ufs_synth.nc`, `eagle_lam_synth.nc`, `eagle_global_synth.nc`; `$SV exec 'ncdump -h harness/testdata/eagle_lam_synth.nc'` shows `CRS:grid_mapping_name = "lambert_conformal_conic"`.
  - A1.3 The ASan build + `ctest` command above passes with `1/1 tests passed` and no ASan report.
  - A1.4 `$SV stats harness/testdata/eagle_lam_synth.nc t2m` prints finite min/max/mean (record them in the report as the EAGLE reference).

#### T2: reader memory safety (P0)
- **Files:** `src/ncreader/{eaglereader,eagleglobalreader,ncreader,ncbasereader,ufsgridreader,ufsincrementreader}.{h,cpp}`, `src/tests/test_readers.cpp`.
- **Change.** R1/R2: single delete + nullptr (or `std::unique_ptr<T[]>`), initialise every owned pointer to `nullptr` in the header. R3: drop first `_time_iso` alloc, `strnlen`-bounded string. R4: query `bk` length, free `_ak/_bk`. R5: `~NCBaseReader` frees `_dimsize` and closes if `ncid >= 0`; subclasses stop calling `close()` themselves (or `close()` sets `ncid=-1` so a second call is a no-op). R7: check attribute status and length, `cerr` warning on fallback.
  Extend `test_readers`: construct+destroy `EagleReader`, `EagleGlobalReader` on the synthetic files 3× each; check `time_iso` string length ≤ `nchars` and equals the value written by `make_test_data.py`.
- **Risk:** low.
- **Acceptance:**
  - A2.1 ASan `ctest` passes; before the fix the EAGLE case reports `attempting double-free` (Evaluator may confirm by `git stash`, optional).
  - A2.2 `$SV exec "$ASAN $B -batch -o harness/out/batch/t2.png; echo rc=\$?"` (ASan build of the exe, UFS) → rc 0 and no `ERROR: AddressSanitizer` in stderr. Image AE vs the non-ASan default render ≤ 0.1 %.
  - A2.3 `grep -n 'delete\[\] _time' src/ncreader/eagle*reader.cpp` shows exactly one per file.

#### T3: rebase readers on `NCBaseReader` (P1)
- **Files:** `src/ncreader/{eaglereader,eagleglobalreader,ncreader}.{h,cpp}`, `src/ncreader/ncbasereader.{h,cpp}` (add `getInt64`, `hasVar`, `hasAtt`, protected `nc_check(status, what)` that throws `std::runtime_error("<file>: <what>: <nc_strerror>")` instead of `exit(-1)`).
- **Change.** Subclasses keep their public method names (`get_fv`, `get_dv`, `getFloat`, …) so controllers compile unchanged; duplicated open/getFloat/getVarSize/handle_error bodies are deleted (expected net −300 lines). `handle_error` becomes a thin wrapper around `nc_check`; the batch plan's F16 catch in `main` turns the throw into exit 3.
- **Risk:** medium (three model paths). Keep signatures identical.
- **Acceptance:**
  - A3.1 `$SV build` passes; `git diff --stat src/ncreader` shows net line reduction.
  - A3.2 ASan `ctest` passes (all readers).
  - A3.3 Batch UFS checks A2.3/A3.x of the batch plan still pass (pressfc min/max within rel 1e-6).
  - A3.4 A YAML pointing to a non-existent NetCDF file → batch rc 3 with a message containing the file path and `No such file` (previously exit 255 with only the NetCDF message).

#### T4: controller deallocation (P0)
- **Files:** `src/control/controller.cpp`, `src/eagle/eagle_controller.cpp`, `src/eagleglobal/eagleglobal_controller.cpp`, `src/eaglelam/eaglelam_controller.{h,cpp}`.
- **Change.** Every array obtained from a reader is released with `delete[]` and the pointer set to `nullptr` (R9, R10). Initialise `_xGrid`, `_yGrid`, `v` to `nullptr` in the EAGLELAM constructor (only `_value,u,lon,lat` are today). Remove the odd `if(NULL != lic) exit(-1)` in `~EAGLELAM_Controller` if it is still reachable (replace with `delete lic`).
- **Risk:** low.
- **Acceptance:**
  - A4.1 `grep -rnE 'free\((_value|u|v|lon|lat|_xGrid|_yGrid)\)' src` returns nothing.
  - A4.2 ASan build: `$SV exec "$ASAN LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a build-asan/main/starviewer -yaml harness/testdata/eaglelam-synth-config.yaml -batch -o harness/out/batch/eaglelam.png; echo rc=\$?"` → no `alloc-dealloc-mismatch` / `double-free` report (rc 0 expected if the batch plan's generic path supports eaglelam; rc ≠ 0 without an ASan report is acceptable and must be noted). The Evaluator writes the YAML pointing at `eagle_lam_synth.nc`.

#### T5: bounds guards, display-list cache, zero range (P1)
- **Files:** `src/shared/lister.cpp`, `src/shared/texturekeeper.cpp`, `src/ufs/ufs_viewer.cpp`, `src/ufsincr/ufsincr_viewer.cpp`, `src/eagle/eagle_viewer.cpp`, `src/eagleglobal/eagleglobal_viewer.cpp`, `src/translator/basetranslator.cpp`, new `src/shared/util.h` helper `inline double inv_range(double lo, double hi)`.
- **Change.** R11: `||` in all guards; `get_*` return 0 when out of range or array NULL. R12: in `BaseTranslator::paintGL`, after the model's `draw()`, `nvoptions->set_cb(NV_STATUS_CHANGED, false)`. R13: in the UFS/UFSINCR viewers, look up `lister->get_zid(k)` with `k = _nlev-(zsec+1)` (the same index used by `set_zid`); same audit for x/y (they use `i`/`j` = slider values, consistent). R14: replace the 28 `sv = 1.0/(_valmax-_valmin)` with `inv_range`.
  Add a `test_lister` case to `sv_tests` (bounds only; `Lister::setup` must not call GL, `reinitialize` calls `glIsList` only for non-zero ids, so a fresh Lister is testable without a context — verify, otherwise skip that case).
- **Risk:** medium. R12 without R13 shows wrong levels; both must land in this task. Evaluator must test level changes inside one process.
- **Acceptance:**
  - A5.1 `$SV build` passes, `ctest` passes.
  - A5.2 Batch `-var tmp -level 0` and `-level 31` give the stats in §4 and images that differ (AE > 1 %).
  - A5.3 Same-process level switch (the stale-cache case): with the batch plan's GUI path, the Evaluator runs `xvfb-run` + `xdotool` is not reliable; instead the Generator adds a hidden env var `SV_DEBUG_LEVEL_SEQUENCE="0,31,0"` read only in batch mode that renders the listed levels in sequence into one process and saves `out-<k>.png` for each. Check `out-0.png` (first) and `out-0.png` (third, saved as `out-0b.png`) are identical (AE = 0) and differ from `out-31.png`. Reject if the third image equals level 31.
  - A5.4 A synthetic constant field (Evaluator creates `const2d` = 5.0 via netCDF4 in a copy of `ufs_synth.nc`) renders with rc 0, `min=max=5`, and a uniform-colour image is accepted for this case only if rc is 4 with message `uniform image` (batch plan rule) — no crash, no NaN in the BATCH line except `mean`.

#### T6: path helper, coastline exit, topography (P1)
- **Files:** new `src/shared/svpaths.{h,cpp}` (`std::string sv::home()`, `std::string sv::home_path(const std::string&)`, throw `std::runtime_error("STARVIEWERHOME is not set; export STARVIEWERHOME=<repo root>")`); `src/coastline/coastline.cpp`, `src/shared/colorTable.cpp`, `src/shared/earth.cpp`, `src/stateboundary/stateboundary.cpp`, `src/eagle/eagle_controller.cpp`, `src/eagleglobal/eagleglobal_controller.cpp`, `src/ufsincr/ufsincr_controller.cpp`, `src/view/pixel_viewer.cpp`, `src/topography/topography.cpp`.
- **Change.** R15: replace `exit -1;` with `throw std::runtime_error("cannot open coastline shapefile: " + path)`. R16: all `getenv`+`strcpy` sites use `sv::home_path`; `throw(errno)` removed. `NV_HOME` → `STARVIEWERHOME` (pixel shaders path) with a NULL check. R17: topography uses `sv::home_path("data/earthimages/land_shallow_topo_2048.jpg")`; missing file → `cerr` warning, topography disabled, not fatal.
- **Risk:** low.
- **Acceptance:**
  - A6.1 `grep -rn 'exit -1\|throw(errno)\|/Users/starviewer' src` is empty.
  - A6.2 YAML with `coastline.name: /nonexistent.shp` → batch rc 3, message contains `/nonexistent.shp` (today: segfault or later crash).
  - A6.3 `env -u STARVIEWERHOME` batch → rc 3 with the new hint (batch plan A5.5 still passes).

#### T7: YAML variable expansion, HPC paths out of the repo configs (P1)
- **Files:** `src/shared/yamlhandler.{h,cpp}` (expand `${NAME}` and `${NAME:-default}` in every string scalar read; unknown variable without default → `std::runtime_error`), `yamlfiles/*.yaml`, `active.sh`, `shell-in-container.sh`, `tst.sh` (move to `tools/site/` with a "site-specific example" header; fix `STARVIWERHOME` typo; remove `LD_PRELOAD` of the personal conda lib or guard it behind `SV_PRELOAD`).
- **Change.** Replace absolute data roots with `${SV_DATA}` (model data) and `${STARVIEWERHOME}` (repo assets: `earth.bmp`, GSHHG, colormaps). Keep the Hera/Hercules values in a comment at the top of each file so users know what to export. Relative paths keep the batch plan's semantics (relative to cwd).
- **Risk:** low; behaviour change for users who run old YAMLs: absolute paths still work.
- **Acceptance:**
  - A7.1 `grep -rnE '/scratch[0-9]*/|/work2?/' yamlfiles src *.sh tools 2>/dev/null | grep -v '^\S*:\s*#'` is empty (comments allowed).
  - A7.2 `harness/testdata/ufs-synth-config.yaml` rewritten by the Evaluator to use `${STARVIEWERHOME}/data/earth.bmp` renders identically (AE = 0) to the absolute-path version.
  - A7.3 `${NO_SUCH_VAR}` in `input.data` → batch rc 3, message names `NO_SUCH_VAR`.

### Phase B: build modernisation

#### T8: remove duplicate sources and `--allow-multiple-definition`; OpenGL targets (P1)
- **Files:** `src/main/CMakeLists.txt`, `src/CMakeLists.txt`, all module `CMakeLists.txt` with `/apps/spack-managed` (eagle, eagleglobal, eaglelam, mpidemo, ufs, ufsincr, widget, picking, translator comment), `bld.sh`.
- **Change.** 1) `add_executable(starviewer ...)` lists only `src/main/*.cpp`. 2) Remove `LINK_FLAGS -Wl,--allow-multiple-definition` and the empty `--start-group/--end-group`. 3) If the linker then reports real duplicates or circular static-lib dependencies, fix the duplicate definitions (move to one `.cpp`) and declare the missing `target_link_libraries` edges (e.g. `ncreader → shared`, `view → geometry`); only as a last resort wrap the module libs in `$<LINK_GROUP:RESCAN,...>` (needs CMake 3.24, not available) or `-Wl,--start-group ... --end-group` **around the libs**. 4) Top-level `set(OpenGL_GL_PREFERENCE GLVND)` + `find_package(OpenGL REQUIRED COMPONENTS OpenGL GLX)`; modules link `OpenGL::GL OpenGL::GLU`; delete `find_path(GLU_INCLUDE_DIR ... /apps/...)` and `include_directories(/apps/...)`. 5) `bld.sh` stops passing `-lOpenGL -lGL -lGLU -lX11 -lXrender -Wl,--copy-dt-needed-entries` via `CMAKE_EXE_LINKER_FLAGS` if the build passes without them (keep `X11 Xext Xrender` as explicit link items).
- **Risk:** medium (link order with static libs and circular deps). Changes are mostly CMake lines (< 200).
- **Acceptance:**
  - A8.1 `$SV build` passes; `grep -rn 'allow-multiple-definition\|/apps/spack' src bld.sh` is empty.
  - A8.2 `$SV exec 'nm -C --defined-only build/main/CMakeFiles/starviewer.dir/*.o | grep -c ncReader::'` is 0 (reader objects no longer in the exe dir).
  - A8.3 Batch plan UFS checks still pass (pressfc stats, smoke PASS), image AE vs pre-change ≤ 0.1 %.
  - A8.4 Report lists every duplicate symbol the linker reported once the flag was removed and how each was resolved.

#### T9: target-based dependencies, C++17, warnings (P2)
- **Files:** `src/CMakeLists.txt` (`cmake_minimum_required(VERSION 3.16)`, `CMAKE_CXX_STANDARD 17`, `_REQUIRED ON`, `_EXTENSIONS OFF`, one `find_package` each for Qt5 (Core Gui Widgets OpenGL), GDAL, yaml-cpp, OpenMP, netCDF), new `src/cmake/FindNetCDFTargets.cmake` (try `find_package(netCDF CONFIG)` → `netCDF::netcdf`; fallback `pkg_check_modules(NETCDF IMPORTED_TARGET netcdf)` → alias `SV::netcdf`; same for `netcdf-cxx4` → `SV::netcdf_cxx`), all module `CMakeLists.txt` (drop per-module `find_package`, drop `${CMAKE_SOURCE_DIR}/<other module>` include lists in favour of `target_link_libraries(<mod> PUBLIC <dep>)` with each lib exporting `PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}`), `bld.sh` (drop `NetCDF_*` env/cache vars).
- **Change.** Mechanical but touches ~27 files; keep each module's source list as is (globs allowed but restrict to `*.cpp *.h *.f`). Add `target_compile_options(<all> PRIVATE -Wall -Wextra)` via one function `sv_module(<name>)` in `src/cmake/sv.cmake`. Do not add `-Werror`.
- **Risk:** medium. If the diff exceeds ~400 lines, split into T9a (netCDF/yaml/GDAL targets + C++17) and T9b (include-dir cleanup).
- **Acceptance:**
  - A9.1 `$SV build` passes from a clean `build/` with **no** `-DNetCDF_*` arguments; `grep -rn 'include_directories(' src --include=CMakeLists.txt` is empty.
  - A9.2 `grep -n CMAKE_CXX_STANDARD src/CMakeLists.txt` shows 17; `build/compile_commands.json` (enable `CMAKE_EXPORT_COMPILE_COMMANDS`) contains `-std=c++17`.
  - A9.3 Warning count recorded in the report as the new baseline (`grep -c 'warning:' harness/out/build.log`); no new *errors*.
  - A9.4 Smoke + batch UFS stats unchanged; ASan `ctest` passes.

### Phase C: Qt and OpenGL

Recommended order and cost (estimates for one developer familiar with the code):

| step | what | cost | risk | why this order |
|---|---|---|---|---|
| 1 | T10 deprecated-API cleanup under Qt 5.15 | 0.5 d | low | Gives a compiler-checked list of what Qt 6 removes |
| 2 | T11 helpers stop being widgets | 1–2 d | medium | Must precede T12: a `QOpenGLWidget` renders into an FBO, so helpers that own their own context break it |
| 3 | T12 `QGLWidget` → `QOpenGLWidget` (compat profile 2.1) | 2–3 d | high | Keeps all 144 `glBegin` sites, 83 display lists, GLU and `GL_SELECT` working (Mesa compat profile supports them) |
| 4 | T13 off-screen rendering | 0.5–1 d | medium | Only possible after T12 (`QOpenGLWidget::grabFramebuffer` works with the offscreen QPA / EGL) |
| 5 | T14 modern renderer for UFS 2-D fill | 3–5 d | medium | Proves the VAO/VBO/shader path on the hottest code; legacy remains default until parity |
| 6 | T18 Qt 6 dual build | 2 d | medium | After 1–3 the remaining Qt6 delta is CMake + `QOpenGLWidget` moving to `Qt6::OpenGLWidgets` |
| 7 | (not planned) port contours, LIC, isosurface, trajectories, coastline, picking to core profile | 3–6 wk | high | Only needed for core-only drivers (macOS) or GPU performance; llvmpipe keeps compat |

#### T10: remove Qt-deprecated APIs (P2)
- **Files:** `src/CMakeLists.txt` (`add_compile_definitions(QT_DISABLE_DEPRECATED_BEFORE=0x050F00)`), `src/main/mainwindow.{h,cpp}` (R25), any file the compiler flags (expected: `QString::SkipEmptyParts`, `QDesktopWidget`, `QTime::start/elapsed`, `qrand`, `QMatrix`); `src/ufsincr/ufsincr_viewer.cpp` (R28 dead GLUT block); container dev recipe (`harness/container/starviewer.def`, `Dockerfile`) drop `freeglut3-dev` if no `glut` include remains.
- **Change.** Mechanical replacements. `QGLWidget` itself is not disabled by this macro (it is in QtOpenGL), so this task does not touch it.
- **Risk:** low.
- **Acceptance:** A10.1 build passes with the macro defined; A10.2 `grep -rn 'QDesktopWidget\|glut' src` is empty; A10.3 smoke PASS and batch stats unchanged.

#### T11: draw helpers stop being widgets (P2)
- **Files:** `src/ufs/ufs_viewer.{h,cpp}`, `src/eagle/eagle_viewer.{h,cpp}`, `src/eagleglobal/eagleglobal_viewer.{h,cpp}`, `src/shared/{earth,axis,marker}.{h,cpp}`, `src/topography/topography.{h,cpp}`, `src/view/pixel_viewer.{h,cpp}`, and their owners (`*_translator.cpp`, `*_controller.cpp`).
- **Change.** Base class becomes nothing (or `protected QOpenGLFunctions_2_1` initialised lazily with `QOpenGLContext::currentContext()` on first draw). GL resource creation moves from `initializeGL` to an explicit `init_gl()` called by the translator's `initializeGL`. `renderText` calls in `axis.cpp`/`marker.cpp` become a list of `(QVector3D pos, QString text)` that the translator projects (`gluProject` or `QMatrix4x4`) and draws with `QPainter` after GL. Helpers must not call `makeCurrent`, `updateGL` or `swapBuffers`.
  If the diff grows past ~400 lines, split per model: T11a UFS + shared (earth/axis/marker/topography), T11b EAGLE/EAGLEGLOBAL + pixel_viewer.
- **Risk:** medium (texture IDs now created in the right context; labels move to QPainter).
- **Acceptance:**
  - A11.1 `grep -rn 'public QGLWidget\|public QOpenGLWidget' src --include=*.h` lists only `basetranslator.h` (and `mpitranslator` if it is a real window).
  - A11.2 Batch UFS default image AE vs the pre-change baseline ≤ 1 % (labels may shift by a pixel); stats unchanged; coastlines and globe texture still visible (Evaluator inspects the PNG).
  - A11.3 `QT_LOGGING_RULES="qt.qpa.gl=true"` batch run: number of `QOpenGLContext` creations logged ≤ 2 (was one per helper).

#### T12: `BaseTranslator` → `QOpenGLWidget` (P2)
- **Files:** `src/translator/basetranslator.{h,cpp}`, all `*_translator.{h,cpp}` (`updateGL()` → `update()`, `grabFrameBuffer` → `grabFramebuffer`, `renderText` → QPainter overlay, `setAutoBufferSwap` removal), `src/main/main.cpp` (`QSurfaceFormat fmt; fmt.setVersion(2,1); fmt.setProfile(QSurfaceFormat::CompatibilityProfile); fmt.setDepthBufferSize(24); QSurfaceFormat::setDefaultFormat(fmt);` **before** `QApplication`), batch plan's `renderToImage` (becomes `grabFramebuffer()`; the window-grab fallback stays), `src/ufs/ufs_translator.{h,cpp}` (delete R27 dead block and unused `QOpenGLFunctions_3_3_Core` members), CMake (`Qt5::OpenGL` dependency removed where only `QGLWidget` needed it).
- **Change.** `paintGL` no longer clears to black then sets background (batch F15): set clear colour, then clear. Picking (`GL_SELECT`) is kept; call `makeCurrent()` before it since `QOpenGLWidget` only has a current context inside `paintGL`. Display lists are created inside `paintGL` only.
- **Risk:** high. QOpenGLWidget renders into an FBO: anything that read the front/back buffer or called `swapBuffers` breaks. Keep a branch-level escape hatch: compile-time `SV_LEGACY_QGLWIDGET=ON` keeps the old base class for one release (only if cheap; otherwise rely on git).
- **Acceptance:**
  - A12.1 `grep -rn 'QGLWidget\|updateGL\|grabFrameBuffer\|renderText' src` is empty.
  - A12.2 Smoke PASS; batch `grab=fb` (no window-grab fallback needed); default image AE vs pre-T12 baseline ≤ 1 %, labels present (Evaluator inspects).
  - A12.3 All §4 UFS stats unchanged; determinism AE = 0 across two runs.
  - A12.4 GUI picking: Evaluator runs the GUI under Xvfb, `xdotool mousemove 512 384 click 1` with Inspector open (or the batch-mode debug hook if Generator adds `SV_DEBUG_PICK=512,384`), and the reported lon/lat is within 2 grid cells of the analytically expected point for the default camera. If no automated hook exists, mark as manual.

#### T13: off-screen batch without X (P2)
- **Files:** `src/main/main.cpp`, `src/main/batchrunner.cpp` (from the batch plan), `harness/container/Dockerfile.sif-test` only if a package is missing (`libegl1`, `libegl-mesa0` are already in the .sif).
- **Change.** In batch mode with no `DISPLAY`, set `QT_QPA_PLATFORM=offscreen` (or `eglfs` if offscreen gives no GL) before `QApplication` instead of exiting 6; the translator is not shown, it is resized and rendered through `grabFramebuffer()`. Exit 6 remains when neither works (context creation fails). Addresses comparison.md idea #9 and the "Headless rendering" row (EGL/OSMesa equivalent).
- **Risk:** medium (Qt's offscreen QPA needs `QT_QPA_OFFSCREEN_NO_GLX` / EGL support compiled in; verify `qt5-offscreen` plugin presence in the .sif first).
- **Acceptance:**
  - A13.1 `$SV exec 'env -u DISPLAY LIBGL_ALWAYS_SOFTWARE=1 build/main/starviewer -yaml harness/testdata/ufs-synth-config.yaml -batch -o harness/out/batch/offscreen.png; echo rc=$?'` → rc 0, `grab=fb`.
  - A13.2 `compare -metric AE` vs the Xvfb render of the same view ≤ 1 % of pixels.
  - A13.3 `harness/scripts/smoke_test.sh` still passes under Xvfb.

#### T14: modern renderer for UFS 2-D fill (P3)
- **Files:** new `src/render/fieldrenderer.{h,cpp}` (`QOpenGLShaderProgram`, `QOpenGLVertexArrayObject`, `QOpenGLBuffer`; GLSL 1.20 + 3.30 variants chosen at runtime), `src/render/shaders/field.{vert,frag}`, `src/render/render.qrc`, `src/render/CMakeLists.txt`; `src/ufs/ufs_viewer.cpp` (`_sphereDisplay`/`_flatDisplay` call the renderer when `nvoptions` says `modern`); `src/shared/yamlhandler.cpp` (`view.renderer: legacy|modern`, default `legacy`).
- **Change.** Build one interleaved VBO per (level, sphere|flat) with position + scalar; colour lookup through the existing 1-D texture in the fragment shader; camera matrices read from the fixed-function stacks (`glGetFloatv(GL_MODELVIEW_MATRIX)`) so the rest of the scene is unchanged. Vertex generation may use `#pragma omp parallel for` (CPU only, R29). Coastline still drawn by legacy code on top.
- **Risk:** medium. Mixing compat GL and shaders is legal in a compatibility context.
- **Acceptance:**
  - A14.1 Batch with `view.renderer: modern` vs `legacy` for `pressfc` and `tmp` level 15: PSNR ≥ 35 dB (`compare -metric PSNR`), or AE ≤ 2 % (edge pixels differ due to interpolation).
  - A14.2 Wall time of a 10-level sequence (`SV_DEBUG_LEVEL_SEQUENCE` from T5) is not slower than legacy (report both numbers).
  - A14.3 `legacy` stays bit-identical to pre-T14 (AE = 0).

### Phase D: new model data

**Grid-type survey and mapping to existing code.**

| grid | example data | existing code that fits | plan |
|---|---|---|---|
| Regular / Gaussian lat-lon, 1-D `lon`,`lat` | UFS history (done), GFS/GEFS 0.25° post, ERA5, CMIP | UFS geometry/viewer (`_lon[i]`, `_lat[j]` 1-D, `QUAD_STRIP` per row) | T16/T17 generic CF reader, reuse UFS module |
| FV3 cubed-sphere tiles (6 × `grid_xt`,`grid_yt`, 2-D geolon/geolat per tile) | UFS restart/`atmf*.tile?.nc`, orog files | `ufsincr` already reads C96 tiles and `geolon`/`geolat` via `UFSGridReader` and builds sphere coordinates per tile (`ufsincr_geometry.cpp:59-75`) | T19: `ufstile` model reusing ufsincr geometry |
| LAM Lambert conformal / rotated pole, 2-D lat/lon | EAGLE LAM (done), RRFS, HRRR, WRF | `eaglelam` + `stateboundary/mapprojection.h` (Lambert, Mercator, polar) | CF reader can detect `grid_mapping` and route to eaglelam geometry later |
| Unstructured Voronoi (MPAS) | MPAS-A `history.*.nc` + static/grid file | none (enum `MPAS=0x0100` and the `"mpas"` YAML string exist but no parser: batch F6 path) | T20 |

No real CF/MPAS/tile sample is in the repo (only `harness/testdata/ufs_synth.nc`), so headers below are the documented conventions;
the Generator must create synthetic files with exactly these layouts and the Evaluator records `ncdump -h` in the report.

#### T15: `NCBaseReader` unpacking and fill values (P1)
- **Files:** `src/ncreader/ncbasereader.{h,cpp}`, `src/tests/test_readers.cpp`, `harness/scripts/make_test_data.py` (`--cf` writes `harness/testdata/cf_synth.nc`: `t2m(time,lat,lon)` stored as `short` with `scale_factor=0.002`, `add_offset=273.15`, `_FillValue=-32767` on a 10×10 box; `t(time,level,lat,lon)` float with `missing_value=1e20` on one level's polar cap).
- **Change.** `float* getFloatUnpacked(const char* var)` reads with `nc_get_var_float`, then for each value: raw==fill or raw==missing (compare on the **raw** type before scaling, so read packed vars as their native type) → `NaN`; else `raw*scale+offset`. `valid_min/valid_max/valid_range` respected. Existing `getFloat` unchanged (UFS path stays bit-identical).
- **Risk:** low.
- **Acceptance:** A15.1 `ctest`: `cf_synth.nc` `t2m` unpacked min/max/mean (ignoring NaN) equal `field_stats.py` within rel 1e-6 (the Evaluator must confirm `field_stats.py` applies `netCDF4` auto-mask/scale, which it does by default); NaN count equals the fill box size (100 × ntime).

#### T16: generic CF lat-lon reader (P1)
- **Files:** new `src/ncreader/cfreader.{h,cpp}` (derives from `NCBaseReader`), `src/tests/test_readers.cpp`, `src/ncreader/CMakeLists.txt` (glob picks it up; check).
- **Change.** Coordinate detection order per dimension variable: `axis` attr (`X/Y/Z/T`) → `standard_name` (`longitude`, `latitude`, `air_pressure`, `time`…) → `units` (`degrees_east`, `degrees_north`, `hPa|Pa|m|level`, `<unit> since <date>`) → name heuristics (`lon|longitude|x`, `lat|latitude|y`, `lev|level|plev|isobaricInhPa|pfull`, `time|valid_time`). Normalise to what the UFS geometry expects: lon in [0,360) ascending (record the roll offset and apply it to every field read), lat north→south like UFS (record flip), vertical index 0 = top (record flip from `positive` attr / pressure ordering). Classify variables as 2-D `(T?,Y,X)` and 3-D `(T?,Z,Y,X)`; reject others with a warning. Time: parse `units` with a minimal `since` parser to produce ISO strings (gregorian/standard/proleptic_gregorian/noleap; other calendars → raw numbers). Uses `getFloatUnpacked`.
  Exposed API mirrors the subset of `ncReader` used by the UFS controller/geometry: `get_nlon/nlat/nlev/ntim`, `get_lon/lat/lev` (double*), `get_timestring(t)`, `getV2dNames/getV3dNames`, `getFloat(name)` (already reordered and unpacked).
- **Risk:** medium (heuristics). Keep under 400 lines; time parsing may be a separate small file.
- **Acceptance:**
  - A16.1 `ctest` cases on `cf_synth.nc` (lon −180..179 ascending, lat −90..90 ascending, `level` in hPa ascending, `time` "hours since 2026-01-01 00:00:00"): reader reports lon[0]=0 and ascending, lat[0]=90, lev[0] is the smallest pressure, first time `2026-01-01T00:00:00`; `t2m` at a probed (lon,lat) equals the value `field_stats.py`/netCDF4 gives at the same geographic point (tolerance 1e-6 rel).
  - A16.2 Same reader on `ufs_synth.nc` (it is CF-like enough: `grid_xt`/`grid_yt` with `degrees_E/N` units) gives the same `pressfc` min/max as `ncReader` (shows genericity). If `degrees_E` is not recognised, the test documents it and the reader adds the alias.

#### T17: `cf` model wiring (P1)
- **Files:** `src/shared/nvoptions.h` (`CF = 0x0400` in `ModelType`), `src/main/mainwindow.cpp` (`"cf"` → `CF` in the string map, `case CF:` in `_setup()` and in the second dispatch site, i.e. the per-model `switch` that creates the widgets), `src/main/modelparserFactory.h` (`case ModelType::CF`), new `src/main/cfparser.{h,cpp}`, `src/main/CMakeLists.txt` (add `cfparser.cpp`), `src/ufs/ufs_controller.{h,cpp}` and `src/ufs/ufs_geometry.{h,cpp}` (take an abstract `GriddedReader` interface instead of `ncReader*`), new `src/ncreader/griddedreader.h` (pure virtual interface implemented by both `ncReader` and `CFReader`), `yamlfiles/cf-config.yaml` (uses `${SV_DATA}` per T7).
- **Change.** No new `src/cf/` module: the UFS controller/geometry/viewer/translator are reused via the interface ("prefer one generic reader over per-model copies"). The `cf` parser constructs `CFReader`s and passes them where the UFS parser passes `ncReader`s. UFS-only extras (`ak/bk`, `hgtsfc` defaults, `ugrd/vgrd` wind) become optional through the interface (`has_var`). Batch plan's generic defaults apply (first 2-D var).
- **Risk:** medium (touches the verified UFS path). UFS must stay bit-identical.
- **Acceptance:**
  - A17.1 `$SV build` passes; UFS batch images AE = 0 vs pre-T17 and §4 stats unchanged.
  - A17.2 `harness/testdata/cf-synth-config.yaml` (Evaluator writes it; `model: cf`) batch `-var t2m` → rc 0, BATCH min/max/mean equal `$SV stats harness/testdata/cf_synth.nc t2m` (NaN-aware) within rel 1e-6/1e-5; `-var t -level 0` equals stats of the **smallest-pressure** level (proves the vertical flip contract).
  - A17.3 Visual: globe with the fill-value box drawn as background/transparent (not as a saturated colour), coastlines aligned with the field (the synthetic `t2m` has a land-sea-like pattern keyed to lon/lat: e.g. a warm anomaly centred at 0°E, 0°N must appear over the Gulf of Guinea).
  - A17.4 ParaView/VAPOR comparison item: `harness/eval/feature-matrix.md` row "Generic CF lat-lon reader" can be set to ◐ (SV) next to ParaView ✅ / VAPOR ✅.

#### Later: T18 Qt 6 dual build (P3, ~2 d after T12)
`SV_QT_MAJOR` CMake option (`find_package(Qt${SV_QT_MAJOR} ...)`, `Qt6::OpenGLWidgets`), `qt6-base-dev libqt6opengl6-dev` added to `Dockerfile.sif-test` behind a build arg. Acceptance: both builds pass; batch stats equal; AE ≤ 1 % between Qt5 and Qt6 images.

#### Later: T19 FV3 native cubed-sphere tiles (P3)
`ufstile` model: reads `*.tile{1..6}.nc` history (`grid_xt`,`grid_yt`,`pfull`,`time`; `lon`/`lat` 2-D per tile, or external `C<res>_grid.tile?.nc` / orog `geolon/geolat`) and reuses `ufsincr_geometry` (2-D lon/lat per point). Seams: draw each tile as its own quad mesh; colour range across all six. First task: synthetic C12 tiles generator + reader test. Comparison.md row "FV3 native cubed-sphere tiles" ❌ → ◐.

#### Later: T20 MPAS (P3, ~2 wk)
Expected header (MPAS-A history/init, to be confirmed with a real file): dims `nCells`, `nVertices`, `nEdges`, `maxEdges`, `vertexDegree`(=3), `nVertLevels`, `nVertLevelsP1`, `Time`, `StrLen`; vars `latCell(nCells)`/`lonCell(nCells)` in **radians**, `latVertex/lonVertex(nVertices)`, `cellsOnVertex(nVertices,3)` (1-based), `verticesOnCell(nCells,maxEdges)`, `nEdgesOnCell(nCells)`, `xtime(Time,StrLen)`, fields `(Time,nCells[,nVertLevels])` e.g. `theta`, `uReconstructZonal`, `surface_pressure`; global attrs `on_a_sphere = "YES"`, `sphere_radius`. Geometry: render the dual triangulation (`cellsOnVertex` triangles with per-vertex = per-cell scalar, Gouraud) for speed, optionally exact Voronoi polygons; grid arrays may live in a separate static file (YAML `input.grid`). Needs a new `src/mpas/` module (controller, geometry, translator, viewer) because no existing geometry handles index-based connectivity; the modern renderer from T14 (indexed VBO) is the natural fit, so T20 should follow T14. First task: `MPASReader : NCBaseReader` + synthetic icosahedral mesh (e.g. 642-cell) generator + `ctest`. Comparison.md row "MPAS / unstructured meshes" ❌ → ◐.

## 4. Checks (numerical)

Regression references (from the batch plan, `harness/testdata/ufs_synth.nc`; tolerance rel 1e-6 for min/max, rel 1e-5 for mean).
Every task in Phases A–C must leave these unchanged; T17 must leave them bit-identical.

| var | level | min | max | mean | tasks that re-check |
|---|---|---|---|---|---|
| pressfc | – | 99245.2890625 | 102124.359375 | 100325.701389 | all |
| tmp2m | – | 250.015228 | 299.986633 | 275.017551 | T3, T8, T12, T17 |
| tmp | 0 | 161.594376 | 201.571487 | 181.596246 | T5, T12, T17 |
| tmp | 31 | 258.449982 | 298.427124 | 278.451850 | T5, T12, T17 |
| ugrd | 5 | 0.441685 | 25.3046 | 16.1236 | T12 |
| spfh | 31 | 5.99657e-06 | 0.0196823 | 0.00985070 | T12 (formatting of small values) |

New references the Evaluator computes with `$SV stats` once the synthetic files exist (record them in the eval report; they become fixed references afterwards):
- `eagle_lam_synth.nc` `t2m` (T1, T4).
- `cf_synth.nc` `t2m` unpacked, NaN-aware (T15, T17); `t` at the smallest-pressure level and at the largest (T16/T17 vertical flip).
- Constant field `const2d` = 5.0 → min = max = 5 (T5).

Image checks: AE thresholds per task as stated; determinism (AE = 0 across two runs) after T5, T12, T13; Xvfb vs offscreen ≤ 1 % (T13); legacy vs modern PSNR ≥ 35 dB (T14).
Sanitizer checks: ASan `ctest` clean after T1, T2, T3, T5; no ASan error reports in batch runs after T2/T4.

**comparison.md ideas addressed:** #8 better errors (T3 throws instead of `exit(-1)`, T6 coastline/env errors, T7 YAML vars); #9 modern OpenGL / EGL (T10–T14, T13 turns the "Headless rendering" row into "no X needed"); #7 more grids (T16/T17 generic CF reader first, as comparison.md recommends; T19 tiles and T20 MPAS as follow-ups); #6 map projections partially (CF `grid_mapping` detection routes to existing `mapprojection.h`, later). Table rows affected: "MPAS / unstructured meshes", "FV3 native cubed-sphere tiles", "Headless rendering", and a new row "Generic CF lat-lon files".

## 5. Doc impact (Documenter)

- `CLAUDE.md` Known technical debt: remove `--allow-multiple-definition` (after T8), C++11 → C++17 (T9), `QGLWidget` (after T12), "no tests" → `sv_tests`/ASan (T1). Add the `cf` model to the model list (T17).
- `README.md`: build section (target-based CMake, no `NetCDF_*` vars after T9; `-DSV_SANITIZE=ON -DSV_BUILD_TESTS=ON` + `ctest`), YAML `${VAR}` expansion and `SV_DATA`/`STARVIEWERHOME` (T7), offscreen batch without Xvfb (T13), supported models table with `cf` (T17), `view.renderer` (T14).
- `doc/comparison.md`: rows above; idea #7 marked "CF reader done", #9 progress.
- `harness/eval/feature-matrix.md`: CF reader, offscreen batch, sanitizer-clean status.
- `harness/README.md`: `testdata` now also produces `eagle_*_synth.nc` and `cf_synth.nc`; ASan/ctest helper commands; `lsan.supp`.
- `yamlfiles/` header comments: required env vars per site (T7); new `cf-config.yaml`.
- `doc/userGuide`: how to open arbitrary CF lat-lon files (`model: cf`), known limits (1-D lat/lon only, NaN for fill values, calendars supported).
- `CHANGELOG.md`: Fixed R1–R5, R7, R9–R17; Changed: build system (R18–R22), Qt/GL base classes (R23–R25); Added: tests, `cf` model, offscreen batch, YAML variables.
- Developer note (new `doc/dev/adding-a-model.md`): the file list from T17 as the template for future models, and the `GriddedReader` interface.

## Generator log (2026-12-09)

Scope approved for this cycle: Phase A, T1-T5 only. Branch `harness/review`, nothing committed.
The batch-export plan (B-T1..B-T5) has **not** been implemented; criteria that need `-batch`/`$B` are marked "dependent" below.
Container: Docker Desktop (`SV_RUNTIME=docker`, image `starviewer:sif-test`). Every build below was run in it.

Build results
- `harness/scripts/sv-container.sh build` (default options): **BUILD OK** after every task.
- Clean default build (fresh `/tmp/bc`, same flags as `sv-container.sh build`): 2 warnings, both the existing `coastline.cpp:29,50 -Wpointer-arith` (R15). The baseline clean build also had 2, so there are no new warnings.
- ASan command from "Common evaluator setup" (`cmake -S src -B build-asan -DSV_SANITIZE=ON -DSV_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Debug && cmake --build build-asan -j8 && ctest --test-dir build-asan --output-on-failure`): builds the whole project including `starviewer`, and `100% tests passed, 0 tests failed out of 2` (test_readers: 93 checks; test_lister: 14 checks). Running with `ASAN_OPTIONS=detect_leaks=1` produced no ASan or LSan report and needed no suppressions.

| task | status | files | notes |
|---|---|---|---|
| T1 | done | `src/CMakeLists.txt`, `src/main/CMakeLists.txt`, new `src/tests/{CMakeLists.txt,test_readers.cpp}`, `harness/scripts/make_test_data.py`, new `harness/compare/lsan.supp`, `.gitignore` (+`build-asan`) | Options `SV_SANITIZE`/`SV_BUILD_TESTS` (OFF by default). The plan's bare `cmake -S src -B build-asan` had no `-DNetCDF_*` and no GL link flags, and failed to link `starviewer` (`undefined reference to glNewList`, DSO missing). Fixes: top-level `find_library` fallback for netCDF when `NetCDF_LIBRARIES` is not given, and `find_package(OpenGL)` + `OpenGL::GL ${GLU_LIBRARY}` on the `starviewer` link line. The default build already passes these libraries, so its link set is unchanged. `make_test_data.py` writes the UFS file and both EAGLE files by default (`--eagle` writes only the EAGLE files, `--no-eagle` only UFS). |
| T2 | done | `src/ncreader/{eaglereader,eagleglobalreader,ncreader,ncbasereader}.{h,cpp}`, `src/ncreader/{ufsgridreader,ufsincrementreader}.h`, `src/tests/test_readers.cpp` | R1/R2 single `delete[]` + null; R3 first `_time_iso` alloc removed, `strnlen`-bounded first record; R4 separate `bk` length, `_ak/_bk` freed; R5 `~NCBaseReader` frees `_dimsize` and closes when `ncid>=0` (no exit from the destructor); every reader's `close()` is now idempotent (`ncid=-1`); R7 status and `nc_inq_attlen` checks on all CRS attributes, with a `cerr` warning on fallback. Owned pointers and `ncid` are initialised in the headers. Tests construct and destroy each EAGLE reader 3x and check `time_iso` == `2025-01-01T06:00:00Z` with length <= nchars (20). |
| T3 | not started | - | out of approved scope |
| T4 | done | `src/control/controller.cpp`, `src/eagle/eagle_controller.cpp`, `src/eagleglobal/eagleglobal_controller.cpp`, `src/eaglelam/eaglelam_controller.cpp`, `src/ufs/ufs_controller.cpp` | `free` -> `delete[]` + null everywhere. `_xGrid/_yGrid` are initialised. **Differences from the plan text:** (a) `unset_vector()` releases only `u`/`v`. `_value` is the displayed field, `eaglelam_viewer` keeps a pointer to it, so freeing it there would be a use-after-free; it is released in `setvarname()` (old field, previously leaked) and in the destructor. (b) `~EAGLELAM_Controller` no longer releases `lon`/`lat`, because `~EAGLELAM_Geometry` already `delete[]`s them (they are handed over by `set_longitude/latitude`). That was a second, pre-existing double free. (c) `ufs_controller.cpp` (batch F8) was converted too, because A4.1's grep covers all of `src`. The `if(NULL != lic) exit(-1)` the plan mentions no longer exists (it is already `delete lic`). |
| T5 | done (code) / partial (acceptance) | `src/shared/{lister,texturekeeper}.cpp`, `src/shared/util.h` (existing header, `inv_range` added), `src/{ufs/ufs,ufsincr/ufsincr,eagle/eagle,eagleglobal/eagleglobal}_viewer.cpp`, `src/translator/basetranslator.cpp`, new `src/tests/test_lister.cpp` | R11 `||` guards + NULL checks in `get_*` (also the `draw()` zsec guard in all four viewers, including batch F12 in `ufs_viewer.cpp`). R12 `NV_STATUS_CHANGED` cleared in `BaseTranslator::paintGL` after `show()`/`save_status()`. R13 z lookup uses `_nlev-(zsec+1)` in all four viewers. **Audit finding:** x/y planes were also mismatched (stored at `xs-1`/`ys-1`, looked up at `xs`/`ys`), so the UFS/UFSINCR lookups now use `-1`. **R12 safety:** `reset_texture1d()` in the four viewers now sets `NV_STATUS_CHANGED`, because cached lists bind the old texture id and a colormap change would otherwise show stale colours. R14: the 22 `1.0 / (_valmax - _valmin)` sites now use `inv_range()`. It has a float overload that subtracts in float like the old code, so non-degenerate output is bit-identical. The 3 `adjust_factor / (...)` sites in ufsincr have an explicit `> 0` guard (same arithmetic). `SV_DEBUG_LEVEL_SEQUENCE` is **not** implemented: the plan defines it as batch-mode-only, and it needs batch variable selection and `-o`. |

Acceptance status
- A1.1 pass. A1.2 pass for generation, but the image has no `ncdump` (`ncinfo` from python-netCDF4 is available). Python check: `CRS:grid_mapping_name = "lambert_conformal_conic"`. A1.3 pass (now 2/2 tests: `test_readers`, `test_lister`). A1.4 EAGLE references from `$SV stats`:
  `eagle_lam_synth.nc t2m`: min 279.2105407714844, max 298.97528076171875, mean 288.286376953125 (48x64).
  `eagle_global_synth.nc t2m`: min 249.920654296875, max 304.0, mean 274.6575342465753 (73x144).
- A2.1 pass (ASan ctest clean). A2.3 pass (one `delete[] _time` per file). A2.2 **dependent** on the batch plan. Also **blocked** by a new pre-existing defect, see N1.
- A4.1 pass (grep empty). A4.2 **dependent** on the batch plan and **blocked** by N1. Non-ASan GUI smoke runs of `ufs-synth-config.yaml` and of an EAGLE-LAM YAML pointing at `eagle_lam_synth.nc` both gave SMOKE PASS. The LAM Variable Info shows min 279.211 / max 298.975.
- A5.1 pass. A5.2, A5.3, A5.4 **dependent** on the batch plan (`-var/-level`, BATCH line, `SV_DEBUG_LEVEL_SEQUENCE`).

New finding for the Planner
- **N1 (major, pre-existing, not fixed: outside T1-T5):** `src/shared/colorTable.cpp:239` `strcpy(carr[n], pstr)` with `char carr[4][128]` (line 160) and no bound on `n`. ASan reports a `stack-buffer-overflow` at startup (`ColorTable::ColorTable` -> `set_colorMap` -> `get_file_contents`) for every model. So no ASan run of the `starviewer` executable gets past start-up until the token loop is bounded (`while (pstr && n < 4)`). This blocks A2.2/A4.2 even after the batch plan lands.
- `src/ufs/ufs_3dviewer.cpp.cube:121` still has the `&&` guard. It is not compiled (see R21).
