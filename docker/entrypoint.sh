#!/usr/bin/env bash
# Entrypoint for the StarViewer image (see Dockerfile, doc/docker.md).
#
#   <starviewer options>   run starviewer; batch mode without DISPLAY gets a private Xvfb
#   demo [dir]             make synthetic UFS data in dir (default /work/starviewer-demo)
#                          and render it in batch mode
#   testdata [dir]         only make the synthetic data + YAMLs (default /work/testdata)
#   bash | sh | <cmd>      run a shell or any other command
set -euo pipefail
HOME_SV=${STARVIEWERHOME:-/opt/starviewer}
XVFB_SCREEN=${SV_XVFB_SCREEN:-1600x1000x24}

# Qt wants a private runtime dir; containers often have none.
if [[ -z ${XDG_RUNTIME_DIR:-} ]]; then
    export XDG_RUNTIME_DIR=$(mktemp -d /tmp/runtime-XXXXXX)
    chmod 700 "$XDG_RUNTIME_DIR"
fi

# starviewer [args]: run under Xvfb when batch mode is asked for and there is no display.
run_sv() {
    local batch=0 a
    for a in "$@"; do [[ $a == -batch ]] && batch=1; done
    if [[ $batch == 1 && -z ${DISPLAY:-} && -z ${QT_QPA_PLATFORM:-} ]]; then
        # Own Xvfb (not xvfb-run) so stdout keeps only the BATCH line and stderr stays separate.
        local n=$(( 90 + RANDOM % 100 ))
        Xvfb ":$n" -screen 0 "$XVFB_SCREEN" -nolisten tcp >/dev/null 2>&1 &
        local xpid=$!
        for _ in $(seq 50); do [[ -e /tmp/.X11-unix/X$n ]] && break; sleep 0.1; done
        local rc=0
        DISPLAY=":$n" starviewer "$@" || rc=$?
        kill "$xpid" 2>/dev/null || true
        return "$rc"
    fi
    exec starviewer "$@"
}

die() { echo "starviewer-docker: $*" >&2; exit 2; }

# need_outdir <dir> <command>: make sure <dir> can be created and written, with a clear hint if not.
need_outdir() {
    local dir=$1 cmd=$2
    if [[ $dir == /work/* && ! -d /work ]]; then
        die "no directory is mounted at /work, where '$cmd' writes by default.
  Mount one with   -v \"\$PWD:/work\"   (host path on the left, /work on the right),
  or pass a folder inside your own mount:   $cmd <container-path>"
    fi
    if ! mkdir -p "$dir" 2>/dev/null; then
        die "cannot create '$dir' inside the container.
  It must be inside a mounted folder (-v host-path:container-path); the image itself is read-only to you."
    fi
    if [[ ! -w $dir ]]; then
        die "'$dir' is not writable by user $(id -u):$(id -g).
  Run with   --user \$(id -u):\$(id -g)   so the container uses your host user."
    fi
}

make_data() {   # make_data <dir> [extra make_test_data.py args]
    local dir=$1; shift
    # YAML data paths are written relative to $HOME_SV, the directory starviewer runs in.
    python3 "$HOME_SV/tools/make_test_data.py" --root "$HOME_SV" --out "$dir" "$@"
}

case ${1:-} in
    demo)
        dir=${2:-/work/starviewer-demo}
        need_outdir "$dir" demo
        make_data "$dir" --no-eagle >/dev/null
        out="$dir/ufs-tmp-level31.png"
        run_sv -yaml "$dir/ufs-synth-config.yaml" -batch -var tmp -level 31 -o "$out"
        echo "demo: wrote $out" >&2 ;;
    testdata)
        dir=${2:-/work/testdata}
        need_outdir "$dir" testdata
        make_data "$dir" "${@:3}" ;;
    bash|sh)
        exec "$@" ;;
    -*|"")
        run_sv "$@" ;;
    *)
        if command -v "$1" >/dev/null 2>&1; then exec "$@"; fi
        run_sv "$@" ;;
esac
