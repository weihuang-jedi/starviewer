# Eval: headless batch export (plan `harness/plans/20261208-batch-export-plan.md`, Revision 2026-12-09)

Date: 2026-12-09. Evaluator: sv-evaluator. Branch `harness/batch-export`, uncommitted working tree on top of `9aa49bf`.
Run directory: `harness/out/20261209-batch-eval/` (all logs, PNGs, `.out`/`.err` per case, inputs in `in/`).
All inputs were made by the Evaluator (`in/mkinputs.py`, `in/*.yaml`); nothing from `harness/out/gen/` was used.

## Verdict: **PASS**

All 7 tasks (T1–T7) meet their acceptance criteria. Every number was re-run independently. N2 (EAGLE-LAM view) is still present and is recorded below; per the plan it does not fail this eval.
The five review Phase A criteria that were blocked on this plan (A2.2, A4.2, A5.2, A5.3, A5.4) now pass.
Two corrections to the plan/Generator log: (1) the A3.4 radius direction in the plan is wrong and the Generator is right; (2) a clean build has **2** warnings, not the 0 the Generator reported (both are old `coastline.cpp` warnings, no regression).

## Environment

| item | value |
|---|---|
| runtime | docker (`SV_RUNTIME=docker`), Docker Desktop on Windows 11, 8 CPUs, 7.9 GB for the VM |
| image | `starviewer:sif-test`, ID `9f39ef380d56` (created 2026-12-08) |
| GL | Xvfb + Mesa 23.2.1, `llvmpipe (LLVM 15.0.7, 256 bits)`, OpenGL 4.5 compatibility profile |
| default build | clean (`rm -rf build`), `sv-container.sh build` → `BUILD OK`, 0 errors, 2 warnings (`coastline.cpp:29,50`, old). Log `build.log` |
| ASan build | clean `build-asan`, `-DSV_SANITIZE=ON -DSV_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Debug`, `-j4`, built **after** the default tree finished. 0 errors, 2 warnings (same). `ctest`: `100% tests passed, 0 tests failed out of 2`. Log `build-asan.log`. Binary links `libasan.so.6` + `libubsan.so.1` |
| test data | `sv-container.sh testdata` (regenerated this run) + Evaluator-made `in/nohgt.nc`, `in/const.nc` |
| no ncdump | numbers from `harness/compare/field_stats.py` (netCDF4 + numpy) |
| GUI driving | no xdotool in the image, so I wrote a small XTest driver (`in/xt.c`, linked against `libXtst.so.6`) and the script `in/gui.sh` |

Helper: `in/lib.sh` starts its own Xvfb, so stdout and stderr stay separate (xvfb-run merges them). Each case `X` writes `X.out` (stdout) and `X.err` (stderr).

## Acceptance criteria

| task | criterion | result | evidence |
|---|---|---|---|
| T1 | A1.1 build, warnings ≤ 2 | PASS | `build.log`: `BUILD OK`, 2 warnings (old) |
| T1 | A1.2 `-help` with no X server | PASS | `env -u DISPLAY … -help` rc 0; usage has `-batch -o -var -level -width -height -time -colormap -timeout`. `-h`/`--help` rc 0 (`t1.txt`) |
| T1 | A1.3 `-yaml` with no value | PASS | `option -yaml needs a value`, rc 2, no segfault |
| T1 | A1.4 `-width abc` | PASS | rc 2. Also 63, 8193, `12x`, empty → rc 2; `-level -1`, `-timeout 0/3601` → rc 2; `-o` with no value → rc 2 |
| T1 | A1.5 no DISPLAY | PASS | rc 6, prints `batch mode needs an X server, e.g. xvfb-run -a starviewer ...` |
| T1 | A1.6 `-bogus` in batch | PASS | rc 2, `unknown option -bogus` |
| T1 | extras | PASS | no `-yaml` → usage, rc 2; `-batch` without output → rc 2; missing YAML → rc 3; malformed YAML → rc 3 (yaml-cpp message) |
| T2 | A2.1 build | PASS | as A1.1 |
| T2 | A2.2 smoke uses batch | PASS | `sv-container.sh smoke … harness/out/20261209-batch-eval/smoke` → `SMOKE PASS`, 1017 colours; `smoke/starviewer.log` contains `BATCH model=ufs var=pressfc …` |
| T2 | A2.3 default render + stats | PASS | rc 0, `BATCH model=ufs var=pressfc level=0 time=0 min=99245.2891 max=102124.359 mean=100325.702 …`, rel. err 3.8e-10 / 3.7e-9. stdout has exactly 1 line |
| T2 | A2.4 image size | PASS | `identify`: `PNG 1024x768`; `-width 800 -height 600` → `800x600`; `.jpg` → `JPEG 1024x768`; 4096×4096 also works (bigger than the Xvfb screen, `grab=fb`) |
| T2 | A2.5 determinism | PASS | `compare -metric AE default.png default-b.png` = **0** |
| T2 | A2.6 wall time, no leftover process | PASS | 0.8 s (ASan 1.5 s); `pgrep -x starviewer` empty afterwards |
| T2 | A2.7 visual | PASS | `default.png`: globe centred on 0°N 0°E, `pressfc` label drawn by QPainter, GSHHG coastlines lined up with Africa/S. America, red maximum on the equator at 0° lon (matches `800 cos 3λ cos φ − 2000 sin²φ`), gray at the very top of the 3gauss colormap. `grab=fb` in every run, window fallback never used |
| T2 | A2.8 clean exit | PASS | stderr ends `batch: shutdown complete`; with `SV_DEBUG_SHUTDOWN=1`: `shutdown: ~UFSController` comes before it (`A2.8dbg.err`) |
| T2 | write failure | PASS | `-o /nonexistent/dir/x.png` → rc 4, `cannot write … No such file or directory` |
| T3 | A3.1 tmp2m | PASS | `min=250.015228 max=299.986633 mean=275.01756` (see numeric table) |
| T3 | A3.2 tmp L0 + colour range | PASS | `161.594376/201.571487/181.596235`, `range_min=161.594376 range_max=298.427124` = whole-volume min/max from netCDF4 |
| T3 | A3.3 tmp L31, L15 | PASS | L31 `258.449982/298.427124/278.451861`; L15 `208.459991/248.437119` |
| T3 | A3.4 L0 vs L31 images differ, radius | PASS (criterion text corrected) | AE 585284 = 74.4 % of pixels. Visual: `tmp-0.png` is the **larger** globe (fills the frame, rim cut off at top and bottom) in the cold, low end of the colour range; `tmp-31.png` is a smaller globe (about 600 px across) in warm colours. See "A3.4 radius" below |
| T3 | A3.5 ugrd L5, spfh L31 | PASS | ugrd `0.4416852/25.3045998/16.1235854`; spfh max `0.0196822993` ('g' 9 formatting fine for 6e-06) |
| T3 | A3.6 unknown var | PASS | rc 3, `available: pressfc, tmp2m, hgtsfc, tmp, ugrd, vgrd, spfh, dpres, delz`; 0 `NetCDF` lines; no PNG written. Case-sensitive (`TMP2M` → rc 3) |
| T3 | A3.7 range checks | PASS | `-level 32` rc 3 (`has 32 level(s) (0..31)`); `-time 1` rc 3 (`file has 1 time`); `-var pressfc -level 3` rc 0 + warning, `level=0`; `-time 0` rc 0 (this ran the `_nTimes` NULL path) |
| T3 | A3.8 colormap | PASS | `-colormap BlWhRe` rc 0, AE vs default 585284; `-colormap nosuch` rc 3 |
| T3 | A3.9 GUI still runs | PASS | `timeout 20 … starviewer -yaml …` → rc 124. Interactive check below |
| T4 | A4.1 YAML batch section | PASS | `-yaml in/example.yaml -batch` (copy of `yamlfiles/ufs-batch-example.yaml` with the output moved to my run dir) → rc 0, file written, `var=tmp level=10`, stats = `field_stats tmp 10` (rel 2.6e-9/1.8e-9/3.6e-8). The unmodified example YAML also gives rc 0 |
| T4 | A4.2 CLI wins | PASS | `-var tmp2m -o override.png` → `var=tmp2m`, `override.png` written, `from-yaml.png` not written. `-level 31` also overrides `level: 10` |
| T4 | A4.3 flat + white | PASS (with a cosmetic issue, see I-2) | `flat-white.png` is a flat lat-lon map with coastlines; the four corner pixels are `srgb(255,255,255)`. `background: black` (`example-orig.png`) gives black corners and a BlWhRe colour bar 162…294 |
| T4 | A4.4 no absolute paths | PASS | `grep -nE '/scratch|/work' yamlfiles/ufs-batch-example.yaml harness/testdata/*.yaml` → no match |
| T4 | A4.5 YAML without `batch:` | PASS | `a45.png` rc 0, same BATCH line as A2.3 |
| T4 | extras | PASS | `level: abc` → rc 2 with a message; unknown key `batch.bogus` → warning, rc 0 |
| T5 | A5.1 build + A2.2/A3.1/A3.3 + ASan ctest | PASS | see above; ctest 2/2 |
| T5 | A5.2 unknown model | PASS | `model: nosuch` → rc 2 `Unknown model 'nosuch' (application.model in …)`; `model: mpas` → rc 2. GUI mode shows a `QMessageBox::critical` with the same text (`gui/badmodel.png`) |
| T5 | A5.3 empty data list, missing YAML | PASS | `input: {data: []}` → rc 3 `input.data … lists no data file`; missing YAML → rc 3. ASan clean |
| T5 | A5.4 file without hgtsfc | PASS | `in/nohgt.nc` (written with netCDF4): `-var tmp2m` rc 0, stats correct, 0 `NetCDF` lines; with no `-var` it falls back to `pressfc` |
| T5 | A5.5 no STARVIEWERHOME | PASS | unset → rc 3, `ERROR: STARVIEWERHOME not set!` + `error 2 (is STARVIEWERHOME set?)`; empty → rc 3. No SIGABRT |
| T5 | item 4 (F8) still done | PASS | `grep -rnE 'free\((_value|u|v|lon|lat|_xGrid|_yGrid)\)' src` → empty; 4× `delete[] _value` in `ufs_controller.cpp` |
| T6 | A6.1 (= review A2.2) ASan UFS | PASS | rc 0, 0 `ERROR: AddressSanitizer`/`runtime error:`, `batch: shutdown complete`, AE vs non-ASan = 0 |
| T6 | A6.2 (= review R9/R10 runtime) | PASS | `shutdown: ~UFSController` (line 1) before `batch: shutdown complete` (line 2), no ASan report |
| T6 | A6.3 (= review A5.2) | PASS | §4 stats for L0/L31 match, AE 74.4 % |
| T6 | A6.4 (= review A5.3) stale cache | PASS | 3 BATCH lines (0/31/0), `seq-0.png`, `seq-31.png`, `seq-0b.png`; AE(seq-0, seq-0b) = 0, AE(seq-0, seq-31) = 585284, AE(seq-0b, seq-31) = 585284 (so it is not stale). Each frame also equals the single-run image (AE 0 vs `tmp-0`/`tmp-31`). Extra sequence `31,15,31,31` → `-31,-15,-31b,-31c`, `-15` = single `tmp-15` (AE 0). ASan repeat: clean, same AEs |
| T6 | A6.5 (= review A5.4) const2d | PASS | `in/const.nc`: rc 0, `min=5 max=5 mean=5 range_min=5 range_max=5`, no nan/inf; ASan clean |
| T6 | A6.6 bad sequence | PASS | `0,40` → rc 3 before any render, no `bad-*.png`; `0,x` → rc 3; GUI mode ignores it with a warning (rc 124 under timeout) |
| T7 | A7.1 (= review A4.2) ASan LAM | PASS | rc 0, 0 ASan reports (no alloc-dealloc-mismatch/double-free/UAF), `shutdown: ~EAGLELAM_Controller` |
| T7 | A7.2 LAM stats | PASS | `var=t2m min=279.210541 max=298.975281 mean=nan`, rel 8e-10 |
| T7 | A7.3 global | PASS | rc 0, `249.920654/304`, ASan clean, `shutdown: ~EagleGlobalController` |
| T7 | A7.4 N2 visual (record only) | RECORDED | `lam.png`: black background, `t2m` label, one small rainbow-coloured curved patch at x 249–344, y 163–257 (95×94 px, ImageMagick trim). No globe, no coastlines. Not compared with HEAD~1 |
| T7 | A7.5 no absolute paths | PASS | as A4.4 |
| T7 | extras | PASS | LAM `-var nosuch` → rc 3 `available: t2m`; global `-level 3` → warning, level=0 |

Other things I checked:
- **Watchdog**: ASan `-width 8192 -height 8192 -timeout 1` → rc 5, `watchdog timeout after 1 s`.
- **GUI, interactive (default and ASan builds)**, `in/gui.sh`, screenshots in `gui/default/` and `gui/asan/`. I started the GUI, moved the main window off the control panel, then: 3-D var → `ugrd` (title, Variable Info `nlev=32, min=0.0550331 max=29.5645` updated) → back to `tmp` → Z up-arrow ×5 → typed Z=31 (draws file level 0: large green globe, the same as batch `-level 0`) → T arrows (UFS has one time, so the slider range is 0..0) → 2-D var → `tmp2m` (`min=250.015 max=299.987`) → colormap → `BlAqGrYeOrRe` → **File → Quit** (menu shows `Open… Ctrl+O`, `Quit Ctrl+Q`). The process stayed alive after every step. Quit gives rc 0 and `shutdown: ~UFSController`. ASan GUI: 0 reports. The Ctrl+Q shortcut also exits with rc 0.
- **GUI start/quit for EAGLE** (ASan): eagleglobal and eaglelam both alive at 15 s, Ctrl+Q → rc 0, controller destructor trace, 0 ASan reports. Global Variable Info `min=249.921, max=304` matches netCDF4. The eagleglobal `get_ndv` fix is exercised here because `ControlWidget::_setup_variables` runs at start-up.
- **Leaks (informational, `detect_leaks=1`)**: 238622 bytes in 4055 allocations, mostly Qt/Mesa. In repo code: `UFSTranslator::get_ndvNames` via `controlWidget.cpp:201,214` (F20, still open there), `ColorTable`, `Geometry` label arrays, and the last `_value` of `UFSController` (see I-3).

## Numeric checks (BATCH line vs `field_stats.py`, tolerances rel 1e-6 min/max, 1e-5 mean)

| var | level | StarViewer min / max / mean | independent min / max / mean | rel. error | match? |
|---|---|---|---|---|---|
| pressfc | – | 99245.2891 / 102124.359 / 100325.702 | 99245.2891 / 102124.359 / 100325.701 | 3.8e-10 / 3.7e-09 / 6.1e-09 | yes (A2.3) |
| tmp2m | – | 250.015228 / 299.986633 / 275.01756 | 250.015228 / 299.986633 / 275.017551 | 1.1e-09 / 1.0e-09 / 3.3e-08 | yes (A3.1) |
| hgtsfc | – | 0 / 2998.396 / 607.574396 | -0 / 2998.396 / 607.574436 | 0 / 1.3e-09 / 6.5e-08 | yes |
| tmp | 0 | 161.594376 / 201.571487 / 181.596235 | 161.594376 / 201.571487 / 181.596246 | 2.4e-09 / 2.1e-09 / 5.9e-08 | yes (A3.2) |
| tmp | 3 | 170.967499 / 210.944626 / 190.969361 | 170.967499 / 210.944626 / 190.96936 | 1.3e-09 / 6.9e-10 / 3.4e-09 | yes (`-time 0`) |
| tmp | 10 | 192.83812 / 232.815247 / 212.839987 | 192.83812 / 232.815247 / 212.839979 | 2.6e-09 / 1.8e-09 / 3.6e-08 | yes (A4.1) |
| tmp | 15 | 208.459991 / 248.437119 / 228.461862 | 208.459991 / 248.437119 / 228.46186 | 2.2e-09 / 1.9e-09 / 9.6e-09 | yes (A3.3) |
| tmp | 31 | 258.449982 / 298.427124 / 278.451861 | 258.449982 / 298.427124 / 278.45185 | 1.2e-09 / 7.9e-11 / 3.9e-08 | yes (A3.3) |
| tmp (colour range) | all | range 161.594376 / 298.427124 | volume 161.594376 / 298.427124 | < 3e-9 | yes |
| ugrd | 5 | 0.4416852 / 25.3045998 / 16.1235854 | 0.4416852 / 25.3045998 / 16.123586 | 5.9e-10 / 1.5e-09 / 3.8e-08 | yes (A3.5) |
| spfh | 31 | 5.99656551e-06 / 0.0196822993 / 0.00985069509 | 5.99656551e-06 / 0.0196822993 / 0.00985069573 | 7.5e-10 / 2.3e-09 / 6.5e-08 | yes (A3.5) |
| nohgt.nc tmp2m | – | 250.015228 / 299.986633 / 275.01756 | same as tmp2m | as above | yes (A5.4) |
| const.nc const2d | – | 5 / 5 / 5 | 5 / 5 / 5 | 0 | yes (A6.5) |
| eagle_lam t2m | – | 279.210541 / 298.975281 / nan | 279.210541 / 298.975281 / 288.286377 | 8.2e-10 / 8.0e-10 / n/a (generic path) | yes (A7.2) |
| eagle_global t2m | – | 249.920654 / 304 / nan | 249.920654 / 304 / 274.657534 | 1.2e-09 / 0 / n/a | yes (A7.3) |

GUI Variable Info (6 significant digits) agrees: pressfc `99245.3/102124`, tmp2m `250.015/299.987`, tmp `161.594/298.427` (whole volume), ugrd `0.0550331/29.5645`.
Script: `in/numcheck.py`; output `numeric.md`.

## A3.4 radius: who is right

**The Generator is right; the plan's A3.4 text is wrong.** `UFS2dViewer::_k2r(k) = 1.0 + _k2h(k)` with `_k2h(k) = 0.5*(_nlev-k)/_nlev` (`src/ufs/ufs_viewer.cpp:1094-1104`), and `_sphereDisplay` calls `radius = _k2r(drawn_level())`, where `drawn_level()` is the NetCDF index along `pfull`. File level 0 (pfull 15.8 hPa, top of the atmosphere) therefore gets radius 1.5, and level 31 (984 hPa) gets 1 + 0.5/32 ≈ 1.016. The images agree: `tmp-0.png` is the large globe and `tmp-31.png` the small one. The GUI agrees too: Z slider 31 → large globe. The rule "top of the atmosphere is drawn further out" holds, so the plan's sentence "the level-0 one has a smaller radius" just has the direction reversed. The pass condition (AE > 1 %) is unaffected.

## Out-of-plan fixes: review

| fix | verdict | reasoning / evidence |
|---|---|---|
| `~UFSGeometry` no longer deletes `_lon/_lat/_lev` | correct | `geometry.h:34-36` `set_lon/lat/lev` are inline pointer copies (the copying versions in `geometry.cpp:138-180` are commented out). `ufs_controller.cpp:91-93` passes `ncfile->getLon()/getLat()/getPfull()`, which return the members that `~ncReader` deletes (`ncreader.cpp:20-31`). The old code was a double free. ASan batch + GUI exit is clean |
| `~EAGLEGeometry` / `~EagleGlobalGeometry` no longer delete `_longitude/_latitude` | correct | `set_longitude` is an inline pointer copy (`eagle_geometry.h:40`, `eagleglobal_geometry.h:39`), fed from `EagleReader/EagleGlobalReader::getLongitude()`, which those readers delete (`eaglereader.cpp:25-27`, `eagleglobalreader.cpp:23-25`). ASan eagleglobal batch + GUI clean. EAGLE (non-global) is not run (no test data) |
| `_set_default()` no longer deletes | correct | `_set_default` is only called from the constructors (`eagle_geometry.cpp:5`, `eagleglobal_geometry.cpp:5`), where the pointers are uninitialised. The old code even deleted `_lon2d` under a `_longitude` check |
| eagleglobal `get_ndv()` = `get_varlist().size()` | correct | `get_ndvNames()` builds its array from `get_varlist()`, while the old count was `ncfile->getNumVars()` (all variables, coordinates included) → `controlWidget.cpp:208,221` indexed past the end. Now count and array come from the same list. It ignores `n`, so the 2-D and 3-D combos list the same names. That was already true for the names, and it is harmless (eaglelam does the same). GUI start-up under ASan is clean |
| `_set_current_time()` returns early when `_nTimes == NULL` | correct, minimal | UFS never fills `_nTimes`. `_curFile=0`/`_curTime=_glbTime` are still set before the return, which is right for a single-file model. `-time 0` (default + ASan) rc 0, clean |
| `~UFS2dViewer` null-checks `locator`; `setup()` sets `_initialized=true` | correct | Before, the first array (`hgtsfc`) leaked on the first variable change. Now `set2dvarname` frees it with `delete[]` before `get_fv`. The viewer's `_var` is replaced by `setup()` straight afterwards, with no draw in between. ASan clean through var changes in batch and GUI |
| watchdog as a detached `std::thread` + `_exit(5)` | works, one gap | rc 5 seen. `_exit` from another thread is async-signal-safe enough here: it skips destructors on purpose, and stderr is flushed first. Gap: the thread is started **after** `MainWindow` is constructed (`main.cpp` try block), so a hang while loading data or in the YAML/ColorTable set-up is not covered (I-4) |
| `~MainWindow` order | correct | Verified the ownership: `DisplayWidget::setup()` → `layout->addWidget(translator)` reparents the translator into `display`, so `delete display` deletes it exactly once. `ModelParser::cleanup()` is never called. `controlPanel` is deleted after the translator, then the shared objects. ASan clean on batch exit and GUI Quit for UFS, LAM and global |

## Review plan status (`harness/plans/20261209-review-plan.md`)

| review id | was | now | evidence |
|---|---|---|---|
| A2.2 (ASan UFS batch) | dependent / blocked (N1) | **PASS** | A6.1: rc 0, 0 ASan reports, AE 0 vs non-ASan |
| A4.2 (ASan EAGLE-LAM batch) | dependent / blocked (N1) | **PASS** | A7.1: rc 0, no alloc-dealloc-mismatch/double-free, `~EAGLELAM_Controller` runs. N2 still visible in the image |
| A5.2 (level 0 / 31 stats + images differ) | dependent | **PASS** | A6.3 / A3.2 / A3.3, AE 74.4 % |
| A5.3 (stale display-list cache) | dependent | **PASS** | A6.4: seq-0 = seq-0b (AE 0) ≠ seq-31, non-ASan and ASan |
| A5.4 (constant field) | dependent | **PASS** | A6.5: rc 0, min=max=mean=5, ASan clean |
| R9/R10 runtime (controller destructors) | no runtime coverage | **PASS** | A6.2 / A7.1 / A7.3 traces + GUI Quit traces, ASan clean |

## Feature comparison updates
`harness/eval/feature-matrix.md`:
- "Batch / scripted image export" ❌ → ✅. The legend says ✅ means verified in a harness run, and it was verified here. The plan suggested ◐ because Xvfb is still needed; I put that caveat in the cell, and the separate Headless row already says "no EGL". Documenter: keep ✅ or lower it to ◐ if you prefer the plan's wording.
- "EAGLE global / LAM": global ✅ (GUI + batch), LAM data path ✅, LAM view ◐ (N2).
- "Vertical level selection" ◐ → ✅ (UFS).
- "Config-driven runs (YAML)" ◐ → ✅ (`batch:` section).

I added idea #10 (public level/time sweeps based on the `SV_DEBUG_LEVEL_SEQUENCE` path) to `doc/comparison.md` "Ideas".

## Regressions and new issues (for the Planner)

No regressions found. Batch and GUI behaviour for UFS, EAGLE-global and EAGLE-LAM is the same or better.

| id | severity | issue | suggested fix |
|---|---|---|---|
| I-1 | doc | Plan A3.4 says level 0 has the smaller radius; the code and images show the larger one (see above). | Planner/Documenter: fix the criterion text and mention in the README that the top levels are drawn further out (`_k2r`) |
| I-2 | minor (cosmetic, probably old) | `view.flat: true` + `background: white`: the colour bar is a solid black bar (tick labels still drawn) and the map colours look washed out (`flat-white.png`). With the black background the bar is correct (`example-orig.png`). Not shown to be new, because the old GUI can't easily be driven to the same state. | Check the GL state in the flat + white path (lighting/material/`GL_TEXTURE_ENV_MODE` left on when the colour bar quads are drawn); reset `glDisable(GL_LIGHTING)`/`glColor` before the colour bar |
| I-3 | minor (leak) | `~UFSController` never frees the last `_value` (LSan: `set2dvarname` `ufs_controller.cpp:189` → `ncReader::getFloat`). `set3dvarname` still leaks `ugrd/vgrd` (F10). `controlWidget.cpp:201,214` still leaks `get_ndvNames` arrays (F20). | `if(_initialized) delete[] _value;` in `~UFSController` (before `delete ncfile`); `delete[]` the names in `ControlWidget::_setup_variables` |
| I-4 | minor | The watchdog starts after `MainWindow` is constructed, so `-timeout` does not cover a hang in YAML/ColorTable/NetCDF loading (slow file systems, huge files). | Start the watchdog before `QApplication`/`MainWindow` construction (right after `finalize_batch_options`) |
| I-5 | minor | The no-display check ignores Qt's own `-platform <p>` / `-display <d>` options: `-platform offscreen` or `-display :1` with `DISPLAY` unset still gives rc 6. | Treat `-platform`/`-display` in argv as satisfying the check (parse_args already recognises them) |
| I-6 | minor (old bug, found via the build warnings) | `src/coastline/coastline.cpp:29,50` has `exit -1;`. That is a no-op expression (it is the source of the 2 `-Wpointer-arith` warnings), so a missing or unreadable coastline shapefile carries on instead of stopping. | Make it `throw std::runtime_error(...)` (main/BatchRunner already map that to rc 3), which also clears the warnings |
| I-7 | trivial | `wants_help` also matches option *values* (`-var -h` prints help); the BATCH `time=` field echoes the requested time, not the translator's. | Skip values of value-taking options in `wants_help`; print `time` from the translator |
| I-8 | test gap | UFS synthetic data has 1 time, so the GUI T slider and real time stepping (`_set_current_time` with `_nTimes`) cannot be exercised; only `-time 0` is covered. Non-global EAGLE has no test data (its geometry fix was not run). | `make_test_data.py`: write a 2-time UFS file and a small EAGLE (non-global) file; add A-criteria for `-time 1` and GUI T stepping |
| I-9 | log accuracy | The Generator log says "0 warnings"; a clean build has 2 (old, same as the baseline). Its incremental builds did not recompile `coastline.cpp`. | Generator: report warnings from a clean build |
| N2 | known, recorded | EAGLE-LAM batch/GUI view: a 95×94 px rainbow patch at (249–344, 163–257) on black, no globe, no coastlines. Data values are correct. | Separate plan: LAM camera/extent (fit view to the domain), draw the earth texture and coastlines for LAM, maybe a Lambert projection (comparison idea #6) |

## Files
- Run artefacts: `harness/out/20261209-batch-eval/` (`build.log`, `build-asan.log`, `t1.txt` … `t7.txt`, `asan.txt`, `asan-gui.txt`, `watchdog.txt`, `numeric.md`, `stats.txt`, `smoke/`, `gui/default/`, `gui/asan/`, PNGs, per-case `.out`/`.err`)
- Evaluator inputs/tools: `harness/out/20261209-batch-eval/in/` (`lib.sh`, `gui.sh`, `xt.c`, `mkinputs.py`, `numcheck.py`, `fm.py`, YAMLs, `nohgt.nc`, `const.nc`)
