#!/bin/bash
# Starts the Linux PC package in clean containers that have only what an ordinary desktop has, with no network:
# --version, then a start with no game under Xvfb with software Vulkan, in a window and in VR without a headset. A start
# is right when the first start's page is up in its second process; a picture of the screen is left in SHOTS.
#   steam-frame/uprising/test-package.sh PACKAGE.tar.gz SHOTS [IMAGE...]
# IMAGE: an Ubuntu, Debian or Fedora image (default: Ubuntu 24.04 and Fedora 43). CONTAINER_ENGINE=docker for docker.
set -euo pipefail
PACKAGE=$(readlink -f "${1:?usage: $0 PACKAGE.tar.gz SHOTS [IMAGE...]}")
SHOTS=$(mkdir -p "${2:?usage: $0 PACKAGE.tar.gz SHOTS [IMAGE...]}" && cd "$2" && pwd)
shift 2
[ $# -gt 0 ] || set -- docker.io/library/ubuntu:24.04@sha256:78d4744ead1f5b19b04d0df558ab182a5300903900755e515b2ca4d10eb2044d registry.fedoraproject.org/fedora:43
ENGINE=${CONTAINER_ENGINE:-podman}

inside='
set -u
cd /tmp && tar -xzf /package.tar.gz && cd uprising-vr-*/ || exit 1
export HOME=/tmp/home SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy ALSOFT_DRIVERS=null
mkdir -p $HOME
echo "== system: $(. /etc/os-release; echo $PRETTY_NAME), $(ldd --version | head -n 1)"
echo "== missing libraries"
for f in uprising-vr lib/* plugins/*/*.so; do LD_LIBRARY_PATH= ldd $f 2> /dev/null | grep "not found" | sed "s#^#$f: #"; done | sort -u
echo "== --version"
./uprising-vr --version; echo "exit $?"
Xvfb :99 -screen 0 1280x800x24 -nolisten tcp > /tmp/xvfb.log 2>&1 &
XVFB=$!
sleep 2
export DISPLAY=:99
rc=0
for mode in flat vr; do
  rm -rf $HOME/.local
  echo "== start with no game, --$mode"
  QT_DEBUG_PLUGINS=1 QT_FORCE_STDERR_LOGGING=1 ./uprising-vr.sh --$mode &
  APP=$!
  sleep 25
  ps -eo pid,args | grep "[u]prising-vr " | cut -c1-200
  n=$(ps -eo args | grep -c "^[^ ]*/uprising-vr --")
  [ "$n" -ge 2 ] && ps -eo args | grep -q "uprising-vr --start-page" || { echo "FAILED: no page"; rc=1; }
  import -window root /shots/$TAG-$mode.png
  log=$HOME/.local/share/UprisingVR/launch.log
  echo "-- platform plugin: $(grep "platforms/.*loaded library" $log | head -n 1)"
  echo "-- Qt or ICU from outside the package:"
  grep "loaded library" $log | grep -E "libQt6|libicu|plugins/" | grep -v "/tmp/uprising-vr-" | head
  grep "platforms/.*loaded library" $log | grep -q "/tmp/uprising-vr-" || { echo "FAILED: no platform plugin from the package"; rc=1; }
  echo "-- $(grep -h -o "xr: OpenXR loader .*\|xr: no OpenXR loader found\|xr: no XR instance.*" $HOME/.local/share/UprisingVR/user/log/*.txt | sort -u | tr "\n" ";")"
  echo "-- errors in the log:"
  grep -v "^qt\.\|loaded library" $log | grep -iE "error|fail|cannot|could not|not found" | head -n 20
  for p in $(ps -eo pid,args | awk "\$2 ~ /uprising-vr\$/ {print \$1}"); do kill $p; done
  kill $APP 2> /dev/null; wait $APP 2> /dev/null
  sleep 2
done
kill $XVFB
exit $rc
'

failed=0
for image in "$@"; do
  case "$image" in
    *fedora*) TAG=fedora
      setup='dnf -y --setopt=install_weak_deps=False install mesa-libGL mesa-libEGL libglvnd-opengl mesa-vulkan-drivers vulkan-loader mesa-libgbm libwayland-client libwayland-cursor libwayland-egl libX11 libX11-xcb libXext libXrender libSM libICE libxcb dbus-libs glib2 fontconfig freetype harfbuzz expat pulseaudio-libs alsa-lib systemd-libs dejavu-sans-fonts xkeyboard-config xorg-x11-server-Xvfb ImageMagick procps-ng tar gzip && dnf clean all' ;;
    *) TAG=ubuntu
      setup='apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends libgl1 libegl1 libopengl0 libvulkan1 mesa-vulkan-drivers libgbm1 libdrm2 libwayland-client0 libwayland-cursor0 libwayland-egl1 libx11-6 libx11-xcb1 libxext6 libxrender1 libsm6 libice6 libxcb1 libxcb-glx0 libxcb-randr0 libxcb-render0 libxcb-shape0 libxcb-shm0 libxcb-sync1 libxcb-xfixes0 libxcb-xkb1 libxcb-xinput0 libdbus-1-3 libglib2.0-0t64 libfontconfig1 libfreetype6 libharfbuzz0b libexpat1 libpulse0 libasound2t64 fonts-dejavu-core xkb-data xvfb imagemagick procps && rm -rf /var/lib/apt/lists/*' ;;
  esac
  echo "=============== $image"
  test_image=uprising-vr-test-$TAG
  printf 'FROM %s\nRUN %s\n' "$image" "$setup" | "$ENGINE" build -t "$test_image" - > "$SHOTS/$TAG-image.log" 2>&1 ||
    { tail -n 20 "$SHOTS/$TAG-image.log"; exit 1; }
  "$ENGINE" run --rm --init --network=none -e TAG=$TAG -v "$PACKAGE:/package.tar.gz:ro" -v "$SHOTS:/shots" \
    "$test_image" bash -c "$inside" || failed=1
done
exit $failed
