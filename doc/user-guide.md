# StarViewer user guide

This guide covers starting StarViewer, quitting the GUI, and the headless batch export mode. The legacy HTML guide
([`doc/index.html`](index.html), [`doc/userGuide/`](userGuide/)) describes the GUI control panel and layers
(contours, isosurfaces, wind vectors, LIC, trajectories, coastlines, state boundaries, topography, colormaps,
animation, saving JPGs for movies). Those GUI features have **not** been re-verified by the harness. The sections
below are, unless a note says otherwise.

> Verification status: everything marked "verified" was run in the 2026-12-09 batch-export harness cycle
> (`harness/reports/20261209-batch-export-eval.md`) with Docker, image `starviewer:sif-test` (Qt 5.15.3, GCC 11.4,
> Xvfb + Mesa llvmpipe 23.2.1). The same commands under Apptainer/Singularity have **not** been verified.

Run StarViewer inside the container. In these examples `SV=harness/scripts/sv-container.sh`, and commands run from
the repository root. The wrapper sets `STARVIEWERHOME` to the repository inside the container.

## Starting the GUI

```bash
build/main/starviewer -yaml <config.yaml>
```

You need an X display. The model is taken from `application.model` in the YAML file (`ufs`, `ufsincr`, `eagle`,
`eagleglobal`, `eaglelam`, `mpidemo`). If the model name is unknown, StarViewer shows an error dialog with the
message `Unknown model '<name>' (application.model in <file>)` and exits with code 2 (verified).

`starviewer -help` (also `-h`, `--help`) prints the usage text and exits 0. It does not need an X server (verified).

### Quitting

**File → Quit** (shortcut **Ctrl+Q**) closes StarViewer cleanly with exit code 0, and the model's destructors run
(verified for UFS, EAGLE global and EAGLE LAM). Before this cycle the GUI had no Quit action.

### Vertical levels in the GUI (UFS)

The Z slider position and the NetCDF level index run in opposite directions: Z = 31 draws file level 0, which is
the same as batch `-level 0` (verified with the 32-level synthetic file). Higher levels in the atmosphere (lower
NetCDF index for UFS, where `pfull` runs top-down) are drawn on a **larger** sphere: radius
`1 + 0.5*(nlev-k)/nlev` (`UFS2dViewer::_k2r`).

## Batch (headless) export

Batch mode loads the YAML file, draws one frame, writes it as PNG or JPEG, prints one summary line and exits.
It still uses the normal OpenGL window, so it **needs an X server**. On a node with no display, use Xvfb.

![Batch output: tmp at level 31 of the synthetic UFS file](images/batch-ufs-tmp-level31.png)

*`-var tmp -level 31` on the synthetic UFS file (batch, Xvfb + llvmpipe).*

### Quick example

```bash
SV=harness/scripts/sv-container.sh
$SV build
$SV testdata                    # harness/testdata/ufs_synth.nc + ufs-synth-config.yaml
$SV exec 'mkdir -p harness/out/batch; LIBGL_ALWAYS_SOFTWARE=1 QT_X11_NO_MITSHM=1 \
  xvfb-run -a -s "-screen 0 1600x1000x24" build/main/starviewer \
  -yaml harness/testdata/ufs-synth-config.yaml -batch -var tmp -level 31 -o harness/out/batch/tmp-31.png'
```

`$SV smoke` also uses batch mode now: `harness/scripts/smoke_test.sh` checks whether `-help` lists `-batch` and,
if so, runs `-batch -o harness/out/smoke/starviewer.png` instead of taking a screenshot (verified).

### Options

From `print_usage` in `src/main/batchoptions.cpp` (option names are case-insensitive):

| Option | Meaning |
|---|---|
| `-help`, `-h`, `--help` | Print the usage text and exit 0 |
| `-yaml <file>` | Run configuration (required) |
| `-batch` | Render one frame, write an image and exit |
| `-o <file>` | Output image. `.png` by default, `.jpg`/`.jpeg` writes JPEG. Implies `-batch` |
| `-var <name>` | Variable to show (default: the model's default variable). Case-sensitive |
| `-level <k>` | NetCDF level index along the vertical dimension (0 = first level in the file) |
| `-time <t>` | Time index (0 = first) |
| `-width <px>` | Image width, 64 to 8192 (default 1024) |
| `-height <px>` | Image height, 64 to 8192 (default 768) |
| `-colormap <name>` | Colormap from `$STARVIEWERHOME/colormaps/<name>.rgb` |
| `-timeout <s>` | Watchdog, 1 to 3600 seconds (default 120) |

Notes (all verified unless stated):
- Every value-taking option needs a value. A missing or non-integer value, or one out of range, gives exit code 2.
- In batch mode an unknown option is an error (exit 2). In GUI mode it is only reported on stderr as
  `Unprocessed argv[n]`. Qt's own options (`-platform`, `-display`, `-geometry`, `-style`, ...) are passed to Qt.
- `-batch` without `-o` and without `batch.output` in the YAML gives exit 2.
- An unknown `-var` gives exit 3 and lists the available names, for example
  `available: pressfc, tmp2m, hgtsfc, tmp, ugrd, vgrd, spfh, dpres, delz`. No image is written.
- `-level` beyond the variable's levels gives exit 3. For a 2-D variable, `-level` > 0 prints a warning and uses
  level 0.
- `-time` beyond the file's times gives exit 3. Only `-time 0` has been tested, because the synthetic UFS file has
  one time. Time stepping with a multi-time file is **not verified**.
- Images bigger than the Xvfb screen work (4096x4096 tested).
- The output directory must exist. Otherwise the write fails with exit 4 (`cannot write ... No such file or directory`).
- Output is deterministic: two runs with the same arguments give pixel-identical PNGs.
- The watchdog starts after the data has loaded, so `-timeout` does not cover a hang while reading the YAML,
  colormaps or NetCDF files (known issue I-4).

### Exit codes

| Code | Meaning |
|---|---|
| 0 | OK |
| 2 | Usage error: bad or missing option value, unknown option (batch), no output file, unknown model, bad `batch:` key value |
| 3 | Data or config error: YAML missing or unreadable, variable/level/time/colormap not found, empty `input.data`, `STARVIEWERHOME` not set, exception while loading |
| 4 | Render or save error: null image, wrong size, uniform image (16 or fewer distinct colours), write failed |
| 5 | Watchdog timeout (`starviewer: batch: watchdog timeout after N s`) |
| 6 | Batch mode with neither `DISPLAY` nor `QT_QPA_PLATFORM` set (`batch mode needs an X server, e.g. xvfb-run -a starviewer ...`) |

The no-display check (code 6) looks only at the `DISPLAY` and `QT_QPA_PLATFORM` environment variables. Passing
Qt's `-platform` or `-display` on the command line does not satisfy it (known issue I-5). Rendering with
`QT_QPA_PLATFORM=offscreen` instead of an X server has **not** been tested.

### The BATCH line

On success, stdout holds exactly one line (everything else, including model progress messages, goes to stderr):

```
BATCH model=ufs var=pressfc level=0 time=0 min=99245.2891 max=102124.359 mean=100325.702 range_min=... range_max=... width=1024 height=768 grab=fb out=harness/out/batch/x.png
```

| Field | Meaning |
|---|---|
| `model` | `application.model` |
| `var`, `level`, `time` | What was drawn. `level` is the NetCDF index. `time` echoes the requested index (I-7) |
| `min`, `max`, `mean` | Statistics of the drawn slice, 9 significant digits. UFS computes them in double precision and skips NaN. The EAGLE models use a generic path: `min`/`max` are the colour range and `mean=nan` |
| `range_min`, `range_max` | Colour-scale range. For a UFS 3-D variable this is the whole-volume min/max, not the slice |
| `width`, `height` | Image size in pixels |
| `grab` | `fb` (frame buffer read) or `window` (fallback window grab). Every verified run used `fb` |
| `out` | The file that was written |

UFS `min`/`max`/`mean` matched an independent netCDF4 computation to about 1e-8 relative error for `pressfc`,
`tmp2m`, `hgtsfc`, `tmp` (levels 0, 3, 10, 15, 31), `ugrd`, `spfh` and a constant field (verified).

### Running under Xvfb

`xvfb-run -a` is the simplest way. Set `LIBGL_ALWAYS_SOFTWARE=1` (Mesa llvmpipe) and `QT_X11_NO_MITSHM=1`:

```bash
LIBGL_ALWAYS_SOFTWARE=1 QT_X11_NO_MITSHM=1 xvfb-run -a -s "-screen 0 1600x1000x24" \
  build/main/starviewer -yaml cfg.yaml -batch -o out.png
```

**stdout and stderr are merged by Debian's `xvfb-run`** (it runs the program with `2>&1`). To get only the summary,
filter with `grep '^BATCH '`. To keep the two streams apart, start Xvfb yourself:

```bash
export LIBGL_ALWAYS_SOFTWARE=1 QT_X11_NO_MITSHM=1
export XDG_RUNTIME_DIR=$(mktemp -d); chmod 700 "$XDG_RUNTIME_DIR"
Xvfb :91 -screen 0 1600x1000x24 >/dev/null 2>&1 & XPID=$!
export DISPLAY=:91; sleep 2
build/main/starviewer -yaml cfg.yaml -batch -o out.png >batch.out 2>batch.err; echo "rc=$?"
kill $XPID
```

On success stderr ends with `batch: shutdown complete`.

### The YAML `batch:` section

The YAML file may hold the same settings in an optional `batch:` section. It is read only in batch mode (`-batch`
or `-o` on the command line). **Command-line options win**: each key is used only when the matching option was not
given. `batch.output` is used only when `-o` is absent, and you still need `-batch`.

| Key | Type | Same as / meaning |
|---|---|---|
| `output` | string | `-o` |
| `var` | string | `-var` |
| `level` | integer >= 0 | `-level` |
| `time` | integer >= 0 | `-time` |
| `width`, `height` | integer 64..8192 | `-width`, `-height` |
| `colormap` | string | `-colormap` |
| `view.flat` | bool (`true/false`, `yes/no`, `on/off`, `1/0`) | `true` draws a flat lat-lon map instead of the globe. YAML only |
| `view.colorbar` | bool | Show the colour bar. YAML only |
| `view.background` | `black` or `white` | Background colour. YAML only |

A wrong type or value (for example `level: abc`) gives exit 2 with a message naming the key. An unknown key under
`batch:` or `batch.view:` prints a warning and is ignored. A YAML file without `batch:` works as before. There is no
`-timeout` key in the YAML.

Example: [`yamlfiles/ufs-batch-example.yaml`](../yamlfiles/ufs-batch-example.yaml) (synthetic UFS file, `tmp`
level 10, `BlWhRe` colormap). Its paths, like those of every StarViewer YAML file, are **relative to the current
directory**, not to the YAML file, so run it from the repository root after `$SV testdata`:

```bash
$SV exec 'mkdir -p harness/out/batch; LIBGL_ALWAYS_SOFTWARE=1 QT_X11_NO_MITSHM=1 \
  xvfb-run -a build/main/starviewer -yaml yamlfiles/ufs-batch-example.yaml -batch'
# -> harness/out/batch/from-yaml.png, BATCH ... var=tmp level=10 ...
$SV exec 'LIBGL_ALWAYS_SOFTWARE=1 QT_X11_NO_MITSHM=1 \
  xvfb-run -a build/main/starviewer -yaml yamlfiles/ufs-batch-example.yaml -batch -var tmp2m -o harness/out/batch/override.png'
# CLI wins: var=tmp2m, override.png written, from-yaml.png not written
```

Known issue I-2: `view.flat: true` with `background: white` draws the colour bar as a solid black bar and the map
colours look washed out. With `background: black` it looks right.

### Models in batch mode

| Model | Status |
|---|---|
| `ufs` | Verified: all options, slice statistics, `batch:` section |
| `eagleglobal` | Verified with the synthetic file (generic path: `min`/`max` = colour range, `mean=nan`). `-level` > 0 is ignored with a warning |
| `eaglelam` | Data values verified, but the image shows only a small patch of the domain with no globe or coastlines (known issue N2) |
| `eagle`, `ufsincr`, `mpidemo` | Not tested in batch mode |

### Debug-only environment variables

These exist for harness testing. They are not a stable interface and may change.

| Variable | Effect |
|---|---|
| `SV_DEBUG_LEVEL_SEQUENCE="k1,k2,..."` | Batch mode only (ignored with a warning in the GUI). After the variable is selected, renders one frame per level in the same process and GL context, and writes `<stem>-<k><rep><ext>` from the `-o` name, where `<rep>` is empty the first time a level appears, then `b`, `c`, ... (`0,31,0` with `-o seq.png` → `seq-0.png`, `seq-31.png`, `seq-0b.png`). Prints one BATCH line per frame. The `-o` file itself is not written. Every level is checked first; an invalid one gives exit 3 before anything is drawn |
| `SV_DEBUG_SHUTDOWN=1` | The controller destructors print `shutdown: ~UFSController`, `shutdown: ~EAGLELAM_Controller`, `shutdown: ~EagleGlobalController` (and an EAGLE equivalent) to stderr, in batch mode and on GUI Quit. Used to check that a clean shutdown happens |
