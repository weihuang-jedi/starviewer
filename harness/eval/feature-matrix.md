# Feature matrix: StarViewer vs ParaView vs VAPOR vs NCL/Python

Maintained by `sv-evaluator`. The ideas that came out of it are in `doc/comparison.md`. Legend: ✅ verified in a harness run · ◐ present in code, not yet verified · ❌ missing · N/A.
The StarViewer column starts at ◐ (from source modules) and becomes ✅ only with evidence in `harness/reports/`.

| Capability | StarViewer | ParaView 5.12 | VAPOR 3.x | Python (xarray+cartopy) / NCL | Evidence |
|---|---|---|---|---|---|
| UFS/FV3 Gaussian history NetCDF | ✅ `ncreader/` | ◐ via CF reader if CF-compliant | ◐ CF reader | ✅ | smoke 2026-12-08: synthetic UFS, values match netCDF4 |
| UFS increments | ◐ `ufsincr/` | ❌ (custom) | ❌ | ✅ | |
| EAGLE global / LAM | ◐ `eagle*/` (LAM synthetic smoke verified, global not yet) | ◐ | ◐ | ✅ | 2026-12-09 eval: synthetic LAM t2m min/max match netCDF4, ASan start-up clean; LAM view shows no globe/coastline (open item N2) |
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
| Vertical level selection | ◐ `leveler/` | ✅ slice | ✅ | ✅ | |
| Point picking / data table | ◐ `picking/`, `spreadsheet/` | ✅ | ◐ | ◐ | |
| Time animation / movie | ◐ `createmovie.csh` | ✅ | ✅ | ◐ | |
| Batch / scripted image export | ❌ (planned `-batch -o`) | ✅ pvpython | ✅ Python API | ✅ | |
| Headless (Xvfb/llvmpipe/EGL) | ✅ Xvfb + llvmpipe (no EGL) | ✅ OSMesa/EGL | ◐ | ✅ | smoke 2026-12-08, Mesa 23.2.1 GL 4.5 |
| GPU in Apptainer (`--nv`/`--rocm`) | ◐ `nv4ufs2` | ✅ | ✅ | N/A | CPU path ✅ in Docker copy of .sif (starviewer:sif) |
| Parallel / large data | ◐ OpenMP | ✅ MPI client-server | ◐ | ◐ dask | |
| Config-driven runs (YAML) | ◐ | ◐ state files | ◐ session files | ✅ | |
