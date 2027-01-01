#!/bin/bash
# Inside package-linux.sh's container. Copies the source to the work volume, builds uprising-vr against
# the image's Qt with SDL3 and sdl2-compat of its own (../portable/build-sdl.sh), gathers Qt and the
# rest it carries (../portable/stage-bundle.sh) and packs it (package.sh).
# Mounts: /src-ro (the checkout), /sub/PATH (submodules it lacks), /work, /ccache, /out.
set -euo pipefail
SRC=/work/src
BLD=/work/build
QT=${QT_PREFIX:-/opt/qt/prefix}
ARCH=$(uname -m)

echo "== source"
mkdir -p "$SRC" "$BLD"
rsync -a --delete --exclude='/.git' --exclude='/build*/' --exclude='/externals/*/' \
  --exclude='/dist/compatibility_list/*' /src-ro/ "$SRC/"
for d in /src-ro/externals/*/; do
  n=$(basename "$d")
  [ -n "$(ls -A "$d")" ] || continue
  mkdir -p "$SRC/externals/$n"
  rsync -a --delete --exclude=.git "$d" "$SRC/externals/$n/"
done
# then each submodule: the checkout's own, or the one mounted for it
while read -r _ path; do
  from=/src-ro/$path
  [ ! -d "/sub/$path" ] || from=/sub/$path
  mkdir -p "$SRC/$path"
  rsync -a --delete --exclude=.git "$from/" "$SRC/$path/"
done < <(git config -f "$SRC/.gitmodules" --get-regexp '\.path$')
# no .git here: the build reads the version from these two
echo "$GIT_COMMIT" > "$SRC/GIT-COMMIT"
echo "$VERSION" > "$SRC/GIT-TAG"

echo "== SDL3 and sdl2-compat"
SDLP=/work/sdl-prefix
"$SRC/steam-frame/portable/build-sdl.sh" "$SDLP" /work/sdl-src "$JOBS"

export CCACHE_DIR=/ccache CCACHE_MAXSIZE=3G CCACHE_BASEDIR=/work
MAP="-ffile-prefix-map=$SRC/= -ffile-prefix-map=$BLD/=build/"
TARGETS=(uprising_vr)
TESTING=OFF
if [ -n "${TESTS:-}" ]; then TARGETS+=(uprising_vr_tests); TESTING=ON; fi
# On a PC the search path is an RPATH, which is read before LD_LIBRARY_PATH (Steam sets that). The
# Steam Frame's is as Azahar VR's releases have it.
if [ "$ARCH" = x86_64 ]; then
  OWN=(-DAZAHARVR_PC=ON -DENABLE_OPENGL=OFF -DCMAKE_EXE_LINKER_FLAGS=-Wl,--disable-new-dtags)
  export BUNDLE_FORCE_RPATH=1
  export BUNDLE_ALSO=libopenxr_loader.so.1 # opened at run time (frame_xr/xr_loader.cpp)
  ALLOW=$SRC/steam-frame/uprising/host-libs-linux.allow
else
  OWN=(-DAZAHARFRAME_RELEASE=ON -DENABLE_OPENGL=OFF -DCMAKE_EXE_LINKER_FLAGS=-Wl,--enable-new-dtags)
  ALLOW=$SRC/steam-frame/tools/host-libs.allow
  export ALLOW_MISSING_HOST=1 # check-bundle.sh: a build container is not SteamOS
fi

echo "== configure"
cmake -S "$SRC" -B "$BLD" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache \
  -DCMAKE_C_FLAGS="$MAP" -DCMAKE_CXX_FLAGS="$MAP" \
  -DCMAKE_PREFIX_PATH="$QT;$SDLP" -DUSE_SYSTEM_QT=ON \
  -DCMAKE_BUILD_WITH_INSTALL_RPATH=ON -DCMAKE_INSTALL_RPATH='$ORIGIN/lib' \
  -DENABLE_UPRISING_VR=ON -DENABLE_FRAME_XR=ON -DENABLE_TESTS="$TESTING" \
  -DAZAHARFRAME_TEST_HOOKS=OFF -DAZAHARFRAME_SENTRY=OFF -DENABLE_SCRIPTING=OFF \
  -DENABLE_NATIVE_OPTIMIZATION=OFF -DENABLE_LTO=OFF -DCITRA_WARNINGS_AS_ERRORS=OFF \
  -DENABLE_FFMPEG=OFF -DUSE_AUDIOTRACK=OFF -DENABLE_QT=ON -DENABLE_QT_TRANSLATION=ON \
  -DENABLE_QT_UPDATE_CHECKER=ON -DENABLE_VULKAN=ON -DENABLE_SOFTWARE_RENDERER=ON \
  -DENABLE_ROOM=OFF -DENABLE_ROOM_STANDALONE=OFF -DENABLE_WEB_SERVICE=OFF -DENABLE_DISCORD_RPC=OFF \
  -DENABLE_CUBEB=ON -DENABLE_OPENAL=ON -DENABLE_SDL2=ON -DUSE_SYSTEM_SDL2=ON \
  -DSDL2_DIR="$SDLP/lib/cmake/SDL2" -DALSOFT_UPDATE_BUILD_VERSION=OFF \
  "${OWN[@]}"

echo "== build -j$JOBS"
ninja -C "$BLD" -j"$JOBS" "${TARGETS[@]}"
PROGRAM=$BLD/bin/Release/uprising-vr

echo "== Qt and libraries"
BUNDLE=/work/bundle
BUNDLE_SYSTEM_LICENSES=1 SDL_PREFIX="$SDLP" "$SRC/steam-frame/portable/stage-bundle.sh" "$QT" "$PROGRAM" "$BUNDLE" "$ALLOW"

if [ -n "${TESTS:-}" ]; then
  echo "== tests, with the package's Qt"
  T=$(mktemp -d)
  env -u DISPLAY HOME="$T" LD_LIBRARY_PATH="$BUNDLE/lib" QT_PLUGIN_PATH="$BUNDLE/plugins" \
    QT_QPA_PLATFORM=offscreen SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy ALSOFT_DRIVERS=null \
    "$BLD/bin/Release/uprising_vr_tests"
  rm -rf "$T"
fi

echo "== package"
XDG_CACHE_HOME=/work/cache "$SRC/steam-frame/uprising/package.sh" "$PROGRAM" "$VERSION" /out "$BUNDLE"
