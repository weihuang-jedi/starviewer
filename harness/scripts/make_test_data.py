#!/usr/bin/env python3
"""Generate a small synthetic UFS-like (FV3 Gaussian-grid history) NetCDF file plus a YAML
config, so the harness can run without access to HPC data.

Layout follows what src/ncreader/ncreader.cpp reads: dims grid_xt, grid_yt, pfull, phalf,
time, nchars; vars grid_xt, grid_yt, lon(grid_yt,grid_xt), lat(...), time, time_iso,
pfull, phalf, plus 2-D (pressfc, tmp2m) and 3-D (tmp, ugrd, vgrd, spfh) fields.
Fields are analytic, so the Evaluator knows the exact min/max/mean.
"""
import argparse
import os

import numpy as np
from netCDF4 import Dataset


def make(path, nlon=192, nlat=96, nlev=32):
    lon = np.linspace(0, 360, nlon, endpoint=False)
    lat = np.linspace(89.0, -89.0, nlat)            # north -> south like UFS
    phalf = np.linspace(0.2, 1000.0, nlev + 1).astype("f4")
    pfull = (0.5 * (phalf[:-1] + phalf[1:])).astype("f4")
    LON, LAT = np.meshgrid(lon, lat)
    rlat, rlon = np.deg2rad(LAT), np.deg2rad(LON)

    with Dataset(path, "w") as ds:
        ds.title = "starviewer harness synthetic UFS-like data"
        # Hybrid sigma-pressure coefficients (global attrs, length nlev+1), required by ncReader
        ds.ak = (phalf * 100.0 * (1.0 - phalf / 1000.0)).astype("f4")   # Pa
        ds.bk = (phalf / 1000.0).astype("f4")
        ds.ncnsto = np.int32(9)
        ds.hydrostatic = "non-hydrostatic"
        ds.grid = "gaussian"
        ds.grid_index = np.int32(384)
        for name, n in (("grid_xt", nlon), ("grid_yt", nlat), ("pfull", nlev),
                        ("phalf", nlev + 1), ("time", None), ("nchars", 20)):
            ds.createDimension(name, n)
        v = ds.createVariable("grid_xt", "f8", ("grid_xt",)); v[:] = lon; v.units = "degrees_E"
        v = ds.createVariable("grid_yt", "f8", ("grid_yt",)); v[:] = lat; v.units = "degrees_N"
        v = ds.createVariable("lon", "f8", ("grid_yt", "grid_xt")); v[:] = LON; v.units = "degrees_E"
        v = ds.createVariable("lat", "f8", ("grid_yt", "grid_xt")); v[:] = LAT; v.units = "degrees_N"
        v = ds.createVariable("pfull", "f4", ("pfull",)); v[:] = pfull; v.units = "mb"
        v = ds.createVariable("phalf", "f4", ("phalf",)); v[:] = phalf; v.units = "mb"
        v = ds.createVariable("time", "f8", ("time",)); v[:] = [6.0]
        v.units = "hours since 2025-01-01 00:00:00"
        v = ds.createVariable("time_iso", "S1", ("time", "nchars"))
        v[0, :] = np.array(list("2025-01-01T06:00:00Z"), dtype="S1")

        def f2(name, data, units):
            var = ds.createVariable(name, "f4", ("time", "grid_yt", "grid_xt"))
            var[0] = data; var.units = units

        def f3(name, func, units):
            var = ds.createVariable(name, "f4", ("time", "pfull", "grid_yt", "grid_xt"))
            for k, p in enumerate(pfull):
                var[0, k] = func(p)
            var.units = units

        f2("pressfc", 101325.0 - 2000.0 * np.sin(rlat) ** 2 + 800.0 * np.cos(3 * rlon) * np.cos(rlat), "Pa")
        f2("tmp2m", 300.0 - 50.0 * np.sin(rlat) ** 2, "K")
        # hgtsfc is the default variable in src/ufs/ufs_controller.cpp
        f2("hgtsfc", np.clip(3000.0 * np.sin(2 * rlon) * np.cos(2 * rlat), 0.0, None), "gpm")
        f3("tmp", lambda p: 200.0 + 0.1 * p - 40.0 * np.sin(rlat) ** 2, "K")
        f3("ugrd", lambda p: 30.0 * np.cos(rlat) * (1.0 - p / 1100.0), "m/s")
        f3("vgrd", lambda p: 5.0 * np.sin(2 * rlon) * np.cos(rlat), "m/s")
        f3("spfh", lambda p: 0.02 * (p / 1000.0) * np.cos(rlat) ** 2, "kg/kg")
        f3("dpres", lambda p: np.full_like(rlat, 1000.0 / nlev * 100.0), "Pa")
        f3("delz", lambda p: -np.full_like(rlat, 500.0), "m")


def write_yaml(path, root, ncfile):
    with open(path, "w") as f:
        f.write(f"""application:
  name: StarViewer
  model: ufs
  version: 0.0.1

earth:
  name: {root}/data/earth.bmp

coastline:
  name: {root}/data/gshhg-shp-2.3.7/GSHHS_shp/c/GSHHS_c_L1.shp
  resolution: c

windvector:
  path: {root}/colormaps/   # must have slash at the end.
  name: vector

input:
  data:
    - {ncfile}
""")


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", required=True, help="repo path as seen inside the container")
    ap.add_argument("--out", default="harness/testdata")
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    nc = os.path.join(a.out, "ufs_synth.nc")
    make(nc)
    write_yaml(os.path.join(a.out, "ufs-synth-config.yaml"), a.root, os.path.join(a.root, nc))
    print("wrote", nc, "and", os.path.join(a.out, "ufs-synth-config.yaml"))
