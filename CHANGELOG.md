# Changelog

One entry per harness cycle. Each entry lists only what the cycle's evaluation report verified. Items that are
planned or blocked are listed as such.

## 2026-12-09: headless batch export (T1–T7)

Plan: `harness/plans/20261208-batch-export-plan.md` (Revision 2026-12-09 and Generator log). Evaluation:
`harness/reports/20261209-batch-export-eval.md`, verdict **PASS** on all 7 tasks. Verified with Docker, image
`starviewer:sif-test`, GCC 11.4, Qt 5.15.3, Xvfb + Mesa llvmpipe 23.2.1, default and ASan/UBSan builds. A clean
default build has the same 2 old `coastline.cpp` warnings as before. Apptainer/Singularity was not used in this
cycle.

### Added
- **Batch mode**: `starviewer -yaml <file> -batch -o out.png` loads the data, renders one frame, writes PNG or JPEG
  and exits. Options: `-batch`, `-o`, `-var`, `-level`, `-time`, `-width`, `-height` (64–8192, default
  1024x768), `-colormap`, `-timeout` (watchdog, 1–3600 s, default 120). It needs an X server (Xvfb). See
  [`doc/user-guide.md`](doc/user-guide.md#batch-headless-export).
- One `BATCH model=.. var=.. level=.. time=.. min=.. max=.. mean=.. range_min=.. range_max=.. width=.. height=..
  grab=.. out=..` line on stdout. All other output goes to stderr. For UFS, slice min/max/mean are computed in
  double precision and matched netCDF4 to about 1e-8 for 14 variable/level cases. Output is deterministic (pixel
  identical across runs).
- Exit codes: 0 ok, 2 usage, 3 data/config, 4 render/save, 5 timeout, 6 no X display.
- `-help` / `-h` / `--help` works without an X server.
- Optional YAML `batch:` section (`output`, `var`, `level`, `time`, `width`, `height`, `colormap`,
  `view: {flat, colorbar, background}`). Command-line options win. Example:
  `yamlfiles/ufs-batch-example.yaml` (relative paths).
- `-level` is the NetCDF index along the vertical dimension. UFS uses one `drawn_level()` helper for drawing and
  the display-list key.
- Batch for `eagleglobal` and `eaglelam` through a generic path (`min`/`max` = colour range, `mean=nan`).
- GUI: **File → Quit** (Ctrl+Q), which exits with code 0 and runs the destructors.
- Debug only: `SV_DEBUG_LEVEL_SEQUENCE` (several levels in one batch process, to test the display-list cache) and
  `SV_DEBUG_SHUTDOWN` (destructor trace).
- `make_test_data.py` writes `eaglelam-synth-config.yaml` and `eagleglobal-synth-config.yaml` too, and all three
  test YAMLs use paths relative to the repository root (no `/work` or `/scratch`).
- `harness/scripts/smoke_test.sh` now runs in batch mode automatically (it checks `-help` for `-batch`).

### Changed
- An unknown `application.model` is now an error (`Unknown model '<name>'`, exit 2, plus a dialog in the GUI)
  instead of silently falling back to `mpidemo`.
- An empty `input.data` list, a missing YAML file or an unset `STARVIEWERHOME` exit with code 3 and a message
  instead of crashing.
- In GUI mode, unrecognised arguments are reported on stderr.

### Fixed
- Command line (F1–F4): a value-taking option at the end of `argv` read past the array; the return value of
  `app.exec()` was ignored; `-help` needed a display; an unused core-profile `QSurfaceFormat` request was removed
  (the renderer is fixed-function GL).
- `MainWindow` (F5, F6): `NVOptions` was allocated twice and `YAMLHandler` leaked. `main` now owns the
  `MainWindow` and deletes it, and each object is deleted exactly once, in a fixed order.
- `BaseTranslator` (F7): `earth`, `coastline`, `windvector` and other pointers were left uninitialised but
  deleted in the destructor.
- UFS default variable (F9): a file without `hgtsfc` no longer fails; the default falls back to `pressfc`.
- Exceptions during start-up (F16, for example `throw(errno)` from `colorTable.cpp`, YAML errors) are caught and
  turned into an exit code.
- Shutdown double frees, found when the destructors ran for the first time (outside the plan's file list):
  `~UFSGeometry` deleted `_lon/_lat/_lev`, and `~EagleGlobalGeometry` deleted `_longitude/_latitude`. The readers
  own those arrays. Both crashed with `double free or corruption` on exit. `_set_default()` in the EAGLE geometries
  deleted uninitialised pointers. The same fix was applied to the non-global `EAGLEGeometry`, but it was **not run**
  (no test data).
- EAGLE global start-up crash: `get_ndv()` counted every NetCDF variable while `get_ndvNames()` returned only the
  data variables, so `ControlWidget` read past the array and the GUI segfaulted at start-up.
- `-time` null dereference: `BaseTranslator::_set_current_time()` dereferenced `_nTimes`, which UFS never sets.
  `-time 0` segfaulted (the GUI time slider went through the same code). Only `-time 0` was tested.
- UFS: `~UFS2dViewer` checks `locator` for null, and the first field read in `setup()` is now released on the next
  variable change.

### Verified from earlier cycles
- Review Phase A criteria that were blocked on batch mode now pass: A2.2 (ASan UFS batch), A4.2 (ASan EAGLE-LAM
  batch), A5.2 (levels 0 and 31 give the right statistics and different images), A5.3 (no stale display list across
  level changes in one process), A5.4 (constant field). The controller destructor fixes (R9/R10) now have runtime
  coverage: ASan-clean exits in batch mode and on GUI Quit for UFS, EAGLE global and EAGLE LAM. This resolves the
  previous "R9/R10 not exercised at runtime" known issue.

### Known issues
- **N2: EAGLE-LAM view** (unchanged): the batch and GUI image is a small rainbow patch of about 95x94 px on black,
  with no globe or coastlines. The data values are correct.
- I-2: `view.flat: true` with `background: white` draws a solid black colour bar and washed-out map colours.
- I-3: leaks. `~UFSController` doesn't free the last field, `set3dvarname` still reads `ugrd`/`vgrd` every time
  (F10), and `ControlWidget` leaks the `get_ndvNames` arrays (F20).
- I-4: the watchdog starts after `MainWindow` is built, so `-timeout` doesn't cover hangs while the YAML, colormaps
  or NetCDF data load.
- I-5: the no-display check (exit 6) looks only at `DISPLAY`/`QT_QPA_PLATFORM`, not at Qt's `-platform` or
  `-display` arguments.
- I-6: `src/coastline/coastline.cpp:29,50` has `exit -1;`, which does nothing, so a missing coastline shapefile
  does not stop the program. It is also the source of the 2 build warnings.
- I-7: `-var -h` prints the help (the help check also matches option values), and the `time=` field echoes the
  requested index rather than the translator's.
- I-8: test gaps. The synthetic UFS file has one time, so `-time` > 0 and GUI time stepping are untested, and
  there is no test data for the non-global `eagle` model.
- Batch mode is untested for `eagle`, `ufsincr` and `mpidemo`.

## 2026-12-09: review cycle, Phase A (T1, T2, T4, T5) and N1

Plan: `harness/plans/20261209-review-plan.md`. Evaluation: `harness/reports/20261209-review-phaseA-eval.md`
(verdict **PASS** for every criterion that could be evaluated; 5 criteria blocked, see below).
Verified with Docker, image `starviewer:sif-test`, GCC 11.4, Qt 5.15.3, Mesa llvmpipe. Default build warnings are
unchanged at 2 (the existing `coastline.cpp` `-Wpointer-arith` warnings).

### Added
- CMake options `SV_SANITIZE` (ASan + UBSan for all targets) and `SV_BUILD_TESTS` (builds `src/tests/`, run with
  `ctest`). Both are OFF by default, so the default build is unchanged.
- Unit tests in `src/tests/`: `test_readers` (UFS and EAGLE readers, 93 checks) and `test_lister` (display-list id
  bounds, 14 checks). Under ASan with leak detection: 2/2 pass with no sanitizer report and no suppressions.
- `harness/compare/lsan.supp`: LeakSanitizer suppressions for Qt/Mesa/fontconfig leaks in GUI runs of the ASan
  binary.
- `harness/scripts/make_test_data.py` also writes `eagle_lam_synth.nc` (Lambert conformal) and
  `eagle_global_synth.nc`. `--eagle` writes only these, and `--no-eagle` writes only the UFS file.
- A bare `cmake -S src -B <dir>` now finds NetCDF and links GL/GLU without the arguments that `bld.sh` passes.

See [`doc/developer-guide.md`](doc/developer-guide.md) for the commands.

### Fixed: memory safety
- EAGLE readers: `_time` was deleted twice in `~EagleReader` and `~EagleGlobalReader` (R1, R2).
- `ncReader`: `time_iso` leaked a buffer, and the time string read past it because the record has no NUL. It is now
  bounded to one record (R3). `ak`/`bk` were leaked, and `bk` could overflow a buffer sized from `ak` (R4).
- `NCBaseReader`: the destructor now frees `_dimsize` and closes the file, and `close()` can safely be called twice (R5).
- EAGLE LAM reader: a missing Lambert `CRS` attribute now prints a warning naming the attribute and the default
  used, instead of silently falling back. A 1-element `standard_parallel` is used for both parallels instead of
  reading past the attribute (R7). The new warning path has not been triggered in a test.
- Controllers (`control`, `ufs`, `eagle`, `eagleglobal`, `eaglelam`): arrays from `new[]` were released with
  `free()`. They now use `delete[]` and set the pointer to null (R10). In EAGLE-LAM, toggling wind vectors off freed
  `u`/`v`/`_value` and the destructor freed them again (R9). The controller also freed `lon`/`lat`, which the
  geometry already deletes (a second double free). The previously leaked old field is now released when the
  variable changes.
- `ColorTable::get_file_contents` (N1): colormap lines with more than 4 tokens overflowed a stack buffer at start-up
  for every model. 7 of the 21 files in `colormaps/` have such lines. Token parsing is now bounded, and at most 3
  values (RGB) are stored per line. All 21 colormaps parse identically to before, and the ASan `starviewer` starts
  and renders the UFS and EAGLE-LAM synthetic configs with no sanitizer report.

### Fixed: bounds checks and rendering logic
- `Lister`, `TextureKeeper` and the `draw()` level guards in the UFS, UFS-increment, EAGLE and EAGLE-global viewers:
  bounds checks were written with `&&` and never fired. Out-of-range indices (for example slider position 0, which
  gave index -1) now return 0 instead of reading outside the array (R11).
- Display-list cache: `NV_STATUS_CHANGED` was never cleared, so every frame rebuilt every display list.
  `BaseTranslator::paintGL` now clears it after drawing (R12). Cached lists are now looked up with the same level,
  x and y index they were stored with (R13). A colormap change marks the cache dirty, so cached lists don't keep the
  old colours.
- A constant field no longer divides by zero when colours are scaled: new helper `inv_range()` in
  `src/shared/util.h` (R14).

R12 and R13 were checked by code review and the `test_lister` unit test. Switching levels inside one running
process was **not** tested at runtime (see below).

### Not done / blocked
- Criteria A2.2, A4.2, A5.2, A5.3, A5.4 are **blocked**. They need the batch-export mode (`-batch`, `-o`, `-var`,
  `-level`, the `BATCH` output line and `SV_DEBUG_LEVEL_SEQUENCE`) from `harness/plans/20261208-batch-export-plan.md`,
  which is not implemented. StarViewer still has no batch/headless export.
- Plan tasks T3 (rebase readers on `NCBaseReader`) and T6 onward were out of scope for this cycle.

### Known issues
- **N2: EAGLE-LAM view.** With `eagle_lam_synth.nc`, the window shows only a thin strip of the domain, with no globe
  texture, coastlines or state boundaries. Numbers in Variable Info are correct. It isn't known yet whether this
  predates this cycle.
- **R9/R10 not exercised at runtime.** The GUI has no Quit action and is stopped by a signal in headless runs, so
  controller destructors never run there. The controller fixes are checked by grep and code review only. Reader
  destruction is covered by `test_readers`.
- `mpidemo` never clears `NV_STATUS_CHANGED`, so it always re-tessellates (unchanged behaviour, harmless).
- The synthetic Lambert attributes equal the reader's fallbacks, so `test_readers` cannot detect a fallback.
- The N1 fix has no dedicated regression test.
