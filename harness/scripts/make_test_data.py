#!/usr/bin/env python3
"""Generate a small synthetic UFS-like (FV3 Gaussian-grid history) NetCDF file plus a YAML
config, so the harness can run without access to HPC data.

Layout follows what src/ncreader/ncreader.cpp reads: dims grid_xt, grid_yt, pfull, phalf,
time, nchars; vars grid_xt, grid_yt, lon(grid_yt,grid_xt), lat(...), time, time_iso,
pfull, phalf, plus 2-D (pressfc, tmp2m) and 3-D (tmp, ugrd, vgrd, spfh) fields.
Fields are analytic, so the Evaluator knows the exact min/max/mean.

It also writes two small EAGLE-like files (skip them with --no-eagle; --eagle writes only them):
  eagle_lam_synth.nc     what src/ncreader/eaglereader.cpp reads: dims x, y, time; vars
                         time(time) int64, x(x)/y(y) double [m], longitude/latitude(y,x) float,
                         CRS (int64 scalar, Lambert conformal attributes), t2m(time,y,x) float.
  eagle_global_synth.nc  what src/ncreader/eagleglobalreader.cpp reads: dims longitude, latitude,
                         time; vars time int64, longitude/latitude double, t2m(time,latitude,longitude).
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


# The YAML files use paths relative to the current directory (the repo root; /work/starviewer
# in the docker container), never /scratch* or /work*, so they work for every runtime.
YAML_NOTE = "# Relative paths are resolved against the current directory (run from the repo root),\n" \
            "# not against this file. Written by harness/scripts/make_test_data.py.\n"


def write_yaml(path, ncfile):
    with open(path, "w") as f:
        f.write(YAML_NOTE + f"""application:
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
    - {ncfile}
""")


def write_eagle_yaml(path, model, directory, ncname):
    """EAGLE LAM / global config, modelled on harness/out/20261209-review/eaglelam-synth-config.yaml."""
    with open(path, "w") as f:
        f.write(YAML_NOTE + f"""application:
  name: StarViewer
  model: {model}
  version: 0.0.1

earth:
  name: data/earth.bmp

coastline:
  name: data/gshhg-shp-2.3.7/GSHHS_shp
  resolution: c

input:
  directory: {directory}
  data:
    - {ncname}
""")


# Lambert conformal parameters of the real EAGLE LAM output (also the reader's fallbacks)
LCC_LAT0 = 38.5
LCC_LON0 = 262.5
LCC_STDPAR = (38.5, 38.5)
EARTH_R = 6371229.0


def lcc_inverse(x, y, lat0=LCC_LAT0, lon0=LCC_LON0, sp=LCC_STDPAR, r=EARTH_R):
    """Spherical Lambert conformal conic, (x, y) in metres -> (lon in [0,360), lat) in degrees."""
    p1, p2, p0 = np.deg2rad(sp[0]), np.deg2rad(sp[1]), np.deg2rad(lat0)
    if abs(p1 - p2) < 1e-12:
        n = np.sin(p1)
    else:
        n = (np.log(np.cos(p1) / np.cos(p2))
             / np.log(np.tan(np.pi / 4 + p2 / 2) / np.tan(np.pi / 4 + p1 / 2)))
    f = np.cos(p1) * np.tan(np.pi / 4 + p1 / 2) ** n / n
    rho0 = r * f / np.tan(np.pi / 4 + p0 / 2) ** n
    rho = np.sign(n) * np.sqrt(x ** 2 + (rho0 - y) ** 2)
    theta = np.arctan2(x, rho0 - y)
    lat = np.rad2deg(2.0 * np.arctan((r * f / rho) ** (1.0 / n)) - np.pi / 2)
    lon = np.mod(lon0 + np.rad2deg(theta / n), 360.0)
    return lon, lat


def make_eagle_lam(path, nx=64, ny=48, dx=50000.0):
    x = (np.arange(nx) - (nx - 1) / 2.0) * dx
    y = (np.arange(ny) - (ny - 1) / 2.0) * dx
    X, Y = np.meshgrid(x, y)
    LON, LAT = lcc_inverse(X, Y)
    t2m = (288.0 - 0.6 * (LAT - LCC_LAT0)
           + 5.0 * np.sin(4.0 * np.deg2rad(LON - LCC_LON0)) * np.cos(np.deg2rad(LAT)))

    with Dataset(path, "w") as ds:
        ds.title = "starviewer harness synthetic EAGLE LAM-like data"
        ds.createDimension("time", None)
        ds.createDimension("y", ny)
        ds.createDimension("x", nx)
        v = ds.createVariable("time", "i8", ("time",)); v[:] = [0]
        v.units = "hours since 2026-01-01 00:00:00"
        v = ds.createVariable("x", "f8", ("x",)); v[:] = x; v.units = "m"
        v.standard_name = "projection_x_coordinate"
        v = ds.createVariable("y", "f8", ("y",)); v[:] = y; v.units = "m"
        v.standard_name = "projection_y_coordinate"
        v = ds.createVariable("longitude", "f4", ("y", "x")); v[:] = LON; v.units = "degrees_east"
        v = ds.createVariable("latitude", "f4", ("y", "x")); v[:] = LAT; v.units = "degrees_north"
        v = ds.createVariable("CRS", "i8", ())
        v.grid_mapping_name = "lambert_conformal_conic"
        v.latitude_of_projection_origin = LCC_LAT0
        v.longitude_of_central_meridian = LCC_LON0
        v.standard_parallel = np.array(LCC_STDPAR, dtype="f8")
        v.false_easting = 0.0
        v.false_northing = 0.0
        v = ds.createVariable("t2m", "f4", ("time", "y", "x"))
        v[0] = t2m
        v.units = "K"
        v.grid_mapping = "CRS"
        v.coordinates = "longitude latitude"


def make_eagle_global(path, nlon=144, nlat=73):
    lon = np.linspace(0.0, 360.0, nlon, endpoint=False)
    lat = np.linspace(90.0, -90.0, nlat)
    LON, LAT = np.meshgrid(lon, lat)
    rlat, rlon = np.deg2rad(LAT), np.deg2rad(LON)
    t2m = 300.0 - 50.0 * np.sin(rlat) ** 2 + 4.0 * np.cos(2.0 * rlon) * np.cos(rlat)

    with Dataset(path, "w") as ds:
        ds.title = "starviewer harness synthetic EAGLE global-like data"
        ds.createDimension("time", None)
        ds.createDimension("latitude", nlat)
        ds.createDimension("longitude", nlon)
        v = ds.createVariable("time", "i8", ("time",)); v[:] = [0]
        v.units = "hours since 2026-01-01 00:00:00"
        v = ds.createVariable("latitude", "f8", ("latitude",)); v[:] = lat; v.units = "degrees_north"
        v = ds.createVariable("longitude", "f8", ("longitude",)); v[:] = lon; v.units = "degrees_east"
        v = ds.createVariable("t2m", "f4", ("time", "latitude", "longitude"))
        v[0] = t2m
        v.units = "K"


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", required=True,
                    help="repo path as seen inside the container (the YAML files use paths relative to it)")
    ap.add_argument("--out", default="harness/testdata")
    g = ap.add_mutually_exclusive_group()
    g.add_argument("--eagle", action="store_true", help="write only the EAGLE synthetic files + YAMLs")
    g.add_argument("--no-eagle", action="store_true", help="write only the UFS file + YAML")
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    # data paths in the YAML files are relative to --root (the directory starviewer runs in)
    rel_out = os.path.relpath(os.path.abspath(a.out), os.path.abspath(a.root))
    if not a.eagle:
        nc = os.path.join(a.out, "ufs_synth.nc")
        make(nc)
        write_yaml(os.path.join(a.out, "ufs-synth-config.yaml"), os.path.join(rel_out, "ufs_synth.nc"))
        print("wrote", nc, "and", os.path.join(a.out, "ufs-synth-config.yaml"))
    if not a.no_eagle:
        for name, func, model, yml in (
                ("eagle_lam_synth.nc", make_eagle_lam, "eaglelam", "eaglelam-synth-config.yaml"),
                ("eagle_global_synth.nc", make_eagle_global, "eagleglobal", "eagleglobal-synth-config.yaml")):
            path = os.path.join(a.out, name)
            func(path)
            write_eagle_yaml(os.path.join(a.out, yml), model, rel_out, name)
            print("wrote", path, "and", os.path.join(a.out, yml))
