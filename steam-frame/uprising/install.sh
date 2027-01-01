#!/bin/bash
# Installs Uprising VR on the Steam Frame: the unpacked package this is in goes to ~/Games/UprisingVR/app, with a Steam entry
# of its own ("Uprising VR"). Run it again for a new version: the entry and everything of the player's stay.
#   ./install.sh [--dry-run]
# --dry-run prints each step and changes nothing.
# It touches nothing of Azahar VR's, and stops when a game runs. Without Steam it installs the files and says so.
#
# UPRISINGVR_OWN_ENTRY=1 (framedrop-run.sh): files only, started by an entry that somebody else made.
# For tests: UPRISINGVR_SKIP_STEAM=1 (files only), AZAHARFRAME_CEF_PORT (Steam's port, 8080), AZAHARFRAME_VRCMD.
set -e
HERE=$(cd "$(dirname "$0")" && pwd -P)
GAMES=$HOME/Games/UprisingVR # the player's game goes here, so an update must never empty it
APP=$GAMES/app
DATA=${XDG_DATA_HOME:-$HOME/.local/share}/UprisingVR
NAME="Uprising VR"
VRCMD=${AZAHARFRAME_VRCMD:-/opt/steamvr/bin/linuxarm64/vrcmd}
DRY=
case "${1:-}" in
  '') ;;
  --dry-run) DRY=1 ;;
  *) sed -n '2,/^set -e/p' "$0" | sed '$d; s/^# \{0,1\}//'; exit 2 ;;
esac
say() { echo "${DRY:+[dry run] would }$*"; }
act() { if [ -n "$DRY" ]; then echo "[dry run] would run: $*"; else "$@"; fi; }

if [ "$HERE" = "$(readlink -m "$APP.new")" ]; then # it's emptied below, before the copy
  echo "$HERE is left from an install that was cut off. Run install.sh from the folder you unpacked." >&2
  exit 1
fi
for f in uprising-vr uprising-vr.sh uninstall.sh VERSION LICENSE.txt art/icon.png; do
  [ -f "$HERE/$f" ] || { echo "$HERE isn't the unpacked package: no $f" >&2; exit 1; }
done
# From an entry of somebody else's (FrameDrop's), Steam runs that entry itself: only the app counts then.
GAME='AppId='
[ -z "${UPRISINGVR_OWN_ENTRY:-}" ] || GAME="^$APP/uprising-vr"
if pgrep -f "$GAME" > /dev/null 2>&1 || pgrep -f "^$APP/uprising-vr" > /dev/null 2>&1; then
  echo "A game is running. Quit it and run install.sh again." >&2
  [ -n "$DRY" ] || exit 1
fi

# The files: a whole new folder beside the old one, then the two change places. Cut off, the old one is still there, or is
# app.old and comes back here.
if [ ! -e "$APP" ] && [ -e "$APP.old" ]; then act mv "$APP.old" "$APP"; fi
if [ "$HERE" != "$(readlink -m "$APP")" ]; then
  say "copy the package to $APP"
  if [ -z "$DRY" ]; then
    mkdir -p "$GAMES"
    rm -rf "$APP.new"
    cp -R "$HERE" "$APP.new"
    # SteamVR's file for the entry, which only a reachable Steam writes again
    if [ -f "$APP/uprising-vr.vrmanifest" ]; then cp -p "$APP/uprising-vr.vrmanifest" "$APP.new/"; fi
    chmod +x "$APP.new"/{uprising-vr,uprising-vr.sh,install.sh,uninstall.sh}
    sync -f "$APP.new"
    rm -rf "$APP.old"
    if [ -e "$APP" ]; then mv "$APP" "$APP.old"; fi
    mv "$APP.new" "$APP"
    rm -rf "$APP.old"
  fi
fi
RUN=$APP/uprising-vr # does the steps with Steam; in a dry run the package's own
[ -z "$DRY" ] || RUN=$HERE/uprising-vr

MISSING=$(ldd "$RUN" 2> /dev/null | grep 'not found' || true)
[ -z "$MISSING" ] || echo "warning: this system lacks libraries the app needs:
$MISSING"

act mkdir -p "$DATA/user/shaders"
for f in "$HERE"/shaders/*.slang "$HERE"/shaders/*.slangp; do # the starting set; the player's own changes stay
  to=$DATA/user/shaders/$(basename "$f")
  if [ -f "$f" ] && [ ! -e "$to" ]; then act cp "$f" "$to"; fi
done
# The controllers drawn in VR, from SteamVR's own models: Valve's, so not in the package.
if [ -f "$DATA/user/frame-models/frame_controller_right.model" ]; then
  echo "controller models: already there"
elif [ -d /opt/steamvr/drivers/frame_controller/resources/rendermodels ]; then
  act timeout 300 "$RUN" --frame-controller-models "$DATA/user/frame-models" || echo "warning: no controller models, VR shows only their beams"
fi

done_with_files() {
  if [ -n "$DRY" ]; then echo "[dry run] done, nothing was changed"; else
    echo "Uprising VR $(head -n 1 "$APP/VERSION") is in $APP. Saves and settings are in $DATA/user."
    echo "Put your game in $GAMES."
  fi
  echo "$1"
  exit 0
}
[ -z "${UPRISINGVR_OWN_ENTRY:-}" ] || done_with_files "No Steam entry of its own: this one starts it."
[ -z "${UPRISINGVR_SKIP_STEAM:-}" ] || done_with_files "Steam was left alone (UPRISINGVR_SKIP_STEAM)."

# The Steam entry, found by its exact name. Steam gives it its number.
STEAM=("$RUN" --frame-steam-shortcut)
if [ -n "$DRY" ]; then
  APPID=2147483648 # stands in for it, the smallest one there is
  echo "[dry run] looking for the entry, then an update of it, or a new one when there's none:"
  "${STEAM[@]}" find "$NAME" --dry-run
  "${STEAM[@]}" update "$APPID" "$APP/uprising-vr.sh" "$APP" --dry-run
  "${STEAM[@]}" add "$NAME" "$APP/uprising-vr.sh" "$APP" --dry-run
else
  # No answer isn't "no such entry": a second one would be made.
  APPID=$("${STEAM[@]}" find "$NAME" 2> /dev/null) || done_with_files "Steam can't be reached, so it has no entry yet. Run install.sh again with Steam open."
  case "$APPID" in
    0) APPID=$("${STEAM[@]}" add "$NAME" "$APP/uprising-vr.sh" "$APP" 2> /dev/null || echo 0) ;;
    *[!0-9]* | '') ;;
    *) "${STEAM[@]}" update "$APPID" "$APP/uprising-vr.sh" "$APP" > /dev/null ;;
  esac
  case "$APPID" in 0 | '' | *[!0-9]*) done_with_files "Steam didn't make the entry. Run install.sh again." ;; esac
fi

"$RUN" --frame-steam-art "$APPID" "$([ -n "$DRY" ] && echo "$HERE" || echo "$APP")/art" ${DRY:+--dry-run} || echo "note: the entry has no art yet, run install.sh again"
"$RUN" --frame-dock-icon install "$APP" --appid "$APPID" --art "$HERE/art" ${DRY:+--dry-run} || echo "note: SteamVR's dock has no icon yet, run install.sh again"
# uprising-vr.sh sets these at each start too, with the reasons.
for kv in preferredRefreshRate=120 framesToThrottle=0 additionalFramesToPredict=0 motionSmoothingOverride=2; do
  if [ -n "$DRY" ]; then
    act "$VRCMD" --set-settings-int "steam.app.$APPID.${kv%=*}" "${kv#*=}"
  elif [ -x "$VRCMD" ]; then
    "$VRCMD" --set-settings-int "steam.app.$APPID.${kv%=*}" "${kv#*=}" > /dev/null 2>&1 || echo "note: couldn't set SteamVR's ${kv%=*} now, the next start does"
  fi
done
done_with_files "Steam entry: $NAME (appid $APPID)."
