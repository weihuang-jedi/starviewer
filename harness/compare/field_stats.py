#!/usr/bin/env python3
"""Independent numeric check of what StarViewer shows: min/max/mean of one 2-D slice.
Uses only netCDF4 + numpy, which are in the starviewer:sif-test image.
  python3 harness/compare/field_stats.py <file.nc> <var> [level] [time]
Compare the output with StarViewer's "Variable Info" panel (Var min=..., max=...).
"""
import json
import sys

import numpy as np
from netCDF4 import Dataset

nc, var = sys.argv[1], sys.argv[2]
lev = int(sys.argv[3]) if len(sys.argv) > 3 else 0
tim = int(sys.argv[4]) if len(sys.argv) > 4 else 0
with Dataset(nc) as ds:
    v = ds[var]
    a = v[tim] if v.dimensions and v.dimensions[0] == "time" else v[:]
    if a.ndim == 3:
        a = a[lev]
    a = np.ma.masked_invalid(a)
    print(json.dumps({"file": nc, "var": var, "level": lev, "time": tim,
                      "units": getattr(v, "units", ""), "shape": list(a.shape),
                      "min": float(a.min()), "max": float(a.max()), "mean": float(a.mean())}))
