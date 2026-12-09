# Changelog

One entry per harness cycle. Each entry lists only what the cycle's evaluation report verified. Items that are
planned or blocked are listed as such.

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
