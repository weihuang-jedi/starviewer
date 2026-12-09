# Eval: review plan, Phase A (T1, T2, T4, T5) + N1 fix

Date: 2026-12-09. Evaluator: sv-evaluator. Plan: `harness/plans/20261209-review-plan.md`. Branch `harness/review`, uncommitted working tree.
Scope: Phase A T1, T2, T4, T5 (user-approved). T3 and T6+ were deliberately not done and are not counted as failures.
The orchestrator fixed N1 (`src/shared/colorTable.cpp`) during this evaluation, so N1 is evaluated as a fix here.
Run artefacts: `harness/out/20261209-review/`.

## Verdict: **PASS** (for the criteria that can be evaluated now)

Every criterion that can be checked without the batch-export plan passes. Five criteria are **BLOCKED by a dependency**: A2.2, A4.2, A5.2, A5.3 and A5.4 need `-batch`/`-o`/`-var`/`-level`, the `BATCH` line and `SV_DEBUG_LEVEL_SEQUENCE`. Those come from the batch-export plan, which hasn't been implemented. They are not failures, but T2, T4 and T5 can't be fully closed until that plan lands.
The N1 fix is confirmed: the ASan `starviewer` binary starts and renders for UFS and EAGLE-LAM with no ASan or UBSan report. Since N1 was the other thing blocking A2.2 and A4.2, the batch plan is now their only blocker.

## Environment

| item | value |
|---|---|
| host | Windows 11, Git Bash, Docker Desktop |
| runtime | docker (`SV_RUNTIME=docker`) |
| image | `starviewer:sif-test` sha256:9f39ef380d56a4b5501d0aef803ecf455439cc5ad38ae0d1e97a857a02349614 |
| GL (Xvfb) | llvmpipe (LLVM 15.0.7, 256 bits), OpenGL 4.5 Compatibility, Mesa 23.2.1-1ubuntu3.1~22.04.3 |
| toolchain | GCC 11.4, CMake 3.22.1, Qt 5.15.3 (per sif-packages.txt) |
| ncdump | not in image; used python netCDF4 instead |

## Build

| build | warnings | errors | log |
|---|---|---|---|
| default `sv-container.sh build` (incremental, includes N1 fix; colorTable.cpp recompiled) | 0 new | 0 | `harness/out/20261209-review/build.log` |
| clean default flags, working tree (see note) | 2 | 0 | `build-clean.log` |
| clean default flags, baseline `HEAD` (`git archive HEAD src`) | 2 | 0 | `build-baseline.log` |
| clean ASan Debug `-DSV_SANITIZE=ON -DSV_BUILD_TESTS=ON` (started after the N1 fix) | 2 | 0 | `asan-build-ctest.log` |

Both warnings are in all three builds: `src/coastline/coastline.cpp:29,50 -Wpointer-arith`. That's R15 (`exit -1;`), which belongs to T6. The warning count is unchanged at 2 against the baseline.
Note: in the clean working-tree build, `colorTable.cpp` was compiled before the orchestrator's N1 edit landed (11:29:18). After the edit it was compiled twice more, in the incremental default build and in the clean ASan build, and neither added a warning.

## Acceptance criteria

| task | criterion | result | evidence |
|---|---|---|---|
| T1 | A1.1 default build passes, warning count unchanged | PASS | BUILD OK; 2 warnings vs 2 at baseline (same lines) |
| T1 | A1.2 testdata makes `ufs_synth.nc`, `eagle_lam_synth.nc`, `eagle_global_synth.nc`; CRS is `lambert_conformal_conic` | PASS (python netCDF4 instead of `ncdump -h`) | `testdata-stats.txt`: `CRS {'grid_mapping_name': 'lambert_conformal_conic', 'latitude_of_projection_origin': 38.5, 'longitude_of_central_meridian': 262.5, 'standard_parallel': [38.5, 38.5], ...}`; `time` int64 in both EAGLE files |
| T1 | A1.3 ASan build + ctest pass, no ASan report | PASS | `asan-build-ctest.log`: `100% tests passed, 0 tests failed out of 2` (test_readers 93 checks, test_lister 14 checks); `ASAN_OPTIONS=detect_leaks=1`, **no suppressions**, no `ERROR: AddressSanitizer`, no `runtime error:` |
| T1 | A1.4 `$SV stats eagle_lam_synth.nc t2m` finite | PASS | min 279.2105407714844, max 298.97528076171875, mean 288.286376953125 (48x64); same values as the Generator's |
| T2 | A2.1 ASan ctest passes with EAGLE construct/destroy 3x | PASS | as A1.3. I didn't run the optional pre-fix `git stash` check |
| T2 | A2.2 ASan batch UFS, rc 0, AE ≤ 0.1 % | BLOCKED (dependency: batch plan) | No `-batch`. Partial evidence: ASan GUI smoke for UFS starts and renders with no ASan/UBSan report, and its screenshot is identical (AE = 0) to the non-ASan one |
| T2 | A2.3 one `delete[] _time` per EAGLE reader | PASS | `eagleglobalreader.cpp:21`, `eaglereader.cpp:23` |
| T4 | A4.1 `grep -rnE 'free\((_value\|u\|v\|lon\|lat\|_xGrid\|_yGrid)\)' src` empty | PASS | grep rc=1, no output |
| T4 | A4.2 ASan batch EAGLE-LAM: no alloc-dealloc-mismatch / double-free | BLOCKED (dependency: batch plan) | Partial: ASan GUI smoke for EAGLE-LAM (`harness/out/20261209-review/eaglelam-synth-config.yaml`) starts and renders, with no ASan report during start-up/draw. **Limitation:** the GUI has no Quit action and no signal handler, and the smoke kills it with SIGTERM, so controller destructors (where R9/R10 lived) are **not** exercised. A clean batch exit is needed to cover them |
| T5 | A5.1 build + ctest pass | PASS | as A1.1/A1.3; `test_lister` checks R11 bounds without a GL context |
| T5 | A5.2 level 0 vs 31 stats and images differ | BLOCKED (dependency: batch plan `-var/-level`) | independent stats recorded below |
| T5 | A5.3 same-process level sequence 0,31,0 (stale cache) | BLOCKED (dependency: `SV_DEBUG_LEVEL_SEQUENCE`, which is batch-only and not implemented) | code review only, see "Review of T5" |
| T5 | A5.4 constant field `const2d` | BLOCKED (dependency: batch plan, rc 4 / BATCH line) | `inv_range()` returns 0 for range ≤ 0, checked by reading the code |
| N1 | ASan start-up no longer overflows in `ColorTable::get_file_contents`; colormaps load identically | PASS (fix confirmed) | ASan smoke UFS and EAGLE-LAM: SMOKE PASS, no `asan-*` log file written (`log_path` was set), no `runtime error`. Colormap equivalence: `cmap_parse_diff.py` replays the old and new tokeniser on all 21 files in `colormaps/`: **0 files differ**. 7 files (BlueWhiteOrangeRed, OceanLakeLandSnow, gui_default, hlu_default, ncl_default, radar, thelix) have lines with more than 4 tokens, which overflowed `carr[4][128]` in the old code. That confirms N1 was a real defect. I didn't reproduce the pre-fix ASan crash in a binary (see Limitations) |

## Numeric check

| var | level | StarViewer min/max (Variable Info) | independent min / max / mean | match? |
|---|---|---|---|---|
| pressfc (ufs_synth.nc) | – | 99245.3 / 102124 | 99245.2890625 / 102124.359375 / 100325.701389 | yes (6 significant digits as displayed) |
| t2m (eagle_lam_synth.nc) | – | 279.211 / 298.975 | 279.2105407714844 / 298.97528076171875 / 288.286376953125 | yes |
| tmp2m (ufs_synth.nc) | – | not displayed | 250.015228 / 299.986633 / 275.017551 | matches §4 reference |
| tmp | 0 | not displayed (needs a level switch) | 161.594376 / 201.571487 / 181.596246 | matches §4 reference |
| tmp | 31 | not displayed | 258.449982 / 298.427124 / 278.451850 | matches §4 reference |
| t2m (eagle_global_synth.nc) | – | not run in GUI | 249.920654296875 / 304.0 / 274.6575342465753 | new reference |

New fixed references (A1.4): `eagle_lam_synth.nc t2m` 279.2105407714844 / 298.97528076171875 / 288.286376953125; `eagle_global_synth.nc t2m` 249.920654296875 / 304.0 / 274.6575342465753.

## Visual check

- `harness/out/20261209-review/starviewer-ufs.png`: the title is `pressfc`. The globe is centred near 0°E/0°N and the GSHHG coastlines are aligned with Africa and South America. The pressure pattern is smooth and radial, red at the centre through yellow and green to cyan, with a grey low over the Gulf of Guinea. Variable Info reads `2025-01-01T06:00:00Z`, `nx=192, nlat=96, nlev=1`, `min=99245.3, max=102124`. Nothing is missing, and the time string is no longer garbage after R3.
- `harness/out/20261209-review/starviewer-eaglelam.png`: the title is `t2m` and Variable Info reads `nx=64, ny=48`, `min=279.211, max=298.975`. Only a small curved strip of colour is drawn, at about (280–350, 160–230) px on a black background, with **no globe texture and no coastlines or state boundaries**. For a 42°x22° CONUS Lambert domain (lon 241.7–283.3, lat 26.8–49.0) this looks implausible. I couldn't check whether it's a regression: the baseline build that would have shown this was killed by the host for low memory (see Limitations). Recorded as N2.
- ASan and non-ASan screenshots are pixel-identical (AE = 0) for both models.

## Review of T5 (code, because A5.2–A5.4 can't run)

- R11: every `&&` guard is now `||` in lister/texturekeeper and the four viewer `draw()` zsec guards, and `get_*` returns 0 on a NULL array. Out-of-range `get_xid(-1)` (slider 0 → `xsec-1`) now safely returns 0. Before, it read `_xid[-1]`.
- R12/R13: the flag is cleared in `BaseTranslator::paintGL` only. `UFS2dViewer::setup()` (on a variable change) calls `reset()`, time changes reset through `previoustimelevel`, and colormap changes now set the flag through `reset_texture1d`. The z key `_nlev-(zsec+1)` matches `set_zid(k)` in all four viewers. In UFS/UFSINCR the x/y keys `xsec-1`/`ysec-1` match `i = xs-1`/`j = ys-1` in the plane functions. EAGLE/EAGLEGLOBAL never store x/y lists, so their unchanged `get_xid(xsec)` always returns 0, which is harmless.
- `MPITranslator::paintGL` overrides `paintGL` and does not clear the flag, so for `mpidemo` the flag stays set and the behaviour is unchanged (always re-tessellate). That's harmless but inconsistent.
- R14: there are no live `1.0/(_valmax-_valmin)` left in compiled code. The only remaining ones are in comments and in the uncompiled `ufs_3dviewer.cpp.cube`.

## Regressions and new issues (for the Planner)

1. **N2 (needs triage, possibly pre-existing): the EAGLE-LAM view shows no globe or coastlines and only a thin strip of the domain.** Evidence: `harness/out/20261209-review/starviewer-eaglelam.png`. Suggested fix/next step: rebuild `HEAD` (`harness/out/20261209-review/base/src` is already exported; run `cleanbuild.sh` from the same directory when the host has memory) and smoke the same YAML. If it's the same, it's pre-existing: check whether `eaglelam` reads the `earth`/`coastline` YAML keys (the yamlfiles example uses a directory for `coastline.name`, but UFS uses a `.shp` path) and check the default camera for LAM. Add a LAM visual criterion to the batch plan.
2. **R7 test is weak.** The synthetic CRS attributes (38.5 / 262.5 / [38.5, 38.5]) equal the hard-coded fallbacks, so `test_readers` can't tell "read from the file" from "fell back". Suggested fix: write non-default values in `make_test_data.py` (for example 40.0 / 265.0 / [33.0, 45.0]) and assert them. Add a second file with a 1-element `standard_parallel` to cover the length check.
3. **Destructor paths aren't covered at runtime.** There is no clean way to quit the GUI under Xvfb (no Quit action, no SIGTERM handler), so R9/R10 controller fixes are only checked by grep and review. Suggested fix: covered by batch-plan B-T1 (a clean exit after `-o`). Until then, consider a `QAction` "Quit" (Ctrl+Q) wired to `qApp->quit()` so the GUI smoke can exit normally.
4. **mpidemo never clears `NV_STATUS_CHANGED`** (`src/mpidemo/mpitranslator.cpp:322`). It's harmless today. Suggested fix: clear the flag after `save_status()` there too, or move the clearing into a non-virtual helper that both `paintGL`s call.
5. N1 has no regression test. Suggested fix: a `test_colortable` ctest case that loads each `colormaps/*.rgb` under ASan and checks `_clen % 3 == 0`. It needs `ColorTable` to be constructible without GL; check this first.

No regressions found in the evaluated scope: warning count unchanged, smoke PASS for both models, numbers match.

## Limitations of this run

- I didn't reproduce the pre-fix ASan crash for N1 or the pre-fix ASan double-free for A2.1 in a binary. A second ASan build of `HEAD` was too expensive in this session. N1's defect is shown statically instead (7 colormap files with more than 4 tokens on a line against `char carr[4][128]`), plus the Generator's ASan trace.
- The persistent baseline build (`HEAD` into `harness/out/20261209-review/build-base`, for before/after screenshots) was **stopped by the host because the system was low on memory**. Per that notice I did not restart it. So there's no before/after screenshot comparison for T5/N1. Colormap equivalence rests on the parser replay over all 21 colormaps, and UFS numbers on the independent stats.

## Feature matrix

`harness/eval/feature-matrix.md` row "EAGLE global / LAM": the StarViewer cell stays ◐ (global not run; the LAM visual is questionable, N2). I updated the evidence column with this run's LAM numeric match and clean ASan start-up.
