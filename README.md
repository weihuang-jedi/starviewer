# StarViewer

StarViewer (formerly NV/NGQ) is a Qt5 + OpenGL viewer for NOAA/NCAR model output: UFS history files, UFS
increments, EAGLE global and LAM output, and an MPI demo. You start it with one YAML file that names the model and
the data. It runs on HPC systems inside an Apptainer/Singularity container.

![StarViewer showing pressfc from the synthetic UFS test file](doc/images/starviewer-ufs-synth.png)

*`pressfc` from the synthetic UFS test file, rendered headless (Xvfb + Mesa llvmpipe) in the harness.*

## Quick start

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
`mpidemo`. Examples are in `yamlfiles/`. They still contain site-specific data paths, so edit them for your system.

## Documentation

- [Developer guide](doc/developer-guide.md): source layout, build, unit tests and sanitizers
  (`SV_SANITIZE`, `SV_BUILD_TESTS`, `ctest`), synthetic test data.
- [Comparison with ParaView and VAPOR](doc/comparison.md)
- [Changelog](CHANGELOG.md), including known issues
- Legacy HTML user guide: [`doc/index.html`](doc/index.html), [`doc/userGuide/`](doc/userGuide/)
- Development harness (plan, generate, evaluate, document): [`harness/README.md`](harness/README.md)

## Limitations

- GUI only. There is no batch/headless image-export mode yet; the harness takes screenshots of the window under Xvfb.
- See "Known issues" in the [changelog](CHANGELOG.md).
