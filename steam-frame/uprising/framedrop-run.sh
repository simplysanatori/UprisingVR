#!/bin/sh
# run.sh of the FrameDrop zip: what FrameDrop's library entry starts. The first time, and again whenever
# the folder's VERSION differs from the one installed last, it runs ./install.sh for the files only (no
# second Steam entry), then starts the installed uprising-vr.sh. From Azahar VR's
# steam-frame/framedrop-run.sh. Saves and settings stay in ~/.local/share/UprisingVR.
#   FRAMEDROP_RUN_DRY=1   install if needed, print what it would start, and stop
cd "$(dirname "$0")" || exit 1
HERE=$(pwd)
VERSION=$(head -n 1 VERSION 2> /dev/null | tr -d '\r' | sed 's/^[[:space:]]*//; s/[[:space:]]*$//')
[ -n "$VERSION" ] || VERSION=unknown
STATE=${XDG_STATE_HOME:-$HOME/.local/state}/framedrop-uprising-vr
LOG=$STATE/install.log
mkdir -p "$STATE" 2> /dev/null
LAUNCHER=$HOME/Games/UprisingVR/app/uprising-vr.sh

# A FrameDrop unpack can lose the executable bits; give them back to programs and scripts.
find "$HERE" -type f -exec sh -c '
for p do
    case "$(head -c 4 "$p" 2> /dev/null | tr -d "\177\000")" in
        ELF | "#!"*) chmod a+x "$p" 2> /dev/null ;;
    esac
done' sh {} +

if [ ! -x "$LAUNCHER" ] || [ "$(cat "$STATE/installed-version" 2> /dev/null)" != "$VERSION" ]; then
    echo "Uprising VR $VERSION: installing (log: $LOG)"
    {
        echo "== $(date '+%Y-%m-%d %H:%M:%S') run.sh: install.sh from $HERE"
        UPRISINGVR_OWN_ENTRY=1 bash ./install.sh < /dev/null
    } >> "$LOG" 2>&1
    rc=$?
    if [ "$rc" = 0 ]; then
        printf '%s\n' "$VERSION" > "$STATE/installed-version"
    else
        echo "Uprising VR: the installer failed (exit $rc); last lines of $LOG:" >&2
        tail -n 8 "$LOG" >&2
        [ -x "$LAUNCHER" ] || exit "$rc"
        echo "Uprising VR: starting the version that was installed before." >&2
    fi
fi

[ -x "$LAUNCHER" ] || { echo "Uprising VR: $LAUNCHER is missing" >&2; exit 1; }
if [ -n "$FRAMEDROP_RUN_DRY" ]; then echo "would start: $LAUNCHER $*"; exit 0; fi
exec "$LAUNCHER" "$@"
