#!/bin/bash
# Packs a finished build: OUT/uprising-vr-VERSION-linux-ARCH.tar.gz, its folder unpacked beside it, and SHA256SUMS.
#   steam-frame/uprising/package.sh PROGRAM VERSION OUT [BUNDLE]
# PROGRAM is the build's uprising-vr (it's stripped here), OUT a folder outside the repository.
# arm64: the Steam Frame's package; unpacked, install.sh in it does the rest. x86_64: a PC's, with a desktop entry.
# BUNDLE is the program's own Qt and libraries (../portable/stage-bundle.sh; package-linux.sh does both). With it the
# Frame's package gets a FrameDrop zip and uprising-vr.framedrop.json too. Without it (arm64 only) the program uses the
# Frame's own Qt 6 and SDL2.
# Like release/make-release.sh: files go in by name, and it stops on a program with somebody's home folder in it.
set -e
SF=$(cd "$(dirname "$0")/.." && pwd)
REPO=$(cd "$SF/.." && pwd)
[ $# = 3 ] || [ $# = 4 ] || { sed -n '2,/^set -e/p' "$0" | sed '$d; s/^# \{0,1\}//' >&2; exit 2; }
PROGRAM=$1
VERSION=$2
OUT=$(readlink -m "$3")
BUNDLE=${4:-}
case "$OUT/" in "$REPO"/*) echo "$OUT is in the repository" >&2; exit 1 ;; esac
case "$VERSION" in '' | *[!A-Za-z0-9.+-]*) echo "not a version: $VERSION" >&2; exit 1 ;; esac
case "$(readelf -h "$PROGRAM")" in
  *AArch64*) ARCH=arm64 MACHINE=aarch64 ;;
  *X86-64*) ARCH=x86_64 MACHINE=x86_64 ;;
  *) echo "$PROGRAM is neither an arm64 nor an x86_64 program" >&2; exit 1 ;;
esac
if [ -n "$BUNDLE" ]; then
  [ -f "$BUNDLE/qt.conf" ] && [ -d "$BUNDLE/lib" ] || { echo "$BUNDLE is no bundle (no qt.conf or lib/)" >&2; exit 1; }
elif [ "$ARCH" != arm64 ]; then
  echo "an x86_64 package needs its own Qt: package-linux.sh" >&2; exit 1
fi
STRIP=$(command -v llvm-strip || echo strip) # the desktop's own strip knows no arm64
NAME=uprising-vr-$VERSION-linux-$ARCH
STAGE=$OUT/$NAME
rm -rf "$STAGE"
mkdir -p "$STAGE"/{art,licenses,shaders,tools}

"$STRIP" --strip-unneeded -o "$STAGE/uprising-vr" "$PROGRAM"
if [ "$(strings -a "$STAGE/uprising-vr" | grep -cF '/home/' || true)" != 0 ]; then echo "$PROGRAM has /home/ paths in it" >&2; exit 1; fi
SEARCH=$(readelf -d "$STAGE/uprising-vr" | sed -n 's/.*(R\(UN\)\?PATH).*\[\(.*\)\]/\2/p')
if [ -z "$BUNDLE" ]; then
  [ -z "$SEARCH" ] || { echo "$PROGRAM looks for libraries in a folder of its own" >&2; exit 1; }
else
  [ "$SEARCH" = '$ORIGIN/lib' ] || { echo "$PROGRAM looks for libraries in '$SEARCH', not in \$ORIGIN/lib" >&2; exit 1; }
  cp -a "$BUNDLE/lib" "$BUNDLE/plugins" "$BUNDLE/qt.conf" "$STAGE/"
  cp -a "$BUNDLE/licenses/." "$STAGE/licenses/" # Qt's, ICU's, SDL's and the build machine's packages'
fi

if [ "$ARCH" = arm64 ]; then
  SCRIPTS=(uprising-vr.sh install.sh uninstall.sh)
else
  SCRIPTS=(uprising-vr.sh add-to-menu.sh)
  cp "$SF/uprising/uprising-vr.desktop" "$STAGE/"
fi
for f in "${SCRIPTS[@]}"; do cp "$SF/uprising/$f" "$STAGE/"; done
cp "$REPO/LICENSE.txt" "$REPO/THIRD_PARTY_NOTICES.md" "$STAGE/"
cp "$SF"/uprising/art/{portrait,wide,hero,logo,icon,icon-64,icon-128,icon-256}.png "$STAGE/art/"
cp "$SF"/shaders/*.slang "$SF"/shaders/*.slangp "$STAGE/shaders/"
# What's linked into the program and wants its licence beside it (THIRD_PARTY_NOTICES.md)
cp "$REPO"/src/frame_xr/menu/licenses/{GoogleSansFlex-OFL,MaterialSymbols-LICENSE}.txt "$STAGE/licenses/"
cp "$REPO"/src/uprising_vr/look/licenses/{PlayfairDisplaySC,Montserrat}-OFL.txt "$SF/uprising/licenses/UprisingHack-LICENSE.txt" "$STAGE/licenses/"
cp "$REPO/externals/astcenc/LICENSE.txt" "$STAGE/licenses/astcenc-LICENSE.txt"
cp "$SF"/portable/licenses/{melonDS,gba-ds,mGBA,picojson}-*.txt "$STAGE/licenses/"
"$SF/tools/fetch-7zip.sh" "$STAGE/tools" "$STAGE/licenses" "$MACHINE" # 7zz, for mods in archives bsdtar can't read; pinned by its hash
echo "$VERSION" > "$STAGE/VERSION"
chmod -R u=rwX,go=rX "$STAGE"
chmod 755 "$STAGE"/{uprising-vr,tools/7zz} "${SCRIPTS[@]/#/$STAGE/}"

# Every file in a bundle needs only what the bundle has or the system is meant to give
if [ -n "$BUNDLE" ] && [ "$ARCH" = arm64 ]; then
  "$SF/tools/check-bundle.sh" "$STAGE"
elif [ -n "$BUNDLE" ]; then
  mapfile -t PATS < <(sed -e 's/#.*//' -e 's/[[:space:]]//g' "$SF/uprising/host-libs-linux.allow" | grep .)
  allowed() { local p; for p in "${PATS[@]}"; do [[ "$1" == $p ]] && return 0; done; return 1; }
  bad=0
  while IFS= read -r -d '' f; do
    [ "$(head -c 4 "$f" | od -An -tx1 | tr -d ' \n')" = 7f454c46 ] || continue
    for lib in $(objdump -p "$f" | awk '$1 == "NEEDED" { print $2 }'); do
      [ -e "$STAGE/lib/$lib" ] || allowed "$lib" || { echo "${f#"$STAGE"/} needs $lib: not carried, not on host-libs-linux.allow" >&2; bad=1; }
    done
  done < <(find "$STAGE" -type f -print0)
  for f in "$STAGE"/lib/*; do
    ! allowed "${f##*/}" || { echo "lib/${f##*/} is on host-libs-linux.allow: it must come from the system" >&2; bad=1; }
  done
  [ "$bad" = 0 ] || exit 1
  # with LD_LIBRARY_PATH naming the system's folders, as Steam sets it, Qt still comes from the package
  SYSDIRS=$(ldconfig -p | awk '/x86-64/ { print $NF }' | xargs -r -n1 dirname | sort -u | tr '\n' ':')
  if LD_LIBRARY_PATH=$SYSDIRS ldd "$STAGE/uprising-vr" | awk '$1 ~ /^lib(Qt6|icu|SDL)/ { print $3 }' | grep -v "^$STAGE/lib/"; then
    echo "uprising-vr takes the libraries above from outside the package" >&2; exit 1
  fi
  need() { find "$STAGE" -type f -exec objdump -T {} + 2> /dev/null | grep -oE "$1[0-9.]+" | sort -V -u | tail -1; }
  echo "needs $(need 'GLIBC_2\.') and $(need 'GLIBCXX_3\.4\.') or later"
fi

EPOCH=${SOURCE_DATE_EPOCH:-$(git -C "$REPO" log -1 --format=%ct)}
tar --owner=0 --group=0 --numeric-owner --sort=name --mtime="@$EPOCH" -C "$OUT" -cf - "$NAME" | gzip -n > "$OUT/$NAME.tar.gz"
FILES=("$NAME.tar.gz")
if [ -n "$BUNDLE" ] && [ "$ARCH" = arm64 ]; then
  ZIP=uprising-vr-$VERSION-framedrop-linux-arm64.zip
  python3 -I "$SF/release/make-framedrop-zip.py" "$OUT/$NAME.tar.gz" --version "$VERSION" --out "$OUT" \
    --run-sh "$SF/uprising/framedrop-run.sh" --repo UprisingVR --name "Uprising VR" --zip-name "$ZIP" \
    --manifest-name uprising-vr.framedrop.json > /dev/null
  FILES+=("$ZIP" uprising-vr.framedrop.json)
fi
(cd "$OUT" && sha256sum "${FILES[@]}" | tee SHA256SUMS)
