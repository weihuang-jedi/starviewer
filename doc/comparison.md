# StarViewer vs ParaView vs VAPOR: rough comparison and ideas

A qualitative comparison meant to produce ideas, not a benchmark. The three tools draw differently, so
we don't compare images pixel for pixel. StarViewer (SV) features come from its menus and source modules.
"Verified" means a harness run showed it working (see `harness/eval/feature-matrix.md`).

## What each tool is for

| | StarViewer | ParaView (Kitware) | VAPOR (NCAR) |
|---|---|---|---|
| Purpose | Quick-look viewer for NOAA model output (UFS, UFS increments, EAGLE) | General-purpose scientific visualization (CFD, FEM, anything VTK reads) | Earth-science 3-D visualization (atmosphere, ocean, solar) |
| How you start it | `starviewer -yaml config.yaml`: one command, model-aware | Open file → pick reader → build a pipeline of filters | Import dataset (WRF, MPAS, CF NetCDF) → add renderers |
| Learning curve | Low | High | Medium |
| Size | ~1 MB binary in a ~550 MB container | ~1–2 GB install | ~1 GB install |
| Scripting | Command-line batch export (`-batch -o`, YAML `batch:`), no Python API | Full Python (`pvpython`), state files | Python API, session files |
| Big data | OpenMP on one node | MPI client–server, parallel rendering | Wavelet multi-resolution (fast on huge grids) |

## Feature comparison (rough)

| Capability | SV | ParaView | VAPOR | Notes for SV |
|---|---|---|---|---|
| Reads UFS history files directly | ✅ verified | ◐ (CF-ish, often needs tweaks) | ◐ (CF reader) | **SV's main advantage**: no conversion step |
| UFS increments (DA) | ◐ `ufsincr` | ❌ | ❌ | Unusual. Useful for JEDI/DA work |
| EAGLE global / LAM | ✅ global; LAM ◐ (data correct, view broken: N2) | ◐ | ◐ | |
| MPAS / unstructured meshes | ❌ (enum only) | ✅ | ✅ | Gap |
| FV3 native cubed-sphere tiles | ❌ | ◐ | ❌ | Gap. Increasingly important |
| Globe view with coastlines | ✅ verified | ❌ (manual) | ✅ | |
| State boundaries | ◐ | ❌ | ◐ | |
| Map projections (Lambert, polar, cylindrical) | ◐ globe + "Flat" | ❌ | ✅ (PROJ) | GDAL already brings in PROJ |
| 2-D color fill / contours | ◐ | ✅ | ✅ | |
| Isosurfaces | ◐ marching cubes / tetrahedra | ✅ | ✅ | |
| Volume rendering | ◐ ("Volume" option in the UI) | ✅ | ✅ (VAPOR's strongest feature) | |
| Wind vectors | ◐ | ✅ glyphs | ✅ barbs | |
| LIC / streamlines | ◐ 2-D and 3-D LIC | ✅ | ✅ flow | LIC is rare. SV and ParaView have it |
| Trajectories | ◐ | ✅ particle tracer | ✅ | |
| Cross-sections / clipping / subset | ◐ Clip, Subset, Cross-Sections | ✅ | ✅ | |
| Pick a point / data table | ◐ Inspector, DataView | ✅ spreadsheet, plot over line | ◐ | |
| Line plots (profile, time series) | ❌ | ✅ | ✅ (plot utility) | Gap |
| Color bar, log scale, custom min/max | ◐ (log scale is on the todolist) | ✅ | ✅ | |
| Colormaps | ✅ 21 NCL-style `.rgb` | ✅ many plus editor | ✅ | |
| Time animation and movie export | ◐ Animation, SaveJPG4movie + script | ✅ | ✅ | |
| Save/restore session | ❌ (todolist #1) | ✅ `.pvsm` | ✅ session file | Gap |
| Batch image export (no GUI) | ✅ verified (UFS, EAGLE global), still needs an X server (Xvfb) | ✅ | ✅ | Was the biggest gap. Done 2026-12-09 for UFS; no EGL yet (idea 9) |
| Headless rendering | ✅ verified via Xvfb + llvmpipe | ✅ EGL/OSMesa (no X needed) | ◐ | |
| Runs in a container on HPC | ✅ verified (Docker copy of the .sif) | ✅ | ◐ | |
| Derived fields (wind speed, A−B difference) | ❌ | ✅ Calculator | ✅ Python variables | Gap. Very useful for DA |

## Ideas for StarViewer, roughly by value per effort

1. **Batch mode: `starviewer -yaml cfg.yaml -batch -o out.png`** (ParaView `pvpython`, VAPOR Python).
   Render one frame from YAML (variable, level, time, colormap, view, layers) and exit. This makes SV usable inside workflows (for example daily UFS/JEDI plots) and makes the harness checks deterministic. *Medium effort; highest value.*
   **Status: done (2026-12-09)** for UFS (variable, level, time, colormap, size, view toggles flat/colorbar/background) and EAGLE global, with the YAML `batch:` section; see [`user-guide.md`](user-guide.md#batch-headless-export). Layers (wind vectors, contours, ...) and the camera are not yet selectable in batch mode. EAGLE-LAM output is wrong (N2).
2. **Save and restore the view as YAML** (ParaView state files, VAPOR sessions; it's also todolist #1).
   "Save view" writes the current variable, level, camera and layers back into the YAML that batch mode reads. Ideas 1 and 2 together give "tune it in the GUI, reproduce it in batch". The `batch:` section (`output`, `var`, `level`, `time`, `width`, `height`, `colormap`, `view: {flat, colorbar, background}`) is the schema to extend.
3. **Difference and derived fields** (ParaView Calculator).
   `A − B` between two files or times (forecast minus analysis, experiment minus control), wind speed, and possibly vorticity. A natural fit for DA work next to `ufsincr`. *Low–medium effort.*
4. **Proper color bar**: units, tick labels, log or symmetric (diverging) scaling for increments (todolist #3), and user min/max saved in the view.
5. **Line plots from a picked point**: a vertical profile and a time series in a dock widget (ParaView "plot over line", VAPOR plot utility). The Inspector already picks points, so this mostly adds a plot panel.
6. **Map projections through PROJ** (VAPOR): cylindrical, Lambert conformal (for EAGLE LAM) and polar stereographic, beside the globe. GDAL already links PROJ.
7. **More grids**: a generic CF lat-lon reader first (it covers GFS/GEFS post-processed output, ERA5 and many others with one reader), then FV3 native cubed-sphere tiles, then MPAS (ParaView and VAPOR both read MPAS).
8. **Better errors**: a missing variable or attribute should give a clear message and fallback, not `exit(-1)`. The harness hit this twice (`ak`/`bk` attributes, default variable `hgtsfc`). See `src/ncreader/ncreader.cpp:150`.
9. **Modern OpenGL** (`QOpenGLWidget` + shaders): needed for EGL off-screen rendering without Xvfb, and for GPUs through `--nv` / `--rocm`. A larger refactor, so do it after ideas 1–3.
10. **Level / time sweeps in batch** (ParaView "Save Animation", VAPOR keyframes): promote the debug-only `SV_DEBUG_LEVEL_SEQUENCE` path to public `-levels a,b,c` / `-times` options that write `<stem>-<k>.png` from one process (one data load, one GL context). The code path already exists and is tested (batch eval 2026-12-09); multi-time synthetic test data is needed first. *Low effort.*

What *not* to chase: ParaView-style general pipelines, MPI client–server, or VAPOR's wavelet data format.
SV's niche is opening a UFS/JEDI/EAGLE file in one command on an HPC node and looking at it right away. The ideas above make that niche stronger.
