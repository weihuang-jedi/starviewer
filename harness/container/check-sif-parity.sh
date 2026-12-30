#!/usr/bin/env bash
# Compare the Debian packages in a Docker image with the .sif reference manifest.
#   harness/container/check-sif-parity.sh <image>
# Output: packages missing from the image, extra packages in it, and version differences.
# Version differences are expected for a rebuild (Ubuntu security updates since the .sif was made).
# Missing packages aren't: fix those in Dockerfile.sif.
set -euo pipefail
export LC_ALL=C
here=$(cd "$(dirname "$0")" && pwd)
img=${1:?image}
if [[ -z ${DOCKER:-} ]]; then DOCKER=docker; command -v docker >/dev/null 2>&1 || DOCKER=docker.exe; fi
ref=$here/sif-packages.txt
tmp=$(mktemp -d)
"$DOCKER" run --rm "$img" dpkg-query -W -f='${Package}=${Version}\n' | tr -d '\r' | sort > "$tmp/img.txt"
sort "$ref" | tr -d '\r' > "$tmp/ref.txt"
cut -d= -f1 "$tmp/ref.txt" > "$tmp/refn"; cut -d= -f1 "$tmp/img.txt" > "$tmp/imgn"
missing=$(comm -23 "$tmp/refn" "$tmp/imgn"); extra=$(comm -13 "$tmp/refn" "$tmp/imgn")
verdiff=$(join -t= "$tmp/ref.txt" "$tmp/img.txt" | awk -F= '$2!=$3{print $1": sif="$2" image="$3}')
echo "reference: $(wc -l <"$tmp/ref.txt") pkgs   image: $(wc -l <"$tmp/img.txt") pkgs"
echo "== missing in image ($(printf '%s' "$missing" | grep -c . || true))"; echo "$missing"
echo "== extra in image ($(printf '%s' "$extra" | grep -c . || true))";   echo "$extra"
echo "== version differences ($(printf '%s' "$verdiff" | grep -c . || true))"; echo "$verdiff"
rm -rf "$tmp"
[[ -z $missing ]]
