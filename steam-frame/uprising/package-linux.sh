#!/bin/bash
# Builds Uprising VR for Linux in a container and packs it with its own Qt. The machine's architecture
# picks which package:
#   x86_64   uprising-vr-VERSION-linux-x86_64.tar.gz, for a PC (Containerfile.linux)
#   aarch64  uprising-vr-VERSION-linux-arm64.tar.gz, the FrameDrop zip and uprising-vr.framedrop.json,
#            for the Steam Frame (../portable/Containerfile, as Azahar VR's releases)
# Both build on Ubuntu 24.04 (glibc 2.39) with Qt 6.10.3.
#   steam-frame/uprising/package-linux.sh VERSION [OUT]
# OUT (default: out/ in the cache) is outside the repository and gets the package, its folder unpacked
# beside it, and SHA256SUMS.
# Environment:
#   CONTAINER_ENGINE=podman|docker   (default podman)
#   UPRISING_PKG_CACHE=DIR           build tree, compiler cache and output (default ~/.cache/uprising-vr/package)
#   UPRISING_JOBS=N                  parallel jobs (default 4)
#   UPRISING_TESTS=1                 builds uprising_vr_tests too and runs it against the package's Qt
#   UPRISING_EXTERNALS_FROM=DIR      a checkout whose submodules are filled, for one whose aren't
#   UPRISING_SUBMODULES="path=dir ..." single submodules from somewhere else
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$HERE/../.." && pwd)
VERSION=${1:-}
case "$VERSION" in '' | *[!A-Za-z0-9.+-]*) sed -n '2,/^set -/p' "$0" | sed '$d; s/^# \{0,1\}//' >&2; exit 2 ;; esac
ENGINE=${CONTAINER_ENGINE:-podman}
CACHE=$(readlink -m "${UPRISING_PKG_CACHE:-$HOME/.cache/uprising-vr/package}")
OUT=$(readlink -m "${2:-$CACHE/out}")
JOBS=${UPRISING_JOBS:-4}
command -v "$ENGINE" > /dev/null || { echo "package-linux: $ENGINE is not installed" >&2; exit 1; }
for d in "$CACHE" "$OUT"; do
  case "$d/" in "$REPO"/*) echo "package-linux: $d is in the repository" >&2; exit 1 ;; esac
done
mkdir -p "$CACHE/work" "$CACHE/ccache" "$OUT"

case "$(uname -m)" in
  x86_64) FILE=$HERE/Containerfile.linux PIN=$HERE/QT_TREE_SHA256 ;;
  aarch64) FILE=$REPO/steam-frame/portable/Containerfile PIN=$REPO/steam-frame/portable/QT_TREE_SHA256 ;;
  *) echo "package-linux: no package for $(uname -m)" >&2; exit 1 ;;
esac
IMAGE=uprising-vr-build:$(sha256sum "$FILE" | cut -c1-12)
if ! "$ENGINE" image inspect "$IMAGE" > /dev/null 2>&1; then
  echo "== building the image $IMAGE (apt and Qt downloads)"
  "$ENGINE" build -t "$IMAGE" -f "$FILE" "$(dirname "$FILE")"
fi
WANT=$(head -n 1 "$PIN")
HAVE=$("$ENGINE" run --rm "$IMAGE" cat /opt/qt-tree.sha256)
[ "$WANT" = "$HAVE" ] || { echo "package-linux: the Qt in the image differs from the pinned one ($HAVE, expected $WANT)" >&2; exit 1; }

# The submodules this checkout doesn't have come in from elsewhere, each mounted under /sub
MOUNTS=()
while read -r _ path; do
  [ -z "$(ls -A "$REPO/$path" 2> /dev/null)" ] || continue
  from=
  for pair in ${UPRISING_SUBMODULES:-}; do
    [ "${pair%%=*}" != "$path" ] || from=${pair#*=}
  done
  [ -n "$from" ] || from=${UPRISING_EXTERNALS_FROM:+$UPRISING_EXTERNALS_FROM/$path}
  if [ -z "$from" ] || [ -z "$(ls -A "$from" 2> /dev/null)" ]; then
    echo "package-linux: $path is empty (git submodule update --init --recursive, or UPRISING_EXTERNALS_FROM)" >&2
    exit 1
  fi
  MOUNTS+=(-v "$from:/sub/$path:ro")
done < <(git config -f "$REPO/.gitmodules" --get-regexp '\.path$')

NAME=uprising-vr-build-$$
trap '"$ENGINE" stop -t 30 "$NAME" > /dev/null 2>&1 || true' EXIT
trap 'exit 130' INT TERM HUP
"$ENGINE" run --rm --init --name "$NAME" \
  -v "$REPO:/src-ro:ro" "${MOUNTS[@]}" \
  -v "$CACHE/work:/work" -v "$CACHE/ccache:/ccache" -v "$OUT:/out" \
  -e JOBS="$JOBS" -e VERSION="$VERSION" -e TESTS="${UPRISING_TESTS:-}" \
  -e GIT_COMMIT="$(git -C "$REPO" rev-parse HEAD)" \
  -e SOURCE_DATE_EPOCH="$(git -C "$REPO" log -1 --format=%ct)" \
  "$IMAGE" /src-ro/steam-frame/uprising/container-build.sh
(cd "$OUT" && cat SHA256SUMS)
echo "package-linux: in $OUT"
