#!/bin/bash
# Starts Uprising VR: its Steam entry runs this on the Steam Frame, and on a PC it's how to start it too.
#   uprising-vr.sh [--vr | --flat] [GAME]
# It starts the way it was used last (the file "mode", which the app writes), VR the first time.
#
# Everything it writes is in ~/.local/share/UprisingVR: launch.log is this script's, user/ is the app's (saves, settings, log).
# From Azahar VR's steam-frame/azaharframe.sh, which says more about where the numbers come from.
#
# Settings for the next starts, as KEY=VALUE lines in session.env in that folder (Steam passes none of its own):
#   AZAHARFRAME_REFRESH_HZ=90          the display's rate, 90 or 120 (120 when it isn't set)
#   AZAHARFRAME_MEMORY_MAX_MB=5000     this memory limit; AZAHARFRAME_MEMORY_SCOPE=0: none
#   AZAHARFRAME_PRELOAD_RESERVE_MB=N   what loading a texture pack ahead leaves free
#   AZAHARFRAME_FDM=1                  Valve's foveation layer stays on
#
# For tests: UPRISINGVR_PROGRAM (another program), UPRISINGVR_FRAME=1|0 (as on the Frame or not), and AZAHARFRAME_VRCMD,
# AZAHARFRAME_SYSTEMD_RUN, AZAHARFRAME_MEMINFO, AZAHARFRAME_MARK as in azaharframe.sh.
HERE=$(dirname "$(readlink -f "$0")")
PROGRAM=${UPRISINGVR_PROGRAM:-$HERE/uprising-vr}
DATA=${XDG_DATA_HOME:-$HOME/.local/share}/UprisingVR # as the app has it (src/uprising_vr/main.cpp)
FRAME=${UPRISINGVR_FRAME:-$([ -d /opt/steamvr/bin/linuxarm64 ] && echo 1 || echo 0)}
[ -x "$PROGRAM" ] || { echo "no program at $PROGRAM" >&2; exit 1; }
# Without the folder there's no log either: the app says why, in a window.

# Steam sets these for games it brings libraries for. The app wants the system's (its own Qt settings, Mesa as it is).
unset LD_LIBRARY_PATH QT_PLUGIN_PATH QML_IMPORT_PATH QML2_IMPORT_PATH QT_QPA_PLATFORMTHEME
unset MESA_GL_VERSION_OVERRIDE MESA_GLSL_VERSION_OVERRIDE
# The window's class, which SteamVR's dock and a desktop find the icon by (the app's id in src/uprising_vr/identity.h).
export RESOURCE_NAME=uprising-vr

mkdir -p "$DATA/user/config" || exec "$PROGRAM" "$@"

# A second start (two presses in Steam) may change nothing under the running copy: its settings, its log, its files. The app
# looks, with its own lock, and when a copy is open it brings that one forward or says it's there (status 3). Until the app
# has that lock this script holds one of its own, so that two starts at once take turns; the app lets it go.
if command -v flock > /dev/null && exec 9> "$DATA/start.lock"; then
  flock -w 30 9 || echo "another start is still on its way, going on" >&2
  export UPRISINGVR_START_GATE=9
fi
"$PROGRAM" --second-start
[ $? = 3 ] && exit 3

# The first start only: Custom Textures on, so a texture pack shows without a visit to the settings, and loaded while the game
# runs, not before: a whole pack is more than the Frame has to spare. A file that's there is never touched.
CONF=$DATA/user/config/qt-config.ini
if [ ! -e "$CONF" ]; then
  cat > "$CONF" << 'EOF'
[Utility]
async_custom_loading=true
async_custom_loading\default=true
custom_textures=true
custom_textures\default=false
preload_textures=false
preload_textures\default=true
EOF
fi

cd "$DATA" || exit 1
[ -f launch.log ] && mv -f launch.log launch.log.prev
exec > launch.log 2>&1
echo "== $(date -Is) Uprising VR $(head -n 1 "$HERE/VERSION" 2> /dev/null) (SteamAppId=${SteamAppId:-none})"

# session.env is read, never run: only these names, the value as it is.
if [ -f session.env ]; then
  while IFS= read -r line || [ -n "$line" ]; do
    line=${line%$'\r'}
    case "$line" in
      '' | '#'*) ;;
      AZAHARFRAME_REFRESH_HZ=* | AZAHARFRAME_MEMORY_SCOPE=* | AZAHARFRAME_MEMORY_MAX_MB=* | \
        AZAHARFRAME_PRELOAD_RESERVE_MB=* | AZAHARFRAME_FDM=*)
        export "${line?}"
        echo "session.env: $line" ;;
      *) echo "session.env: '${line:0:40}' left out (not one of the names)" ;;
    esac
  done < session.env
fi

MODE=
ARGS=()
for a in "$@"; do
  case "$a" in
    --flat) MODE=flat ;;
    --vr) MODE=vr ;;
    *) ARGS+=("$a") ;;
  esac
done
if [ -z "$MODE" ]; then
  MODE=$(head -c 16 mode 2> /dev/null | tr -d '[:space:]')
  case "$MODE" in flat | vr) ;; *) MODE=vr ;; esac
  # The app has the file flat-running while it runs in a window and removes it when it quits. Still there: that start
  # crashed, so this one is in VR, where the player can see it.
  if [ "$MODE" = flat ] && [ -e flat-running ]; then
    echo "mode: the last start in a window didn't quit cleanly, so VR this once"
    MODE=vr
  fi
fi
rm -f flat-running
echo "mode: $MODE"
# With the first the app keeps mode, flat-running and out-of-memory up to date, with the second in this folder.
export AZAHARFRAME_MODE=$MODE AZAHARFRAME_HOME=$DATA

if [ "$FRAME" != 1 ]; then # a PC: nothing below is for it
  exec "$PROGRAM" "--$MODE" "${ARGS[@]}"
fi

# In VR the controllers come through OpenXR, in a window through Steam Input as a gamepad. The app's settings have a profile
# for each: this adds the gamepad's when it's missing and picks the one for the mode. The profiles themselves stay as they are.
"$PROGRAM" --frame-input-profile "$CONF" "$MODE" || echo "couldn't pick the controls' profile (see above)"

# Valve's layer foveates the app's own passes too, over the foveation the app does itself.
if [ "${AZAHARFRAME_FDM:-}" = 1 ]; then unset DISABLE_VULKAN_FDM_INJECTION_LAYER; else export DISABLE_VULKAN_FDM_INJECTION_LAYER=1; fi

# SteamVR's OpenXR runtime, when none is set up.
if [ -z "$XR_RUNTIME_JSON" ] && [ ! -e "$HOME/.config/openxr/1/active_runtime.json" ] && [ -e /opt/steamvr/steamxr_linuxarm64.json ]; then
  export XR_RUNTIME_JSON=/opt/steamvr/steamxr_linuxarm64.json
fi

# SteamVR's settings for this entry, each start, since a change there would be felt as judder: 120 Hz, the game's 60 frames
# on every other refresh, no throttling and no motion smoothing.
HZ=${AZAHARFRAME_REFRESH_HZ:-120}
case "$HZ" in 90 | 120) ;; *) HZ=120 ;; esac
VRCMD=${AZAHARFRAME_VRCMD:-/opt/steamvr/bin/linuxarm64/vrcmd}
case "${SteamAppId:-}" in
  '' | *[!0-9]*) ;;
  *) if [ -x "$VRCMD" ]; then
       for kv in preferredRefreshRate=$HZ framesToThrottle=0 additionalFramesToPredict=0 motionSmoothingOverride=2; do
         "$VRCMD" --set-settings-int "steam.app.$SteamAppId.${kv%=*}" "${kv#*=}" > /dev/null 2>&1 || echo "couldn't set SteamVR's ${kv%=*}"
       done
     fi ;;
esac

# The mark that says the headset is in use, which my other apps' installers look for. One from before this boot is nobody's.
MARK=${AZAHARFRAME_MARK:-$HOME/.cache/headset-in-use}
MADE_MARK=
BOOT=$(awk '/^btime / {print $2}' /proc/stat 2> /dev/null)
if [ -e "$MARK" ] && [ -n "$BOOT" ] && [ "$(stat -c %Y "$MARK" 2> /dev/null || echo "$BOOT")" -lt "$BOOT" ]; then rm -f "$MARK"; fi
if [ ! -e "$MARK" ] && mkdir -p "$(dirname "$MARK")" && : > "$MARK"; then MADE_MARK=1; fi

# The controllers drawn in VR are SteamVR's own models, so they're made here and not shipped. install.sh does it; this is for
# a start without them. In the background: the next start shows them.
MODELS=$DATA/user/frame-models
if [ ! -f "$MODELS/frame_controller_right.model" ] && [ -d /opt/steamvr/drivers/frame_controller/resources/rendermodels ]; then
  timeout 300 nice -n 19 "$PROGRAM" --frame-controller-models "$MODELS" > "$DATA/frame-models.log" 2>&1 9>&- &
fi

# A memory limit. The Frame's 16 GB are shared by SteamVR, the passthrough and the GPU, and it has no way out of swapping: a
# program that ran away twice froze the headset until it rebooted. In a scope of its own the kernel ends the app instead.
# The limit is 65 % of the memory, or what's free now less 2 GB for SteamVR, whichever is less, and never under 4 GB: a game
# takes about 2.2 GB and writing a save state 0.9 GB more. From 11/12 of it the kernel takes memory back first.
SCOPE=()
SYSTEMD_RUN=${AZAHARFRAME_SYSTEMD_RUN:-systemd-run}
MEMINFO=${AZAHARFRAME_MEMINFO:-/proc/meminfo}
TOTAL_MB=$(awk '/^MemTotal:/ {print int($2 / 1024)}' "$MEMINFO" 2> /dev/null)
FREE_MB=$(awk '/^MemAvailable:/ {print int($2 / 1024)}' "$MEMINFO" 2> /dev/null)
if [ "${AZAHARFRAME_MEMORY_SCOPE:-1}" = 0 ] || [ -z "$TOTAL_MB" ] || [ -z "$FREE_MB" ]; then
  echo "memory: no limit"
else
  MAX_MB=$((TOTAL_MB * 65 / 100))
  [ $((FREE_MB - 2048)) -lt "$MAX_MB" ] && MAX_MB=$((FREE_MB - 2048))
  [ "$MAX_MB" -lt 4096 ] && MAX_MB=4096
  case "${AZAHARFRAME_MEMORY_MAX_MB:-}" in '' | *[!0-9]*) ;; *) MAX_MB=$AZAHARFRAME_MEMORY_MAX_MB ;; esac
  UNIT=uprising-vr-$$
  # A trial first: systemd-run's own failure and the app's exit status look the same.
  if "$SYSTEMD_RUN" --user --scope --quiet --collect -p MemoryMax=256M true; then
    # Not --collect here: a scope the kernel ended stays until its result is read below.
    SCOPE=("$SYSTEMD_RUN" --user --scope --quiet --unit="$UNIT" --description="Uprising VR"
           -p MemoryHigh="$((MAX_MB - MAX_MB / 12))M" -p MemoryMax="${MAX_MB}M" -p MemorySwapMax=2048M --)
    echo "memory: at most $MAX_MB MiB ($FREE_MB of $TOTAL_MB MiB free now), 2048 MiB of swap"
  else
    echo "memory: no limit, systemd-run failed (see above)"
  fi
fi

# Not exec: the mark has to go again. Steam's signal to stop goes on to the app.
"${SCOPE[@]}" "$PROGRAM" "--$MODE" "${ARGS[@]}" &
PID=$!
trap 'kill -TERM "$PID" 2> /dev/null' TERM INT HUP
rc=0
while kill -0 "$PID" 2> /dev/null; do # a signal ends wait before the app is gone
  wait "$PID"
  rc=$?
done
trap - TERM INT HUP
[ -n "$MADE_MARK" ] && rm -f "$MARK"
echo "exit status $rc"
if [ ${#SCOPE[@]} -gt 0 ]; then
  RESULT=$(systemctl --user show -p Result --value "$UNIT.scope" 2> /dev/null)
  systemctl --user reset-failed "$UNIT.scope" > /dev/null 2>&1
  if [ "$RESULT" = oom-kill ]; then
    echo "out of memory: ended at its limit of $MAX_MB MiB"
    echo "$MAX_MB" > out-of-memory # the next start says so
  fi
fi
exit $rc
