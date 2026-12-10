# StarViewer in Docker (and on WSL)

The top-level `Dockerfile` builds a self-contained StarViewer image: it compiles `src/` in a
build stage and ships only the binary, the colormaps, the map data (`data/`), the example
YAMLs and the synthetic-data generator in an Ubuntu 22.04 runtime image (about 1.4 GB, most of
it GSHHG coastline data and Qt/GDAL libraries).

It is separate from the images in `harness/container/`, which contain no StarViewer and expect
the source tree to be bind-mounted for development.

| Inside the image | Path |
|---|---|
| binary | `/opt/starviewer/bin/starviewer` (on `PATH`) |
| `STARVIEWERHOME`, working directory | `/opt/starviewer` (colormaps, data, yamlfiles) |
| your files | mount them, e.g. `-v "$PWD:/work"` |

> Verified on Windows 11 with WSL 2 (Ubuntu) and Docker Desktop 29.10 (WSL integration on),
> rendering with Mesa llvmpipe. Native Linux Docker should behave the same but was not tested.

## 1. One-time setup on WSL

1. **Docker.** Either install Docker Desktop for Windows and turn on
   *Settings → Resources → WSL integration → Ubuntu*, or install Docker Engine inside the
   distro. Check from the WSL shell: `docker version`.
2. **Source with Git LFS data.** The coastline shapefiles are stored in Git LFS. Without them
   the build stops with `data/ contains Git LFS pointers`.
   ```bash
   sudo apt install git-lfs && git lfs install
   git clone https://github.com/weihuang-jedi/starviewer.git ~/starviewer
   cd ~/starviewer && git lfs pull
   ```
   Cloning into the Linux filesystem (`~/...`) makes the build much faster than building from
   `/mnt/c/...`. An existing Windows checkout works too: `cd /mnt/c/Users/<you>/.../starviewer`.

## 2. Build

```bash
cd ~/starviewer
docker build -t starviewer .
# options: --build-arg JOBS=8 (parallel compile), --build-arg BUILD_TYPE=Debug
```

The first build downloads Ubuntu packages and compiles StarViewer (a few minutes). The build
fails on purpose if `data/` holds LFS pointer files or if the binary has a missing library.

## 3. Try it: the built-in demo

```bash
mkdir -p ~/svwork && cd ~/svwork
docker run --rm --user $(id -u):$(id -g) -v "$PWD:/work" starviewer demo
```

This writes a synthetic UFS-like file plus YAML to `~/svwork/starviewer-demo/` and renders
`ufs-tmp-level31.png` there. stdout gets the one-line summary:

```
BATCH model=ufs var=tmp level=31 time=0 min=258.449982 max=298.427124 mean=278.451861 ... out=/work/starviewer-demo/ufs-tmp-level31.png
```

Open the PNG from Windows at `\\wsl$\Ubuntu\home\<you>\svwork\starviewer-demo\`, or with
`explorer.exe .` from the WSL shell.

`--user $(id -u):$(id -g)` makes the output files belong to you instead of root.

## 4. Batch export of your own data

Mount the directory that holds your data and your YAML. Paths in the YAML:

- **map files** (`earth`, `coastline`, `windvector`) stay **relative** — they resolve against
  `/opt/starviewer` inside the image;
- **your data** uses the **container path**, e.g. `/work/...`.

```yaml
# ~/svwork/my.yaml
application:
  name: StarViewer
  model: ufs
  version: 0.0.1
earth:
  name: data/earth.bmp
coastline:
  name: data/gshhg-shp-2.3.7/GSHHS_shp/c/GSHHS_c_L1.shp
  resolution: c
windvector:
  path: colormaps/   # must have slash at the end.
  name: vector
input:
  data:
    - /work/mydata/atmf000.nc
```

Keep the full `application:` block (`name`, `model`, `version`); leaving keys out gives
`config error: bad conversion` (exit 3).

```bash
cd ~/svwork
docker run --rm --user $(id -u):$(id -g) -v "$PWD:/work" starviewer \
    -yaml /work/my.yaml -batch -var tmp2m -colormap BlWhRe -width 800 -height 600 \
    -o /work/out/tmp2m.png
```

Data elsewhere (another disk, Windows drive) can be mounted separately, read-only:

```bash
docker run --rm --user $(id -u):$(id -g) -v "$PWD:/work" -v /mnt/d/ufs:/data:ro starviewer \
    -yaml /work/my.yaml -batch -o /work/out.png        # with input.data: [/data/atmf000.nc]
```

All batch options (`-var`, `-level`, `-time`, `-colormap`, `-width`, `-height`, `-timeout`,
the YAML `batch:` section) and exit codes are in [user-guide.md](user-guide.md). The
container's exit status is StarViewer's, so scripts can test it:

```bash
docker run ... -batch -o /work/out.png > batch.txt || echo "failed with $?"
grep '^BATCH ' batch.txt
```

In batch mode without a `DISPLAY`, the image starts its own Xvfb, so stdout holds only the
`BATCH` line and messages go to stderr. Set `SV_XVFB_SCREEN` (default `1600x1000x24`) to change
the virtual screen.

## 5. Interactive GUI through WSLg

WSL 2 on Windows 11 has a built-in X server (WSLg). Pass its socket and `DISPLAY`:

```bash
cd ~/svwork
docker run --rm --user $(id -u):$(id -g) \
    -e DISPLAY -v /mnt/wslg/.X11-unix:/tmp/.X11-unix \
    -v "$PWD:/work" starviewer -yaml /work/my.yaml
```

The StarViewer window appears on the Windows desktop. Quit with File → Quit (Ctrl+Q) or
Ctrl+C in the terminal.

**No data at hand?** The `mpidemo` model draws a built-in scene and ignores `input.data`, so the
YAML shipped in the image is enough (no `/work` mount needed):

```bash
docker run --rm --user $(id -u):$(id -g) \
    -e DISPLAY -v /mnt/wslg/.X11-unix:/tmp/.X11-unix \
    starviewer -yaml yamlfiles/mpidemo-config.yaml
```

Pick `MPI` (or `Dummy`) in the 3-D variable list to draw it. `mpidemo` is GUI-only: in batch mode
it renders an almost empty frame and exits with code 4.

- Mount `/mnt/wslg/.X11-unix`, not `/tmp/.X11-unix`: on some WSL setups the latter is empty
  and the window cannot connect.
- Rendering uses Mesa llvmpipe (CPU), which is fine for these grid sizes. GPU passthrough is
  not set up.
- On native Linux use `-e DISPLAY -v /tmp/.X11-unix:/tmp/.X11-unix` and run
  `xhost +local:` once if the connection is refused.

## 6. Other commands

```bash
docker run --rm starviewer -help                          # usage, no display needed
docker run --rm -v "$PWD:/work" starviewer testdata /work/td            # UFS + EAGLE synthetic files + YAMLs
docker run --rm -v "$PWD:/work" starviewer testdata /work/td --no-eagle # UFS only
docker run --rm -it starviewer bash                       # shell in the image
```

The YAMLs written by `demo`/`testdata` reference the data by its container path, so use them
with the same mount (`-v "$PWD:/work"`).

## Troubleshooting

| Symptom | Fix |
|---|---|
| `no directory is mounted at /work` (exit 2) | mount with `-v "$PWD:/work"` (container side must be `/work`), or pass a folder: `demo /your/mount/out` |
| `... is not writable by user` (exit 2) | add `--user $(id -u):$(id -g)` |
| build: `data/ contains Git LFS pointers` | `git lfs install && git lfs pull`, then build again |
| `config error: bad conversion` (exit 3) | YAML misses `application.name`/`version`, or a value has the wrong type |
| `No such file or directory`, exit 255 | the file in `input.data` is not visible in the container: use the container path (`/work/...`) and check the `-v` mount |
| output files owned by root | add `--user $(id -u):$(id -g)` |
| GUI: `could not connect to display` | WSLg off or not Windows 11; check `ls /mnt/wslg/.X11-unix` shows `X0` |
| very slow build from `/mnt/c` | clone into `~/` inside WSL |
