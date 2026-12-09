#!/usr/bin/env bash
# Make an exact Docker image from starviewer.sif (same root filesystem, bit for bit).
# Needs: unsquashfs (squashfs-tools), python3, docker (or docker.exe from WSL).
# Run on Linux or in WSL. Unpack onto a Linux filesystem (not /mnt/c), so that
# permissions and symlinks survive.
#
#   harness/container/sif2docker.sh [path/to/starviewer.sif] [image-tag] [workdir]
#   default tag: starviewer:sif
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
SIF=${1:-$here/../../starviewer.sif}
TAG=${2:-starviewer:sif}
WORK=${3:-$HOME/.cache/sif2docker}

if [[ -z ${DOCKER:-} ]]; then DOCKER=docker; command -v docker >/dev/null 2>&1 || DOCKER=docker.exe; fi
command -v unsquashfs >/dev/null || { echo "install squashfs-tools (apt install squashfs-tools)"; exit 2; }

# A SIF is a header plus partitions. The root filesystem is the first squashfs partition.
off=$(python3 -c "import sys;d=open(sys.argv[1],'rb').read(64<<20);print(d.find(b'hsqs'))" "$SIF")
[[ $off -gt 0 ]] || { echo "no squashfs partition found in $SIF"; exit 3; }
echo "squashfs partition at byte $off"

rm -rf "$WORK/root"; mkdir -p "$WORK"
# -no-xattrs: SELinux labels etc. aren't needed and can fail under WSL
unsquashfs -no-progress -no-xattrs -o "$off" -d "$WORK/root" "$SIF" >/dev/null
du -sh "$WORK/root"

# Rebuild the image metadata from the SIF's /.singularity.d (env + runscript)
tar -C "$WORK/root" --numeric-owner -c . | "$DOCKER" import \
    --change 'ENV PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin' \
    --change 'ENV LD_LIBRARY_PATH=/usr/lib/x86_64-linux-gnu' \
    --change 'ENV STARVIEWERHOME=/work/starviewer' \
    --change 'WORKDIR /work/starviewer' \
    --change 'CMD ["bash"]' \
    --message "imported from $(basename "$SIF")" \
    - "$TAG"
"$DOCKER" image inspect "$TAG" --format 'created {{.Id}} size={{.Size}}'
echo "done: $TAG   (cleanup: rm -rf $WORK/root)"
