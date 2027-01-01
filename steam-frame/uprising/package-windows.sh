#!/bin/bash
# Makes the Windows zip from a finished build: OUT/uprising-vr-VERSION-windows-x86_64.zip, its folder unpacked beside it,
# and SHA256SUMS-uprising.txt. Run by .github/workflows/uprising-windows.yml after `ninja uprising_vr_windows_bundle`.
#   steam-frame/uprising/package-windows.sh BUNDLE OPENXR VERSION OUT
# BUNDLE is <build>/uprising-windows/bundle (the program, its DLLs, Qt's plugins), OPENXR an unpacked
# openxr_loader_windows zip of Khronos's, OUT a folder outside the repository that doesn't have this version's
# folder or zip yet. Like package.sh: files go in by name, and it stops when one is missing.
set -e
SF=$(cd "$(dirname "$0")/.." && pwd)
REPO=$(cd "$SF/.." && pwd)
[ $# = 4 ] || { sed -n '2,/^set -e/p' "$0" | sed '$d; s/^# \{0,1\}//' >&2; exit 2; }
BUNDLE=$1
OPENXR=$2
VERSION=$3
mkdir -p "$4"
OUT=$(cd "$4" && pwd)
case "$OUT/" in "$REPO"/*) echo "$OUT is in the repository" >&2; exit 1 ;; esac
case "$VERSION" in '' | *[!A-Za-z0-9.+-]*) echo "not a version: $VERSION" >&2; exit 1 ;; esac
NAME=uprising-vr-$VERSION-windows-x86_64
STAGE=$OUT/$NAME
if [ -e "$STAGE" ] || [ -e "$STAGE.zip" ]; then echo "$STAGE or its zip is there already" >&2; exit 1; fi
mkdir -p "$STAGE"/{art,certs,licenses,shaders}

# windeployqt also brings what nothing here uses: FFmpeg for the multimedia plugin that's removed,
# the Direct3D shader compiler, and a copy of Windows' own icuuc.dll. They stay out.
for f in "$BUNDLE"/*; do
    case "${f##*/}" in
        avcodec-*.dll | avformat-*.dll | avutil-*.dll | swresample-*.dll | swscale-*.dll) ;;
        dxcompiler.dll | dxil.dll | icuuc.dll) ;;
        *) cp -r "$f" "$STAGE/" ;;
    esac
done
LOADER=$(find "$OPENXR" -path '*/x64/bin/*' -name openxr_loader.dll | head -1)
[ -n "$LOADER" ] || { echo "no x64 openxr_loader.dll in $OPENXR" >&2; exit 1; }
cp "$LOADER" "$STAGE/"
# Its licence, from the same zip of Khronos's, and that of the JsonCpp inside it
cp "$OPENXR/share/doc/openxr/LICENSE" "$STAGE/licenses/OpenXR-loader-LICENSE.txt"
cp "$SF/uprising/licenses/jsoncpp-LICENSE.txt" "$SF/uprising/licenses/Qt-third-party.txt" "$STAGE/licenses/"

cp "$REPO/LICENSE.txt" "$REPO/THIRD_PARTY_NOTICES.md" "$STAGE/"
cp "$REPO"/dist/pcvr/art/NotoSans-{Regular,Bold}.ttf "$STAGE/art/"
cp "$REPO/dist/pcvr/certs/cacert.pem" "$STAGE/certs/"
cp "$SF"/shaders/*.slang "$SF"/shaders/*.slangp "$STAGE/shaders/"
# What's linked into the program or lies beside it and wants its licence there
cp "$REPO"/src/frame_xr/menu/licenses/{GoogleSansFlex-OFL,MaterialSymbols-LICENSE}.txt "$STAGE/licenses/"
cp "$REPO"/src/uprising_vr/look/licenses/{PlayfairDisplaySC,Montserrat}-OFL.txt "$SF/uprising/licenses/UprisingHack-LICENSE.txt" "$STAGE/licenses/"
cp "$REPO/externals/astcenc/LICENSE.txt" "$STAGE/licenses/astcenc-LICENSE.txt"
cp "$SF"/portable/licenses/{melonDS,gba-ds,mGBA,picojson,Qt}-*.txt "$REPO/dist/pcvr/art/NotoSans-OFL.txt" "$STAGE/licenses/"
echo "$VERSION" > "$STAGE/VERSION"

for f in uprising-vr.exe openxr_loader.dll qt.conf Qt6Core.dll Qt6Gui.dll Qt6Widgets.dll plugins/platforms/qwindows.dll \
    vcruntime140.dll vcruntime140_1.dll msvcp140.dll; do
    [ -f "$STAGE/$f" ] || { echo "missing from the package: $f" >&2; exit 1; }
done

cd "$OUT"
if command -v 7z > /dev/null; then 7z a -tzip "$NAME.zip" "$NAME" > /dev/null; else zip -qr "$NAME.zip" "$NAME"; fi
sha256sum "$NAME.zip" | tee SHA256SUMS-uprising.txt
