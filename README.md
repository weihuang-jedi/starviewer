# StarViewer

StarViewer (formerly NV/NGQ) is a Qt5 + OpenGL viewer for NOAA/NCAR model output: UFS history files, UFS
increments, EAGLE global and LAM output, and an MPI demo. You start it with one YAML file that names the model and
the data. It runs on HPC systems inside an Apptainer/Singularity container.

![StarViewer showing pressfc from the synthetic UFS test file](doc/images/starviewer-ufs-synth.png)

*`pressfc` from the synthetic UFS test file, rendered headless (Xvfb + Mesa llvmpipe) in the harness.*

## Quick start with Docker (Linux or WSL)

A self-contained image (StarViewer built in, map data included) comes from the top-level `Dockerfile`:

```bash
docker build -t starviewer .
docker run --rm --user $(id -u):$(id -g) -v "$PWD:/work" starviewer demo     # -> ./starviewer-demo/*.png
docker run --rm --user $(id -u):$(id -g) -v "$PWD:/work" starviewer \
    -yaml /work/my.yaml -batch -var tmp2m -o /work/out.png                    # your own data
```

The GUI also works on WSLg. See [doc/docker.md](doc/docker.md) for WSL setup, YAML paths and the GUI command.

## Quick start for development

All commands run from the repository root and use the container wrapper, which selects Apptainer, Singularity,
Docker or Podman (override with `SV_RUNTIME=`). See [`harness/README.md`](harness/README.md) for how to get or
build the images.

```bash
SV=harness/scripts/sv-container.sh
$SV build                                   # -> build/main/starviewer
$SV testdata                                # synthetic NetCDF + YAML in harness/testdata/
$SV smoke                                   # headless run + screenshot -> harness/out/smoke/starviewer.png
```

To run interactively with your own config (an X display is required):

```bash
build/main/starviewer -yaml <config.yaml>
```

The model is chosen by `application.model` in the YAML: `ufs`, `ufsincr`, `eagle`, `eagleglobal`, `eaglelam` or
`mpidemo`. Examples are in `yamlfiles/`. Most still contain site-specific data paths, so edit them for your system.
Paths in a YAML file are resolved against the current directory, not against the YAML file. Quit the GUI with
**File → Quit** (Ctrl+Q).

### Headless batch export

Render one image without interaction and get the slice statistics on stdout. Batch mode still needs an X server, so
use Xvfb:

```bash
$SV exec 'mkdir -p harness/out/batch; LIBGL_ALWAYS_SOFTWARE=1 QT_X11_NO_MITSHM=1 \
  xvfb-run -a -s "-screen 0 1600x1000x24" build/main/starviewer \
  -yaml harness/testdata/ufs-synth-config.yaml -batch -var tmp -level 31 -o harness/out/batch/tmp-31.png'
# BATCH model=ufs var=tmp level=31 time=0 min=258.449982 max=298.427124 mean=278.451861 ...
```

`starviewer -help` lists all options (`-batch`, `-o`, `-var`, `-level`, `-time`, `-width`, `-height`,
`-colormap`, `-timeout`). The settings can also go in a `batch:` section of the YAML file; see
[`yamlfiles/ufs-batch-example.yaml`](yamlfiles/ufs-batch-example.yaml). Options, exit codes and caveats are in the
[user guide](doc/user-guide.md#batch-headless-export). Batch mode is verified for UFS and EAGLE global. The
EAGLE-LAM image is still wrong (known issue N2).

## Documentation

- [User guide](doc/user-guide.md): starting and quitting the GUI, and batch export (options, exit codes, the
  `BATCH` line, the YAML `batch:` section, Xvfb).
- [Docker and WSL](doc/docker.md): build the self-contained image, batch export and the GUI through WSLg.
- [Developer guide](doc/developer-guide.md): source layout, build, unit tests and sanitizers
  (`SV_SANITIZE`, `SV_BUILD_TESTS`, `ctest`), synthetic test data.
- [Comparison with ParaView and VAPOR](doc/comparison.md)
- [Changelog](CHANGELOG.md), including known issues
- Legacy HTML user guide: [`doc/index.html`](doc/index.html), [`doc/userGuide/`](doc/userGuide/)
- Development harness (plan, generate, evaluate, document): [`harness/README.md`](harness/README.md)

## Limitations

- Batch export needs an X server (Xvfb on headless nodes). There is no EGL/off-screen rendering yet.
- Batch mode is verified for `ufs` and `eagleglobal` only. `eaglelam` gives correct numbers but a wrong image (N2).
  `eagle`, `ufsincr` and `mpidemo` have not been tested in batch mode.
- Only single-time files have been tested. Time stepping (`-time` > 0, the GUI time slider) is not verified.
- Verified with Docker (`starviewer:sif-test`). The same commands under Apptainer/Singularity have not been verified.
- See "Known issues" in the [changelog](CHANGELOG.md).
