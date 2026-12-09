#!/usr/bin/env bash
# Runs INSIDE the build container. Launches starviewer headless (Xvfb + Mesa llvmpipe),
# waits, screenshots the screen, then verifies the process stayed alive and the image is not blank.
#   smoke_test.sh <yaml> <outdir>
# Exit: 0 pass, 1 crashed/exited early, 2 blank screenshot, 3 setup error.
set -uo pipefail
yaml=${1:?yaml}; out=${2:?outdir}
wait_s=${SV_SMOKE_WAIT:-20}
mkdir -p "$out"
bin=build/main/starviewer
[[ -x $bin ]] || { echo "SMOKE: missing $bin (run build first)"; exit 3; }
[[ -f $yaml ]] || { echo "SMOKE: missing $yaml"; exit 3; }

export DISPLAY=:${SV_DISPLAY_NUM:-99}
export LIBGL_ALWAYS_SOFTWARE=${LIBGL_ALWAYS_SOFTWARE:-1}
export QT_X11_NO_MITSHM=1
export XDG_RUNTIME_DIR=$(mktemp -d); chmod 700 "$XDG_RUNTIME_DIR"

Xvfb "$DISPLAY" -screen 0 1600x1000x24 >"$out/xvfb.log" 2>&1 & xpid=$!
spid=""
trap 'kill $spid $xpid 2>/dev/null' EXIT
sleep 2
glxinfo -B >"$out/glxinfo.txt" 2>&1 || true

# If a batch mode exists (planned: -batch -o file.png), prefer it: deterministic and no window manager needed.
if timeout 10 "$bin" -help 2>&1 | grep -q -- "-batch"; then
    timeout 300 "$bin" -yaml "$yaml" -batch -o "$out/starviewer.png" >"$out/starviewer.log" 2>&1
    rc=$?
    [[ $rc -eq 0 ]] || { echo "SMOKE FAIL: batch exit $rc"; tail -20 "$out/starviewer.log"; exit 1; }
else
    "$bin" -yaml "$yaml" >"$out/starviewer.log" 2>&1 & spid=$!
    sleep "$wait_s"
    if ! kill -0 "$spid" 2>/dev/null; then
        wait "$spid"; echo "SMOKE FAIL: starviewer exited early (rc=$?)"; tail -30 "$out/starviewer.log"; exit 1
    fi
    import -window root "$out/starviewer.png"
fi

# Non-blank check: the image must have more than a trivial number of distinct colors
ncolors=$(convert "$out/starviewer.png" -format %k info: 2>/dev/null || echo 0)
echo "SMOKE: screenshot $out/starviewer.png, distinct colors=$ncolors"
[[ $ncolors -gt 16 ]] || { echo "SMOKE FAIL: screenshot looks blank"; exit 2; }
echo "SMOKE PASS"
