#!/bin/bash
# Removes Uprising VR from the Steam Frame: its Steam entry, its icons and ~/Games/UprisingVR/app.
#   ./uninstall.sh [--dry-run] [--purge]
# Saves, settings and texture packs in ~/.local/share/UprisingVR stay, unless --purge says otherwise. The game's file in
# ~/Games/UprisingVR always stays, and so does everything of Azahar VR's.
# For tests: UPRISINGVR_SKIP_STEAM and AZAHARFRAME_CEF_PORT as in install.sh.
set -e
APP=$HOME/Games/UprisingVR/app
DATA=${XDG_DATA_HOME:-$HOME/.local/share}/UprisingVR
NAME="Uprising VR"
DRY=
PURGE=
for a in "$@"; do
  case "$a" in
    --dry-run) DRY=1 ;;
    --purge) PURGE=1 ;;
    *) sed -n '2,/^set -e/p' "$0" | sed '$d; s/^# \{0,1\}//'; exit 2 ;;
  esac
done
act() { if [ -n "$DRY" ]; then echo "[dry run] would run: $*"; else "$@"; fi; }
case "$HOME" in /?*) ;; *) echo "no home folder" >&2; exit 1 ;; esac
if pgrep -f 'AppId=' > /dev/null 2>&1 || pgrep -f "^$APP/uprising-vr" > /dev/null 2>&1; then
  echo "A game is running. Quit it and run uninstall.sh again." >&2
  [ -n "$DRY" ] || exit 1
fi

RUN=$APP/uprising-vr
[ -x "$RUN" ] || RUN=$(cd "$(dirname "$0")" && pwd -P)/uprising-vr
if [ -n "${UPRISINGVR_SKIP_STEAM:-}" ]; then
  echo "Steam was left alone (UPRISINGVR_SKIP_STEAM)."
elif [ -x "$RUN" ]; then
  "$RUN" --frame-steam-shortcut remove-named "$NAME" ${DRY:+--dry-run} || echo "Steam can't be reached, so its entry stays: remove it in Steam."
  "$RUN" --frame-dock-icon remove "$APP" ${DRY:+--dry-run} || echo "note: the icons stayed (see above)"
else
  echo "The program is gone, so Steam's entry stays: remove it in Steam."
fi
for f in "$APP" "$APP.new" "$APP.old"; do # last: this may run from it
  if [ -e "$f" ]; then act rm -rf "$f"; fi
done
if [ -n "$PURGE" ]; then
  act rm -rf "$DATA"
  [ -n "$DRY" ] || echo "Saves and settings are gone too."
else
  echo "Saves and settings stay in $DATA."
fi
