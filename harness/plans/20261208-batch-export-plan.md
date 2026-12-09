# Plan: headless batch export (`starviewer -yaml cfg.yaml -batch -o out.png`)

Date: 2026-12-08. Planner: sv-planner. No prior eval reports exist (`harness/reports/` is empty).

## 1. Summary

**Goal.** Add a non-interactive batch mode that loads the YAML config, selects a variable, level and time,
renders one frame off the visible-window path (under Xvfb + Mesa llvmpipe), writes a PNG, prints one
machine-readable `BATCH ...` line on stdout and exits with a meaningful exit code. This is idea #1 in
`doc/comparison.md` ("biggest gap for workflows") and the base for idea #2 (save/restore the view as YAML).

**Contract that already exists in the harness (must be met exactly).**
`harness/scripts/smoke_test.sh` runs `timeout 10 starviewer -help` and greps for `-batch`. If found it runs
`timeout 300 starviewer -yaml <yaml> -batch -o <png>` and needs exit 0 and a PNG with more than 16 distinct colours.
So `-help` must print usage containing `-batch` and exit 0, and batch mode must never wait for user input.

**In scope**
- CLI: `-help|-h|--help`, `-batch`, `-o <file>`, `-var <name>`, `-level <k>`, `-time <t>`, `-width <px>`, `-height <px>`,
  `-colormap <name>`, `-timeout <s>`. `-o` on its own turns batch mode on.
- Optional YAML `batch:` section (same keys plus a small `view:` subsection: `flat`, `colorbar`, `background`).
  Command-line flags win over YAML.
- `BATCH` stdout line with slice statistics, so the Evaluator checks numbers without reading pixels.
- Exit codes (see T1). Under Xvfb + llvmpipe, through GLX. EGL is not needed.
- UFS is required and fully evaluated. Other models get the generic default implementation (variable by name and the
  default level) and must compile, but are not evaluated because there is no test data for them.
- Small robustness fixes that batch mode needs (no `exit(-1)` before the variable is validated, no crash on unknown model,
  no uninitialised pointers in the shutdown path).

**Out of scope** (record, do not do)
- EGL/OSMesa rendering without an X server (needs `QOpenGLWidget`/`QOffscreenSurface`, which is idea #9).
- Replacing `ncReader::handle_error`'s `exit(-1)` everywhere (`src/ncreader/ncreader.cpp:150`, idea #8). Batch mode avoids it
  for the common case by validating the variable name against the reader's variable lists first. Missing-attribute exits
  (`ak`/`bk`) are left as they are.
- Multi-frame or animation export, movie output, camera rotation/zoom keys in YAML (later, with idea #2).
- Writing the current GUI state back to YAML (idea #2).
- Per-model batch overrides for ufsincr/eagle/eagleglobal/eaglelam/mpidemo.

## 2. Review findings (relevant to this change)

| id | file:line | severity | issue | fix |
|---|---|---|---|---|
| F1 | src/main/main.cpp:28-31 | major | `-yaml` as the last argument reads `argv[argc]` (NULL) into `std::string`, which crashes | Check `n+1 < argc` for every option that takes a value. Missing value gives usage and exit 2 (T1) |
| F2 | src/main/main.cpp:55-57 | major | `app.exec()` return value is ignored. `main` always returns 0 | `return app.exec();` (T1) |
| F3 | src/main/main.cpp:7, 33-37 | major | `QApplication` is built before parsing, so `-help` needs an X display. Unknown args only print "Unprocessed" and the GUI still opens | Handle `-help` before `QApplication` is created. In batch mode, unknown options give exit 2 (T1) |
| F4 | src/main/main.cpp:15-16 | minor | `QSurfaceFormat format` with CoreProfile is built but never applied (dead code, and misleading because the GL is fixed-function) | Remove it, or leave it with a comment. Do **not** call `setDefaultFormat(CoreProfile)`: it would break `glBegin` (T1) |
| F5 | src/main/mainwindow.cpp:11,22 | minor | `nvoptions = new NVOptions()` is done twice, so the first one leaks. `yamlHandler` (line 19) is never deleted | Delete the first allocation. Keep `yamlHandler` as a member or delete it after `_setup` (T5) |
| F6 | src/main/mainwindow.cpp:87-107; mainwindow.h:94 | critical (for batch) | `translator` is uninitialised when the model string is unknown. `_setup()` then falls to `default: mpidemo()` and `display->set_translator(<garbage>)` | Initialise it to `nullptr`. Unknown model: in batch, print an error and exit 2; in GUI, show an error message (T5) |
| F7 | src/translator/basetranslator.cpp:21-82 | major | The constructor never initialises `earth`, `coastline`, `windvector`, `windVectorColorTable`, `sliderNspin*`. The destructor deletes `windvector` even though UFS never sets it, so deleting garbage is UB. It is hidden today because `main` leaks `mainwindow` | Set them to `nullptr` in the constructor (T5) |
| F8 | src/ufs/ufs_controller.cpp:139,167,195,287 | major | `_value` comes from `ncReader::getFloat` (`new float[]`) but is released with `free()`. That is mismatched allocation (UB). 13 `free(_value)` sites exist repo-wide | Use `delete[]` in the UFS controller (T5). List the other sites for a later pass |
| F9 | src/ufs/ufs_controller.cpp:97 + src/ufs/ufs_translator.cpp:90 | major | The default variables are hard-coded: the controller loads `hgtsfc` (exit(-1) if missing) and the translator then switches to `pressfc`. Two fields are read, and real files without `hgtsfc` die before batch can choose a variable | Use `hgtsfc`/`pressfc` if present, otherwise the first 2-D variable (T5). In batch, the requested var is applied after setup (T3) |
| F10 | src/ufs/ufs_controller.cpp:217-220 | minor | `set3dvarname` always reads `ugrd`/`vgrd` (exit(-1) if missing) and leaks both arrays on each call | Out of scope. Note in the doc. Batch avoids it only if those vars exist (they do in UFS history files) |
| F11 | src/ufs/ufs_viewer.cpp:302-303 | major (semantics) | The drawn level is `k = _nlev - (zsec+1)`, so slider value 0 shows file level index `nlev-1` (the bottom). A CLI `-level` must state which index it means | `-level` = NetCDF index along `pfull` (same as `field_stats.py`). UFS converts with one helper `drawn_level()`, which both drawing and stats use (T3) |
| F12 | src/ufs/ufs_viewer.cpp:141 | minor | `(nlev <= zsec) && (0 > zsec)` can never be true, so the bounds guard is dead | Change it to `||` (T3) |
| F13 | src/ufs/ufs_viewer.cpp:455-478 | minor | The min/max/sum loop accumulates `total` in `float` (192×96×32 values), which loses precision in the mean. For 3-D vars the colour range is the whole volume, not the drawn level | Batch slice stats accumulate in `double` over the drawn level only (T3). Leave the colour range unchanged, and report it separately as `range_min/range_max` |
| F14 | src/translator/basetranslator.cpp:519-532, 1398-1414 | minor | `SaveImage()` reads the frame buffer after the buffer swap (back buffer undefined), uses a fixed `char[128]`, `sprintf`, and ignores `QImage::save`'s return value | Batch adds its own capture path (T2). The GUI button is left as is |
| F15 | src/translator/basetranslator.cpp:1550-1563 | minor | `paintGL` clears to black, then sets the background colour after the clear. It only works because `UFS2dViewer::draw` clears again | Note only. Check that `background: white` renders white for UFS (T4) |
| F16 | src/shared/yamlhandler.cpp:73-120 | major | `as<string>()` on missing keys and `YAML::Load` on a bad file throw `YAML::Exception`. `ColorTable`/`Earth` `throw(errno)` (an int) when `STARVIEWERHOME` is unset. Nothing catches these, so the program aborts with SIGABRT | In `main`, wrap construction in `try { } catch (const std::exception&) { } catch (int) { } catch (...) { }`, then exit 3 with a message (T5) |
| F17 | src/view/pixel_viewer.cpp:60; src/shared/colorTable.cpp:146 etc. | minor | `strcpy(buf, getenv(...))` into `char[1024]` can overflow, and `getenv("NV_HOME")` NULL is not checked | Note only (out of scope) |
| F18 | src/topography/topography.cpp:20,150,489 | minor | Hard-coded `/Users/starviewer/work/nv/...` paths | Note only (out of scope) |
| F19 | src/main/CMakeLists.txt:24-37 | major (debt) | `../ncreader/*.cpp` and `../geometry/geometry.cpp` are compiled into the executable **and** linked from the `ncreader`/`geometry` libraries. That duplicate is why `-Wl,--allow-multiple-definition` is needed. `file(GLOB_RECURSE SOURCES ...)` is unused | Out of scope. New batch sources are added to the explicit `add_executable` list (T2) |
| F20 | src/widget/controlWidget.cpp:201,214; src/ufs/ufs_translator.cpp:319 | minor | `get_ndvNames` returns `new string[]` and callers never free it | Batch code must `delete[]` what it gets, or use the controller's `vector<string>` (T3) |

## 3. Tasks

Order: T1 → T2 → T3 → T4 → T5. T1 and T2 must both land before the Evaluator runs `smoke`: once `-help` mentions
`-batch`, `smoke_test.sh` switches to batch mode. T5 is independent and can go anywhere after T2.

### Common evaluator setup (Git Bash on the Windows host)
```bash
cd /c/Users/huang/Documents/starviewer
export PATH="/c/Program Files/Docker/Docker/resources/bin:$PATH" SV_RUNTIME=docker
SV=harness/scripts/sv-container.sh
$SV build                                  # must end with "BUILD OK"
$SV testdata                               # regenerates harness/testdata/ufs_synth.nc + ufs-synth-config.yaml
# Batch helper used below (xvfb-run, xauth, ImageMagick, md5sum are all in starviewer:sif-test):
B='mkdir -p harness/out/batch; LIBGL_ALWAYS_SOFTWARE=1 QT_X11_NO_MITSHM=1 xvfb-run -a -s "-screen 0 1600x1000x24" build/main/starviewer -yaml harness/testdata/ufs-synth-config.yaml'
```
Run a case with: `$SV exec "$B -batch -o harness/out/batch/x.png <flags>; echo rc=\$?"`.

### Exit-code contract (defined in T1, used by everyone)
| rc | meaning |
|---|---|
| 0 | image written and validated |
| 2 | usage error: bad or missing option value, unknown option in batch mode, missing `-o` and no `batch.output`, unknown model |
| 3 | data/config error: YAML unreadable, variable not in file, level/time out of range, exception during load |
| 4 | render/save error: null image, uniform image (≤16 colours), `QImage::save` returned false |
| 5 | watchdog timeout (`-timeout`, default 120 s) |
| 6 | no display: batch mode, `DISPLAY` unset and `QT_QPA_PLATFORM` unset. Print a hint to use `xvfb-run` |

---

### T1: command-line parsing, `-help`, exit codes
- **Files:** `src/main/main.cpp`; new `src/main/batchoptions.h` (a plain struct `BatchOptions { bool batch; string out, var, colormap; int level=-1, time=-1, width=1024, height=768, timeout=120; }` plus `bool parse_args(int, char**, string& yaml, BatchOptions&, string& err)` and `void print_usage(ostream&, const char* argv0)`).
- **Change.**
  1. Before `QApplication` is constructed, scan argv for `-help`, `-h`, `--help`. Print usage to **stdout** and `return 0`.
     The usage must list every flag above, and the literal `-batch` must appear in it.
  2. Construct `QApplication app(argc, argv)`. Qt removes its own options such as `-platform`, `-display`.
  3. Parse the remaining args. Lowercase only the option names, never their values (`-o`, `-yaml` and `-var` values are case-sensitive).
     Every value-taking option checks `n+1 < argc` (F1). Integer values use `strtol` with full-consumption checks.
     `width`/`height` must be in [64, 8192], `level`/`time` ≥ 0 when given, `timeout` must be in [1, 3600]. Otherwise exit 2.
  4. `-o` implies batch mode. In batch mode an unknown option gives exit 2. In GUI mode keep today's "Unprocessed" warning.
  5. Batch mode with `getenv("DISPLAY")` and `getenv("QT_QPA_PLATFORM")` both empty: print `starviewer: batch mode needs an X server, e.g. xvfb-run -a starviewer ...` and exit 6. The check must run **before** `QApplication` is built, otherwise Qt aborts.
  6. `return app.exec();` (F2). Remove or comment the unused `QSurfaceFormat` (F4).
  7. No `-yaml`: keep printing usage, but exit 2 instead of 0. GUI users who run it bare still get the usage text.
- **Risk:** low. The GUI path is unchanged apart from stricter value checks.
- **Acceptance (container):**
  - A1.1 `$SV build` passes. Warning count no higher than today (2).
  - A1.2 `$SV exec 'build/main/starviewer -help; echo rc=$?'` (no X server) prints usage containing `-batch`, `-o`, `-var`, `-level`, `-width`, then `rc=0`.
  - A1.3 `$SV exec 'build/main/starviewer -yaml; echo rc=$?'` prints `rc=2` (no segfault).
  - A1.4 `$SV exec 'build/main/starviewer -yaml harness/testdata/ufs-synth-config.yaml -batch -o /tmp/x.png -width abc; echo rc=$?'` prints `rc=2`.
  - A1.5 `$SV exec 'env -u DISPLAY build/main/starviewer -yaml harness/testdata/ufs-synth-config.yaml -batch -o /tmp/x.png; echo rc=$?'` prints `rc=6` and the xvfb-run hint.
  - A1.6 `$SV exec "$B -batch -o harness/out/batch/x.png -bogus; echo rc=\$?"` prints `rc=2`.

### T2: BatchRunner – render the default view, save it, exit
- **Files:** new `src/main/batchrunner.h/.cpp` (a QObject); `src/main/main.cpp`; `src/main/mainwindow.h/.cpp`
  (constructor takes `bool batch=false`, plus `BaseTranslator* get_translator()` and `string model_name()`); `src/translator/basetranslator.h/.cpp`
  (new public `QImage renderToImage(int w, int h, QString* method)`, `double get_minval()/get_maxval()`, `string get_varname()`);
  `src/main/CMakeLists.txt` (add `batchrunner.cpp` to `add_executable`; `AUTOMOC` must already cover it, otherwise add the header).
- **Change.**
  1. `MainWindow(yaml, batch=true)` does **not** show `controlPanel` as a separate top-level window, because it could overlap the GL window.
     `controlPanel->setup()` must still run, because the translator's `sliderNspin*` pointers come from it.
  2. `main`: in batch mode, create `MainWindow`, set `translator->setFixedSize(w,h)`, `mainwindow->adjustSize(); show();`,
     then `QTimer::singleShot(0, runner, &BatchRunner::run)`, and start a watchdog `QTimer` (`opts.timeout` s → stderr message, `QCoreApplication::exit(5)`).
  3. `BatchRunner::run()`:
     a. Wait (`processEvents` loop, max 10 s) until `translator->windowHandle() && windowHandle()->isExposed()`. Otherwise exit 4.
     b. Call `renderToImage(w,h,&method)`:
        - Primary (`method="fb"`): `makeCurrent(); setAutoBufferSwap(false); updateGL(); img = grabFrameBuffer(false); setAutoBufferSwap(true);`.
          With auto-swap off, `paintGL` (including the `QPainter` labels) leaves the frame in the back buffer, which `grabFrameBuffer` reads.
        - Fallback (`method="window"`): when the primary image is null or uniform, use `QGuiApplication::primaryScreen()->grabWindow(translator->winId()).toImage()`.
          This is the same thing `import -window root` does in today's smoke test.
     c. Validate: not null; size == w×h (scale with `devicePixelRatio` if it is not 1); more than 16 distinct RGB colours
        (count on a 4× subsample, the same idea as `convert -format %k`). Otherwise exit 4.
     d. `img.save(out)`, with the format taken from the file suffix (png default, jpg allowed). `false` → exit 4 with `strerror`-style text.
     e. Print **exactly one** line to stdout and flush it:
        `BATCH model=<m> var=<v> level=<k> time=<t> min=<..> max=<..> mean=<..> range_min=<..> range_max=<..> width=<w> height=<h> grab=<fb|window> out=<path>`
        All floats use `QString::number(x,'g',9)`. In T2, `min/max` = `range_min/range_max` = the translator's `_minval/_maxval`, `mean=nan`. T3 adds real slice stats.
        Progress and debug output must go to **stderr** so stdout holds only the BATCH line, which keeps it grep-able.
     f. `QCoreApplication::exit(0)`. `main` returns `app.exec()`.
  4. Do not delete `mainwindow` at exit in this task. Shutdown is safe only after T5 (F7).
- **Risk:** medium. GL readback semantics under Mesa/Xvfb are the uncertain part; the window-grab fallback covers it.
  Text drawn by `QPainter` must appear in the PNG. If it is missing with `fb`, report that and do not hide it.
- **Acceptance (container):**
  - A2.1 `$SV build` passes.
  - A2.2 `$SV smoke harness/testdata/ufs-synth-config.yaml` prints `SMOKE PASS`, and `harness/out/smoke/starviewer.log` shows that batch mode ran (it contains the `BATCH ` line).
  - A2.3 `$SV exec "$B -batch -o harness/out/batch/default.png; echo rc=\$?"` gives rc=0. The stdout line starts with `BATCH model=ufs var=pressfc`,
        `min=99245.289 max=102124.359` within rel. 1e-6 of `$SV stats harness/testdata/ufs_synth.nc pressfc` (99245.2890625 / 102124.359375).
  - A2.4 `$SV exec 'identify harness/out/batch/default.png'` reports `PNG 1024x768`. With `-width 800 -height 600` it reports `800x600`.
  - A2.5 Determinism: run A2.3 twice to `a.png`/`b.png`. `$SV exec 'compare -metric AE harness/out/batch/a.png harness/out/batch/b.png null: 2>&1'` ≤ 0.1 % of the pixels (≤ 786 for 1024×768); 0 is expected.
  - A2.6 Wall time for A2.3 is under 60 s; no process is left running.
  - A2.7 Visual (Evaluator reads the PNG): a globe with a coloured pressfc field and coastlines, not black or empty. Record which `grab=` method was used.

### T3: variable / level / time selection and slice statistics
- **Files:** `src/translator/basetranslator.h/.cpp` (virtual batch API with generic defaults); `src/ufs/ufs_translator.h/.cpp`,
  `src/ufs/ufs_controller.h/.cpp`, `src/ufs/ufs_viewer.h/.cpp` (UFS overrides); `src/main/batchrunner.cpp`.
- **Change.**
  1. BaseTranslator virtual API (the defaults let every model work at a basic level):
     - `virtual bool batch_select_variable(const string& name, string& err)`: look `name` up in `get_ndvNames(2)` then `get_ndvNames(3)`
       (and `delete[]` the arrays, F20). Call `select2dVar`/`select3dVar(QString)`. If not found, `err` lists the available names → exit 3.
       Check before any reader call, so an unknown name never reaches `ncReader::handle_error`.
     - `virtual int batch_num_levels()` defaults to 1. `virtual int batch_num_times()` defaults to `_maxTime`.
     - `virtual bool batch_set_level(int fileLevel, string& err)` defaults to `setValueZ(fileLevel)`. `virtual bool batch_set_time(int t, string& err)` defaults to `setValueT(t)`.
     - `virtual bool batch_slice_stats(double& mn, double& mx, double& mean)` defaults to `_minval/_maxval`, `mean=NaN`, and returns false.
  2. UFS overrides:
     - `batch_num_levels()` returns `geometry->get_nlev()` (1 for 2-D vars after `set2dvarname`).
     - `batch_set_level(L)`: require `0 ≤ L < nlev`, then set `zsec = nlev-1-L` through `setValueZ` (F11).
       Add `int UFS2dViewer::drawn_level() const { return _nlev - (nvoptions->get_zsec()+1); }` and use it in `_sphereDisplay`, `_flatDisplay`
       and the other places that compute `k = _nlev-k1`, so drawing and stats share one formula. Fix F12.
     - `batch_slice_stats`: loop over `pltvar`/`_var` at `drawn_level()` for the current time (the same offset expression the viewer draws with:
       `(t*_nlev + k)*_nlat*_nlon`), `double` accumulation, NaN skipped. Expose it through the controller to the translator.
     - `batch_set_time(t)`: UFS has `_maxTime=1`, so only t=0 is valid; anything else → exit 3 with "file has 1 time".
  3. BatchRunner order: select the variable → set the level (2-D var with `-level` > 0: warning on stderr, report `level=0`) → set the time →
     `-colormap` (check that `$STARVIEWERHOME/colormaps/<name>.rgb` exists, else exit 3) → render → stats → BATCH line.
     The BATCH `min/max/mean` come from `batch_slice_stats`. `range_min/range_max` stay the colour range (`_minval/_maxval`).
- **Risk:** medium. The level mapping is the most likely mistake; A3.3 and A3.4 are designed to catch it.
- **Acceptance (container):** (use rel. tolerance 1e-6 for min/max and 1e-5 for mean against `$SV stats <nc> <var> <lev>`)
  - A3.1 `-var tmp2m` → rc 0, `min=250.015228 max=299.986633 mean≈275.017551`.
  - A3.2 `-var tmp -level 0` → `min≈161.594376 max≈201.571487 mean≈181.596246`; `range_min≈161.594376 range_max≈298.427124` (whole-volume colour range).
  - A3.3 `-var tmp -level 31` → `min≈258.449982 max≈298.427124 mean≈278.451850`. `-level 15` → `min≈208.459991 max≈248.437119`.
  - A3.4 The PNGs for `tmp` at level 0 and level 31 differ (`compare -metric AE` > 1 % of pixels). The level-0 one has a smaller radius (top of atmosphere is drawn at `_k2r(k)`). Evaluator: describe it visually.
  - A3.5 `-var ugrd -level 5` → `min≈0.441685 max≈25.3046 mean≈16.1236`. `-var spfh -level 31` → `max≈0.0196823`.
  - A3.6 `-var nosuchvar` → rc 3; stderr lists `pressfc`, `tmp2m`, `hgtsfc`, `tmp`, ...; no `NetCDF: Variable not found` line (so `handle_error` never ran).
  - A3.7 `-var tmp -level 32` → rc 3. `-time 1` → rc 3. `-var pressfc -level 3` → rc 0, warning on stderr, BATCH shows `level=0`.
  - A3.8 `-colormap BlWhRe` → rc 0 and a PNG different from the default colormap. `-colormap nosuch` → rc 3.
  - A3.9 GUI is unchanged: `SV_SMOKE_WAIT=20` is not testable now because smoke uses batch, so the Evaluator runs the GUI path manually:
        `$SV exec 'LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a -s "-screen 0 1600x1000x24" timeout 20 build/main/starviewer -yaml harness/testdata/ufs-synth-config.yaml; echo rc=$?'` → `rc=124`, meaning it stayed alive until timeout and did not crash.

### T4: YAML `batch:` section, view toggles, example config
- **Files:** `src/shared/yamlhandler.h/.cpp` (optional getters, no throw when absent); `src/main/main.cpp` / `batchoptions.h` (merge: YAML first, CLI overrides);
  `src/main/batchrunner.cpp` (apply the view); new `yamlfiles/ufs-batch-example.yaml`.
- **Schema** (all keys optional):
  ```yaml
  batch:
    output: harness/out/batch/from-yaml.png   # used when -o is not given (still needs -batch)
    var: tmp
    level: 10          # NetCDF index along pfull (0 = first level in the file)
    time: 0
    width: 1024
    height: 768
    colormap: BlWhRe
    view:
      flat: false      # selectFlat
      colorbar: true   # selectColorBar
      background: black   # black|white -> selectBackground
  ```
  Unknown keys under `batch:` give a stderr warning but are not an error. Wrong types (e.g. `level: abc`) → exit 2.
- **Example YAML:** use **relative** paths (`data/earth.bmp`, `data/gshhg-shp-2.3.7/GSHHS_shp/c/GSHHS_c_L1.shp`,
  `colormaps/`, `harness/testdata/ufs_synth.nc`), resolved against the current directory (`/work/starviewer` in the container).
  No `/scratch*` or `/work*` paths. A comment says that relative paths are relative to the cwd, not to the YAML file.
- **Risk:** low. `yaml-cpp` 0.7 API: use `node["k"].IsDefined()` and `as<T>()` inside try/catch.
- **Acceptance (container):**
  - A4.1 `$SV exec 'LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a -s "-screen 0 1600x1000x24" build/main/starviewer -yaml yamlfiles/ufs-batch-example.yaml -batch; echo rc=$?'`
        → rc 0; the file named in `batch.output` exists; BATCH shows `var=tmp level=10`; `min/max/mean` match `$SV stats harness/testdata/ufs_synth.nc tmp 10` (tolerances as in T3).
  - A4.2 Same command plus `-var tmp2m -o harness/out/batch/override.png`: the CLI wins (BATCH `var=tmp2m`, file at the override path).
  - A4.3 `view.flat: true` gives a flat lat-lon map, not a globe (visual). `view.background: white` gives corner pixels that are white
        (`$SV exec 'convert <png> -format "%[pixel:p{2,2}]" info:'` → `srgb(255,255,255)` or `white`).
  - A4.4 `grep -nE '/scratch|/work' yamlfiles/ufs-batch-example.yaml` returns nothing.
  - A4.5 The existing `harness/testdata/ufs-synth-config.yaml` (no `batch:` section) still works in batch (A2.3 unchanged).

### T5: robustness fixes needed by batch mode
- **Files:** `src/main/main.cpp`, `src/main/mainwindow.h/.cpp`, `src/translator/basetranslator.cpp`, `src/ufs/ufs_controller.cpp`, `src/ufs/ufs_translator.cpp`.
- **Change.**
  1. F6: `translator = nullptr` in `MainWindow`. If `myParser` is null or the translator is null: batch → `throw`/return an error that leads to exit 2 with `Unknown model '<x>'`;
     GUI → `QMessageBox::critical` and exit 2. Remove the `default: mpidemo()` fallthrough for unknown models (keep `case MPIDEMO`).
  2. F7: set `earth`, `coastline`, `windvector`, `windVectorColorTable` and `sliderNspinX/Y/Z/T` to `nullptr` in the `BaseTranslator` constructor.
  3. F5: remove the duplicate `new NVOptions()`. Keep `yamlHandler` as a member and delete it in the destructor.
  4. F8: change `free(_value)` to `delete[] _value` in `src/ufs/ufs_controller.cpp` (4 sites). Leave the other models (they are listed in the doc).
  5. F9: `UFSController::setup` uses `hgtsfc` if it is in `getV2dNames()`, otherwise the first 2-D name (none → error, which leads to exit 3 in batch).
     `UFSTranslator::setup` uses `pressfc` if present, otherwise the controller's variable.
  6. F16: in `main`, wrap the MainWindow construction and `app.exec()` in try/catch: `YAML::Exception`/`std::exception` → "config error: <what>", `int` → "error <n> (is STARVIEWERHOME set?)".
     All of these exit 3 (batch) or print and exit 3 (GUI).
  7. Empty `input.data` list: `UFSTranslator` constructor `datafiles[0]` → check it and report a config error (exit 3).
- **Risk:** low–medium. Item 1 changes GUI behaviour for unknown models (today that is UB).
- **Acceptance (container):**
  - A5.1 `$SV build` passes and A2.2, A3.1 and A3.3 still pass.
  - A5.2 A YAML with `model: nosuch` (Evaluator writes it to `harness/out/batch/bad-model.yaml`) → batch rc 2, message `Unknown model`.
  - A5.3 A YAML with `input: {data: []}` → rc 3, no segfault. A non-existent YAML path → rc 3.
  - A5.4 A file without `hgtsfc` (Evaluator: `$SV exec 'python3 -c "..."'` copies `ufs_synth.nc` without `hgtsfc` into `harness/out/batch/nohgt.nc` with netCDF4, plus a YAML pointing at it) →
        batch `-var tmp2m` rc 0 with correct stats. Before T5 this exited with `NetCDF: Variable not found`.
  - A5.5 `env -u STARVIEWERHOME` batch run → rc 3 with the STARVIEWERHOME hint, not SIGABRT (rc 134).

## 4. Checks (numerical)

Reference values come from `harness/compare/field_stats.py` on today's `harness/testdata/ufs_synth.nc` (192×96×32, time=1).
Compare the BATCH `min/max/mean` with `$SV stats <nc> <var> <lev>`. Tolerance: rel. 1e-6 for min/max (both float32 from the same file), rel. 1e-5 for the mean (double accumulation in SV vs numpy).

| var | level | min | max | mean | task |
|---|---|---|---|---|---|
| pressfc | – | 99245.2890625 | 102124.359375 | 100325.701389 | T2/T3 |
| tmp2m | – | 250.015228 | 299.986633 | 275.017551 | T3 |
| hgtsfc | – | 0 (−0.0) | 2998.39600 | 607.574436 | T5 (default var) |
| tmp | 0 | 161.594376 | 201.571487 | 181.596246 | T3 (level mapping, top) |
| tmp | 15 | 208.459991 | 248.437119 | 228.461860 | T3 |
| tmp | 31 | 258.449982 | 298.427124 | 278.451850 | T3 (level mapping, bottom) |
| tmp (colour range) | all | 161.594376 | 298.427124 | – | T3 `range_min/range_max` |
| ugrd | 5 | 0.441685 | 25.3046 | 16.1236 | T3 |
| spfh | 31 | 5.99657e-06 | 0.0196823 | 0.00985070 | T3 (small values, 'g' 9 formatting) |

Image checks: size via `identify`, non-blank (> 16 colours, the same rule as `smoke_test.sh`), determinism via `compare -metric AE`,
level and colormap sensitivity (images must differ), and white background via a pixel probe.

**comparison.md ideas addressed:** #1 batch mode (fully). The table row "Batch image export (no GUI)" goes from ❌ to ◐ (UFS verified; needs Xvfb, so not truly
GUI-free like ParaView EGL). #2 save/restore view (partly: the YAML `batch:`/`view:` schema is the target format a later "Save view" button will write).
#8 better errors (partly: variable validation before the reader, no aborts on YAML/env errors in batch). Headless rendering row stays ✅ (Xvfb + llvmpipe).

## 5. Doc impact (Documenter)

- `README.md`: a "Batch / headless export" section with usage, flags, the exit-code table, an `xvfb-run` example, and the `BATCH` line format.
- `CLAUDE.md`: remove "no batch/headless image-export mode" from Known technical debt. Add a line for `-batch` next to Build/run.
- `doc/comparison.md`: update the "Batch image export" row (❌ → ◐ verified for UFS, needs X/Xvfb) and mark idea #1 as done (UFS), with a note on idea #2's schema.
- `harness/eval/feature-matrix.md`: add a batch-export row with its verification status from the eval report.
- `harness/README.md`: note that `smoke` now goes through batch mode automatically, and add the `$B` helper / `xvfb-run` recipe for manual batch checks.
- `yamlfiles/` docs (README or a comment block): the `batch:` schema, and that relative paths are resolved against the cwd.
- `CHANGELOG.md`: Added batch mode, `-help`; Fixed F1, F2, F5–F9, F12, F16; Changed: unknown model is now an error.
- Known limitations to state: needs an X server (Xvfb), UFS only verified, single time level, `set3dvarname` still needs `ugrd`/`vgrd` (F10),
  and `ncReader` still `exit(-1)`s on missing attributes (idea #8).
