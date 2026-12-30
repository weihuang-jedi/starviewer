# Feature matrix: StarViewer vs ParaView vs VAPOR vs NCL/Python

Maintained by `sv-evaluator`. The ideas that came out of it are in `doc/comparison.md`. Legend: ✅ verified in a harness run · ◐ present in code, not yet verified · ❌ missing · N/A.
The StarViewer column starts at ◐ (from source modules) and becomes ✅ only with evidence in `harness/reports/`.

| Capability | StarViewer | ParaView 5.12 | VAPOR 3.x | Python (xarray+cartopy) / NCL | Evidence |
|---|---|---|---|---|---|
| UFS/FV3 Gaussian history NetCDF | ✅ `ncreader/` | ◐ via CF reader if CF-compliant | ◐ CF reader | ✅ | smoke 2026-12-08: synthetic UFS, values match netCDF4 |
| UFS increments | ◐ `ufsincr/` | ❌ (custom) | ❌ | ✅ | |
| EAGLE global / LAM | ✅ global (synthetic: GUI + batch); LAM data path ✅, LAM view ◐ (N2) | ◐ | ◐ | ✅ | 2026-12-09 batch eval: global t2m 249.920654/304 and LAM t2m 279.210541/298.975281 in the BATCH line match netCDF4; ASan batch + GUI start/quit clean; LAM still a small strip, no globe/coastlines (N2) |
| FV3 cubed-sphere native tiles | ❌ | ◐ (plugins) | ❌ | ◐ (uxarray) | |
| MPAS unstructured (Voronoi) | ❌ (`MPAS` enum only) | ✅ MPAS reader | ✅ MPAS | ◐ uxarray | |
| WRF | ❌ (old `scripts/nv4wrf`) | ◐ | ✅ | ✅ | |
| GRIB2 | ❌ | ◐ (plugin) | ❌ | ✅ cfgrib | |
| 2-D color fill / contours | ◐ `contour/` | ✅ | ✅ | ✅ | |
| Isosurface | ◐ `marchingCube/`, `marchTetrahedron/` | ✅ | ✅ | ❌ | |
| Volume rendering | ◐ ("Volume" option in the UI) | ✅ | ✅ | ❌ | |
| Wind vectors / barbs | ◐ `windvector/` | ✅ glyphs | ✅ barbs | ✅ | |
| Streamlines / LIC | ◐ `lic/`, `streamline/` | ✅ | ✅ flow | ◐ | |
| Trajectories | ◐ `trajectory/` | ✅ particle tracer | ✅ | ◐ | |
| Coastlines / state boundaries | ✅ GSHHG coastlines (state boundaries ◐) | ❌ (manual) | ✅ | ✅ | smoke 2026-12-08 screenshot |
| Topography / earth texture | ◐ `topography/`, earth.bmp | ◐ | ✅ | ◐ | |
| Vertical level selection | ✅ UFS: `-level k` (NetCDF index) and GUI Z slider | ✅ slice | ✅ | ✅ | 2026-12-09 batch eval: tmp levels 0/3/10/15/31 match netCDF4; GUI Z=31 draws file level 0 like `-level 0` |
| Point picking / data table | ◐ `picking/`, `spreadsheet/` | ✅ | ◐ | ◐ | |
| Time animation / movie | ◐ `createmovie.csh` | ✅ | ✅ | ◐ | |
| Batch / scripted image export | ✅ `-batch -o` (UFS: var/level/time (single-time data only)/colormap/view + slice stats; EAGLE global: generic path; EAGLE-LAM image wrong, N2). Needs an X server (Xvfb); no EGL | ✅ pvpython | ✅ Python API | ✅ | 2026-12-09 batch eval (`harness/reports/20261209-batch-export-eval.md`): 14 stat rows match netCDF4, PNGs deterministic (AE 0), ASan clean |
| Headless (Xvfb/llvmpipe/EGL) | ✅ Xvfb + llvmpipe (no EGL) | ✅ OSMesa/EGL | ◐ | ✅ | smoke 2026-12-08, Mesa 23.2.1 GL 4.5 |
| GPU in Apptainer (`--nv`/`--rocm`) | ◐ `nv4ufs2` | ✅ | ✅ | N/A | CPU path ✅ in Docker copy of .sif (starviewer:sif) |
| Parallel / large data | ◐ OpenMP | ✅ MPI client-server | ◐ | ◐ dask | |
| Config-driven runs (YAML) | ✅ `batch:` section (output/var/level/time/size/colormap/view); CLI overrides | ◐ state files | ◐ session files | ✅ | 2026-12-09 batch eval A4.1–A4.5 |
