#!/usr/bin/env bash
# Runtime-agnostic entry point for building/running/evaluating StarViewer in a container.
#
#   sv-container.sh info                       runtime, image, GL renderer
#   sv-container.sh build [--inside]           cmake + make -> build/main/starviewer
#   sv-container.sh shell                      interactive shell in the build image
#   sv-container.sh exec <cmd...>              run a command in the build image
#   sv-container.sh testdata                   synthetic UFS-like NetCDF + YAML in harness/testdata/
#   sv-container.sh smoke [yaml] [outdir]      headless launch + screenshot (Xvfb + llvmpipe)
#   sv-container.sh stats <nc> <var> [lev]     independent min/max/mean (compare with SV "Variable Info")
#
# Env overrides: SV_RUNTIME (apptainer|singularity|docker|podman), SV_SIF,
#   SV_IMAGE, SV_BINDS (extra "-B /scratch3 -B /work" style binds), SV_GPU (--nv|--rocm|"").
set -euo pipefail

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
cmd=${1:-help}; shift || true

detect_runtime() {
    if [[ -n "${SV_RUNTIME:-}" ]]; then echo "$SV_RUNTIME"; return; fi
    for r in apptainer singularity docker podman; do
        command -v "$r" >/dev/null 2>&1 && { echo "$r"; return; }
    done
    echo none
}
RT=$(detect_runtime)

pick_sif() {  # prefer the recipe-built image, fall back to the checked-in one
    if [[ -n "${SV_SIF:-}" ]]; then echo "$SV_SIF";
    elif [[ -f "$ROOT/harness/container/starviewer-dev.sif" ]]; then echo "$ROOT/harness/container/starviewer-dev.sif";
    else echo "$ROOT/starviewer.sif"; fi
}
SIF=$(pick_sif)
IMAGE=${SV_IMAGE:-starviewer:sif-test}

# Path of the repo as seen inside the container
if [[ $RT == docker || $RT == podman ]]; then CROOT=/work/starviewer; else CROOT=$ROOT; fi

# run_in build <bash command string>
run_in() {
    local kind=$1; shift
    local script="cd '$CROOT' && export STARVIEWERHOME='$CROOT' && $*"
    case $RT in
        apptainer|singularity)
            local img=$SIF
            [[ -f $img ]] || { echo "ERROR: image not found: $img (see harness/README.md)" >&2; exit 3; }
            # shellcheck disable=SC2086
            "$RT" exec ${SV_GPU:-} --cleanenv -B "$ROOT" ${SV_BINDS:-} \
                --env STARVIEWERHOME="$CROOT" "$img" bash -c "$script" ;;
        docker|podman)
            local img=$IMAGE
            local host=$ROOT
            command -v cygpath >/dev/null 2>&1 && host=$(cygpath -w "$ROOT")   # Git Bash on Windows
            local user=(); [[ $(uname -s) == Linux ]] && user=(--user "$(id -u):$(id -g)")
            local tty=(); [[ -t 0 && -t 1 ]] && tty=(-it)
            MSYS_NO_PATHCONV=1 "$RT" run --rm "${tty[@]}" "${user[@]}" \
                -v "$host:$CROOT" -w "$CROOT" -e STARVIEWERHOME="$CROOT" \
                "$img" bash -c "$script" ;;
        none) echo "ERROR: no container runtime (apptainer/singularity/docker/podman) found." >&2; exit 2 ;;
        *)    echo "ERROR: unknown runtime $RT" >&2; exit 2 ;;
    esac
}

build_inside() {
    local libdir; libdir=/usr/lib/$(gcc -print-multiarch)
    mkdir -p build && cd build
    cmake ../src -DCMAKE_BUILD_TYPE="${SV_BUILD_TYPE:-Release}" \
        -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
        -DNetCDF_INCLUDE_DIRS=/usr/include \
        "-DNetCDF_LIBRARIES=$libdir/libnetcdf.so;$libdir/libnetcdf_c++4.so" \
        "-DCMAKE_EXE_LINKER_FLAGS=-Wl,-rpath,$libdir -lOpenGL -lGL -lGLU -lX11 -lXrender -Wl,--copy-dt-needed-entries"
    make -j"$(nproc)"
    test -x main/starviewer && echo "BUILD OK: build/main/starviewer"
}

case $cmd in
    info)
        echo "runtime: $RT"; echo "repo:    $ROOT"
        if [[ $RT == apptainer || $RT == singularity ]]; then
            echo "sif:     $SIF"
            [[ -f $SIF ]] && sha256sum "$SIF" | cut -c1-16
        else echo "image:   $IMAGE"; fi
        run_in build 'Xvfb :97 -screen 0 1024x768x24 >/dev/null 2>&1 & p=$!; sleep 2; DISPLAY=:97 LIBGL_ALWAYS_SOFTWARE=1 glxinfo -B | grep -E "renderer|version"; kill $p' ;;
    build)
        if [[ ${1:-} == --inside ]]; then cd "$ROOT"; build_inside; exit; fi
        mkdir -p "$ROOT/harness/out"
        run_in build "harness/scripts/sv-container.sh build --inside" 2>&1 | tee "$ROOT/harness/out/build.log"
        exit "${PIPESTATUS[0]}" ;;
    shell)     run_in build "bash" ;;
    exec)      run_in build "$*" ;;
    testdata)
        run_in build "python3 harness/scripts/make_test_data.py --root '$CROOT' --out harness/testdata" ;;
    smoke)
        yaml=${1:-harness/testdata/ufs-synth-config.yaml}; out=${2:-harness/out/smoke}
        run_in build "harness/scripts/smoke_test.sh '$yaml' '$out'" ;;
    stats)
        run_in build "python3 harness/compare/field_stats.py '${1:?datafile}' '${2:?variable}' '${3:-0}'" ;;
    *) sed -n '2,13p' "$0" ;;
esac
