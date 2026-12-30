# StarViewer development harness

Four Claude Code subagents work in a loop:

```
 goal ──► sv-planner ──plan──► sv-generator ──code──► sv-evaluator ──PASS──► sv-documenter
              ▲                                            │
              └──────────── FAIL report (max 3 loops) ◄────┘
```

| Role | Agent | Writes | Never touches |
|------|-------|--------|---------------|
| Planner | `.claude/agents/sv-planner.md` | `harness/plans/` | source |
| Generator | `.claude/agents/sv-generator.md` | `src/`, `yamlfiles/`, `harness/container/`, CMake | reports |
| Evaluator | `.claude/agents/sv-evaluator.md` | `harness/reports/`, `harness/out/`, `harness/eval/` | source |
| Documenter | `.claude/agents/sv-documenter.md` | `README.md`, `doc/`, `CHANGELOG.md` | source |

## Usage (in Claude Code, from the repo root)
```
/sv-harness review                                   # code review + upgrade plan only
/sv-harness add MPAS unstructured-mesh support
/sv-harness upgrade QGLWidget to QOpenGLWidget
/sv-harness add -batch -o out.png headless export auto
```
You can also call a single agent, for example "use sv-evaluator to evaluate the current build".

## Directory layout
```
harness/
  container/   Dockerfile.sif (rebuild of the .sif), Dockerfile.sif-test (adds test tools), sif2docker.sh
               (exact .sif to Docker), check-sif-parity.sh, sif-packages.txt, starviewer.def + Dockerfile (dev superset)
  scripts/     sv-container.sh (runtime-agnostic: info|build|shell|exec|testdata|smoke|stats)
               make_test_data.py, smoke_test.sh
  compare/     field_stats.py (independent min/max/mean to check against StarViewer),
               lsan.supp (LeakSanitizer suppressions for ASan GUI runs, see doc/developer-guide.md)
  eval/        feature-matrix.md (StarViewer vs ParaView vs VAPOR vs NCL/Python)
  plans/       Planner output
  reports/     Evaluator output
  out/         build logs, screenshots (git-ignored)
  testdata/    generated synthetic NetCDF (git-ignored): ufs_synth.nc + YAML, eagle_lam_synth.nc,
               eagle_global_synth.nc (make_test_data.py --eagle / --no-eagle writes only one kind)
```

## Container runtimes
`sv-container.sh` picks `apptainer`, then `singularity`, then `docker`, then `podman` (override with `SV_RUNTIME=`).
- Apptainer: `SV_SIF` (default `./starviewer.sif`, or `harness/container/starviewer-dev.sif` when built from the recipe).
- Docker: `SV_IMAGE` (default `starviewer:sif-test`).

### Docker images that match `starviewer.sif`
The `.sif` was built from a hand-edited sandbox (its embedded def is only `bootstrap: localimage`), so there are two Docker versions of it:

| Image | How | What it is |
|---|---|---|
| `starviewer:sif` | `harness/container/sif2docker.sh` (Linux/WSL: unsquashfs, then `docker import`) | **Exact** copy of the .sif root filesystem (Ubuntu 22.04.5, 618 packages) |
| `starviewer:sif-rebuild` | `docker build -f harness/container/Dockerfile.sif` | Rebuildable recipe with the same package set. `check-sif-parity.sh` compares it with `sif-packages.txt` |
| `starviewer:sif-test` | `docker build -f harness/container/Dockerfile.sif-test` (`--build-arg BASE=starviewer:sif-rebuild` also works) | One of the above plus Xvfb, mesa-utils, ImageMagick and python3-netCDF4 for the harness. **Default** |

```bash
# Windows: run in WSL (Ubuntu) with squashfs-tools installed
DOCKER="/mnt/c/Program Files/Docker/Docker/resources/bin/docker.exe" \
  harness/container/sif2docker.sh starviewer.sif starviewer:sif
docker build -t starviewer:sif-test    -f harness/container/Dockerfile.sif-test harness/container
docker build -t starviewer:sif-rebuild -f harness/container/Dockerfile.sif      harness/container
harness/container/check-sif-parity.sh starviewer:sif-rebuild

harness/scripts/sv-container.sh build      # compiles in starviewer:sif-test
harness/scripts/sv-container.sh testdata
harness/scripts/sv-container.sh smoke      # → harness/out/smoke/starviewer.png
```

`smoke` uses batch mode (`-batch -o`) whenever `starviewer -help` lists `-batch`, which it now does; the log
`harness/out/smoke/starviewer.log` then holds the `BATCH ...` line. For manual batch checks:

```bash
B='mkdir -p harness/out/batch; LIBGL_ALWAYS_SOFTWARE=1 QT_X11_NO_MITSHM=1 xvfb-run -a -s "-screen 0 1600x1000x24" build/main/starviewer -yaml harness/testdata/ufs-synth-config.yaml'
harness/scripts/sv-container.sh exec "$B -batch -var tmp -level 0 -o harness/out/batch/tmp-0.png"
```

`xvfb-run` merges stderr into stdout, so filter with `grep '^BATCH '` or start Xvfb yourself to keep them apart.
There is no `ncdump` in the image: use `sv-container.sh stats <nc> <var> [lev]` for independent numbers. ASan batch
runs and the debug-only `SV_DEBUG_LEVEL_SEQUENCE` / `SV_DEBUG_SHUTDOWN` variables are described in
[`doc/developer-guide.md`](../doc/developer-guide.md#asan-batch-runs) and [`doc/user-guide.md`](../doc/user-guide.md).

### Other images
```bash
apptainer build --fakeroot harness/container/starviewer-dev.sif harness/container/starviewer.def
docker build -t starviewer:dev       -f harness/container/Dockerfile      .   # superset of the .sif and dev tools
```
On Windows/macOS, use Docker Desktop or WSL2. Apptainer needs Linux (WSL2 works).
