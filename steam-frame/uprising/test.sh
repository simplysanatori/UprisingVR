#!/bin/bash
# Tests uprising-vr.sh, install.sh and uninstall.sh on the desktop, in made-up home folders beside a made-up Azahar VR, with
# stand-ins for Steam (test/mock-steam-cef.py on a free port), vrcmd, systemd-run and pgrep.
#   steam-frame/uprising/test.sh PROGRAM    a uprising-vr this machine can run: it does install.sh's steps with Steam
set -u
HERE=$(cd "$(dirname "$0")" && pwd)
PROGRAM=$(readlink -f "${1:?usage: $0 PROGRAM}")
T=$(mktemp -d)
CEF=
trap '[ -z "$CEF" ] || kill "$CEF" 2> /dev/null; rm -rf "$T"' EXIT
FAILED=0
check() { # check WHAT COMMAND...
  local what=$1
  shift
  if "$@" > /dev/null 2>&1; then echo "ok    $what"; else echo "FAILED $what"; FAILED=1; fi
}
no() { ! "$@"; }
snapshot() { (cd "$1" && find . -printf '%p %y %s %T@ %l\n' | sort; find . -type f -exec sha256sum {} + 2> /dev/null | sort) | sha256sum; }

# --- the stand-ins
mkdir -p "$T/bin" "$T/home"
printf '#!/bin/sh\n[ -e "%s/game-runs" ]\n' "$T" > "$T/bin/pgrep"
printf '#!/bin/sh\necho "$*" >> "%s/vrcmd.log"\n' "$T" > "$T/vrcmd"
cat > "$T/systemd-run" << EOF
#!/bin/bash
echo "\$*" >> "$T/scope.log"
while [ "\$1" != -- ] && [ "\$1" != true ]; do shift; done
[ "\$1" = -- ] && shift
exec "\$@"
EOF
printf '#!/bin/sh\n:\n' > "$T/bin/systemctl"
cat > "$T/app" << EOF
#!/bin/bash
# The script's look for an open copy: not a start, so not in app.log.
if [ "\$1" = --second-start ]; then [ -e "$T/open" ] && exit 3; exit 0; fi
echo "app \$* hz=\${AZAHARFRAME_REFRESH_HZ:-} evil=\${EVIL:-} ld=\${LD_LIBRARY_PATH:-} fdm=\${DISABLE_VULKAN_FDM_INJECTION_LAYER:-} class=\${RESOURCE_NAME:-} mark=\$([ -e "$T/mark" ] && echo yes) mode=\${AZAHARFRAME_MODE:-} in=\${AZAHARFRAME_HOME:-}" >> "$T/app.log"
[ "\$1" = --frame-input-profile ] && exit 0
exit 7
EOF
chmod +x "$T"/{bin/*,vrcmd,systemd-run,app}
export PATH="$T/bin:$PATH" HOME="$T/home" AZAHARFRAME_VRCMD="$T/vrcmd" AZAHARFRAME_VRSERVER_RUNNING=0
export QT_QPA_PLATFORM=offscreen
unset XDG_DATA_HOME XDG_CONFIG_HOME XDG_CACHE_HOME
unset "${!AZAHARFRAME_MEMORY@}"
python3 -I "$HERE/../test/mock-steam-cef.py" 0 "$T/steam.json" "$T/steam.log" &
CEF=$!
for _ in $(seq 50); do [ -s "$T/steam.json.port" ] && break; sleep .1; done
PORT=$(cat "$T/steam.json.port")
export AZAHARFRAME_CEF_PORT=$PORT
entries() { python3 -I -c 'import json, sys; s = json.load(open(sys.argv[1]))["shortcuts"]; print(eval(sys.argv[2], {"s": s, "names": sorted(v["name"] for v in s.values()), "u": next((v for v in s.values() if v["name"] == "Uprising VR"), {})}))' "$T/steam.json" "$1"; }

# --- the package and Azahar VR
P=$T/package
mkdir -p "$P"
cp -r "$HERE"/{uprising-vr.sh,install.sh,uninstall.sh,art} "$HERE/../shaders" "$HERE/../../LICENSE.txt" "$P/"
cp "$PROGRAM" "$P/uprising-vr"
echo 1 > "$P/VERSION"
A=$HOME/.local/share/AzaharFrame
mkdir -p "$A/user" "$HOME/Games/AzaharFrame/app" "$HOME/Games/UprisingVR" "$HOME/.config/openvr/config" "$HOME/.local/share/icons/hicolor/64x64/apps" "$HOME/.local/share/applications"
echo save > "$A/user/save"
echo app > "$HOME/Games/AzaharFrame/app/azahar"
echo icon > "$HOME/.local/share/icons/hicolor/64x64/apps/azaharframe.png"
echo desktop > "$HOME/.local/share/applications/azaharframe.desktop"
echo game > "$HOME/Games/UprisingVR/game.3ds"
echo "{\"other\":1,\"manifest_paths\":[\"$HOME/Games/AzaharFrame/app/azaharframe.vrmanifest\"]}" > "$HOME/.config/openvr/config/appconfig.json"
echo '{"shortcuts": {"3000000001": {"name": "Azahar for Frame", "exe": "\"x\"", "start": "\"y\"", "opts": "", "art": {}}}}' > "$T/steam.json"
AZAHAR=("$A" "$HOME/Games/AzaharFrame" "$HOME/.local/share/icons/hicolor/64x64/apps/azaharframe.png" "$HOME/.local/share/applications/azaharframe.desktop")
azahar() { for f in "${AZAHAR[@]}"; do find "$f" -type f -exec sha256sum {} +; done; entries '[v for v in s.values() if v["name"] == "Azahar for Frame"]'; }
AZAHAR_BEFORE=$(azahar)
APP=$HOME/Games/UprisingVR/app
ICON=$HOME/.local/share/icons/hicolor/512x512/apps/uprising-vr.png
CONFIG=$HOME/.config/openvr/config/appconfig.json

echo "== install"
BEFORE=$(snapshot "$HOME")
STEAM_BEFORE=$(cat "$T/steam.json")
"$P/install.sh" --dry-run > "$T/dry.txt" 2>&1
check "dry run: exit 0" test $? = 0
check "dry run: nothing changed" test "$BEFORE$STEAM_BEFORE" = "$(snapshot "$HOME")$(cat "$T/steam.json")"
check "dry run: no call to Steam or SteamVR" test ! -e "$T/steam.log" -a ! -e "$T/vrcmd.log"
check "dry run: says the steps" grep -q 'would copy the package to .*UprisingVR/app' "$T/dry.txt"
check "dry run: says the entry" grep -q 'AddShortcut' "$T/dry.txt"

touch "$T/game-runs"
"$P/install.sh" > /dev/null 2>&1
check "a game runs: stops" test $? = 1 -a ! -e "$APP"
rm "$T/game-runs"

AZAHARFRAME_CEF_PORT=1 "$P/install.sh" > "$T/out.txt" 2>&1
check "Steam closed: the files, exit 0" test $? = 0 -a -x "$APP/uprising-vr.sh"
check "Steam closed: says so" grep -q "Steam can't be reached" "$T/out.txt"

"$P/install.sh" > "$T/out.txt" 2>&1 || cat "$T/out.txt"
check "one entry of its own" test "$(entries names)" = "['Azahar for Frame', 'Uprising VR']"
check "the entry runs our script" test "$(entries 'u["exe"]')" = "\"$APP/uprising-vr.sh\""
check "the entry's art and icon" test "$(entries 'sorted(u["art"]), u["icon"]')" = "(['0', '1', '2', '3'], '$APP/art/icon.png')"
check "the icon" cmp "$ICON" "$HERE/art/icon.png"
check "SteamVR knows both apps" python3 -I -c 'import json, sys; c = json.load(open(sys.argv[1])); assert c["other"] == 1 and [p.split("/")[-1] for p in c["manifest_paths"]] == ["azaharframe.vrmanifest", "uprising-vr.vrmanifest"]' "$CONFIG"
check "SteamVR's file is there" test -f "$APP/uprising-vr.vrmanifest"
check "120 Hz" grep -q 'steam.app.[0-9]*.preferredRefreshRate 120' "$T/vrcmd.log"
check "Azahar VR: untouched" test "$AZAHAR_BEFORE" = "$(azahar)"

ID=$(entries 'next(k for k, v in s.items() if v["name"] == "Uprising VR")')
echo mine > "$HOME/.local/share/UprisingVR/user/shaders/crt-pi.slang"
echo save > "$HOME/.local/share/UprisingVR/user/save"
touch "$APP/stale"
echo 2 > "$P/VERSION"
"$P/install.sh" > /dev/null 2>&1
check "update: the same entry" test "$(entries names)$(entries 'next(k for k, v in s.items() if v["name"] == "Uprising VR")')" = "['Azahar for Frame', 'Uprising VR']$ID"
check "update: the new files, no old ones" test "$(cat "$APP/VERSION")" = 2 -a ! -e "$APP/stale" -a ! -e "$APP.old" -a ! -e "$APP.new"
check "update: the player's files stay" test "$(cat "$HOME/.local/share/UprisingVR/user/shaders/crt-pi.slang" "$HOME/.local/share/UprisingVR/user/save" "$HOME/Games/UprisingVR/game.3ds" | tr '\n' ' ')" = "mine save game "
AZAHARFRAME_CEF_PORT=1 "$P/install.sh" > /dev/null 2>&1
check "update, Steam closed: SteamVR's file stays" test -f "$APP/uprising-vr.vrmanifest"
mv "$APP" "$APP.old"
UPRISINGVR_SKIP_STEAM=1 "$APP.old/install.sh" > /dev/null 2>&1
check "cut off between the renames: whole again" test -x "$APP/uprising-vr" -a ! -e "$APP.old"
cp -R "$P" "$APP.new"
BEFORE=$(snapshot "$APP.new")
"$APP.new/install.sh" > /dev/null 2> "$T/err.txt"
check "from what a cut-off install left: stops, deletes nothing" test $? = 1 -a -s "$T/err.txt" -a -x "$APP/uprising-vr" -a "$BEFORE" = "$(snapshot "$APP.new")"
rm -rf "$APP.new"
"$APP/install.sh" > /dev/null 2>&1
check "from its own folder" test $? = 0 -a -x "$APP/uprising-vr"

echo "== the launch script"
export AZAHARFRAME_SYSTEMD_RUN="$T/systemd-run" AZAHARFRAME_MEMINFO="$T/meminfo" AZAHARFRAME_MARK="$T/mark" UPRISINGVR_PROGRAM="$T/app"
D=$HOME/.local/share/UprisingVR
rm -rf "$D/user/config"
mem() { printf 'MemTotal: %d kB\nMemAvailable: %d kB\n' $(($1 * 1024)) $(($2 * 1024)) > "$T/meminfo"; }
start() { : > "$T/app.log"; : > "$T/scope.log"; "$APP/uprising-vr.sh" "$@"; }
mem 15000 14000
: > "$T/vrcmd.log"
UPRISINGVR_FRAME=1 LD_LIBRARY_PATH=/x SteamAppId=42 start --
check "the app's exit status" test $? = 7
check "in VR, without Steam's libraries, with our class and mark" grep -q '^app --vr -- hz= evil= ld= fdm=1 class=uprising-vr mark=yes mode=vr in='"$D"'$' "$T/app.log"
check "the mark is gone" test ! -e "$T/mark"
check "the controls' profile" grep -q "^app --frame-input-profile $D/user/config/qt-config.ini vr" "$T/app.log"
check "Custom Textures on" grep -qx 'custom_textures=true' "$D/user/config/qt-config.ini"
check "memory: 65 %" grep -q -- '--unit=uprising-vr-[0-9]* .*MemoryHigh=8938M -p MemoryMax=9750M -p MemorySwapMax=2048M' "$T/scope.log"
check "SteamVR's settings" grep -qx -- '--set-settings-int steam.app.42.preferredRefreshRate 120' "$T/vrcmd.log"
mem 15000 8000
UPRISINGVR_FRAME=1 start
check "memory: what's free less 2 GB" grep -q 'MemoryMax=5952M' "$T/scope.log"
mem 15000 3000
UPRISINGVR_FRAME=1 start
check "memory: never under 4 GB" grep -q 'MemoryMax=4096M' "$T/scope.log"
printf 'AZAHARFRAME_REFRESH_HZ=90\nEVIL=1\nAZAHARFRAME_MEMORY_SCOPE=0\nAZAHARFRAME_FDM=$(touch %s/ran)\n' "$T" > "$D/session.env"
echo flat > "$D/mode"
touch "$T/mark"
SteamAppId=42 UPRISINGVR_FRAME=1 start "/a game.3ds"
check "session.env: only its names, never run" test "$(grep -c 'hz=90 evil= ' "$T/app.log")" = 2 -a ! -e "$T/ran" -a ! -s "$T/scope.log"
check "the mode it was in last, and the game" grep -q '^app --flat /a game.3ds ' "$T/app.log"
check "90 Hz" grep -q 'steam.app.42.preferredRefreshRate 90' "$T/vrcmd.log"
check "somebody else's mark stays" test -e "$T/mark"
rm "$D/session.env" "$T/mark"
touch "$D/flat-running"
UPRISINGVR_FRAME=1 start
check "after a crash in a window: VR once" grep -q '^app --vr ' "$T/app.log"
UPRISINGVR_FRAME=1 start --flat
check "--flat" grep -q '^app --flat ' "$T/app.log"
: > "$T/vrcmd.log"
UPRISINGVR_FRAME=0 SteamAppId=42 start --vr
check "a PC: only the app" test $? = 7 -a "$(wc -l < "$T/app.log")" = 1 -a ! -s "$T/scope.log" -a ! -s "$T/vrcmd.log"
echo vr > "$D/mode"
echo log > "$D/launch.log"
echo old > "$D/launch.log.prev"
touch "$D/flat-running" "$T/open"
BEFORE=$(snapshot "$D/user/config")$(cat "$D/launch.log" "$D/launch.log.prev" "$D/mode")
: > "$T/vrcmd.log"
UPRISINGVR_FRAME=1 SteamAppId=42 start --flat
check "a copy is open: status 3, no start, no profile" test $? = 3 -a ! -s "$T/app.log" -a ! -s "$T/scope.log" -a ! -s "$T/vrcmd.log" -a ! -e "$T/mark"
check "its settings, log and files stay" test "$BEFORE" = "$(snapshot "$D/user/config")$(cat "$D/launch.log" "$D/launch.log.prev" "$D/mode")" -a -e "$D/flat-running"
rm "$T/open"
UPRISINGVR_FRAME=1 start
check "after it closed: the usual start" grep -q '^app --frame-input-profile ' "$T/app.log"

# With the real program: two starts at once, one right after a close, and one while a copy is just ending.
unset UPRISINGVR_PROGRAM
REAL=$T/real/UprisingVR
real() { XDG_DATA_HOME=$T/real UPRISINGVR_FRAME=0 timeout 60 "$APP/uprising-vr.sh" --flat; }
open_copy() { XDG_DATA_HOME=$T/real "$PROGRAM" --second-start > /dev/null 2>&1; }
ms() { echo $(($(date +%s%N) / 1000000)); }
S=$(ms)
XDG_DATA_HOME=$T/real "$PROGRAM" --second-start > /dev/null 2>&1
check "nothing open: status 0" test $? = 0
echo "      (looked in $(($(ms) - S)) ms)"
real > "$T/one.out" 2>&1 &
ONE=$!
real > "$T/two.out" 2>&1 &
TWO=$!
FIRST= SECOND=
for _ in $(seq 300); do
  if ! kill -0 $ONE 2> /dev/null; then SECOND=$ONE FIRST=$TWO; break; fi
  if ! kill -0 $TWO 2> /dev/null; then SECOND=$TWO FIRST=$ONE; break; fi
  sleep .1
done
check "two at once: one of them ends" test -n "$SECOND"
if [ -n "$SECOND" ]; then
  wait $SECOND
  check "two at once: with status 3" test $? = 3
  sleep 1
  check "two at once: the other goes on" kill -0 $FIRST
  check "two at once: one start's log" test "$(grep -c '^mode: ' "$REAL/launch.log")" = 1 -a ! -e "$REAL/launch.log.prev"
  touch "$REAL/flat-running"
  BEFORE=$(snapshot "$REAL/user/config")$(cat "$REAL/launch.log")
  S=$(ms)
  real > /dev/null 2>&1
  check "a third: status 3" test $? = 3
  echo "      (done in $(($(ms) - S)) ms)"
  check "a third: nothing of the open copy changed" test "$BEFORE" = "$(snapshot "$REAL/user/config")$(cat "$REAL/launch.log")" -a -e "$REAL/flat-running" -a ! -e "$REAL/launch.log.prev"
  # The script is $FIRST; the app and its page process are under it.
  APPS=$(ps -o pid= --ppid $FIRST)
  for a in $APPS; do APPS="$APPS $(ps -o pid= --ppid "$a")"; done
  kill $APPS
  wait $FIRST
fi
# On the Frame the script stays while the app runs, so only the app's unlock opens the gate for the next start.
on_frame() { XDG_DATA_HOME=$T/real UPRISINGVR_FRAME=1 timeout 60 "$APP/uprising-vr.sh" --flat; }
on_frame > /dev/null 2>&1 &
ONE=$!
sleep 3
S=$(ms)
on_frame > /dev/null 2>&1
check "on the Frame: a second start, status 3, the gate open" test $? = 3 -a $(($(ms) - S)) -lt 10000
echo "      (done in $(($(ms) - S)) ms)"
APPS=$(ps -o pid= --ppid $ONE)
for a in $APPS; do APPS="$APPS $(ps -o pid= --ppid "$a")"; done
for a in $APPS; do APPS="$APPS $(ps -o pid= --ppid "$a")"; done
kill $APPS 2> /dev/null
wait $ONE
S=$(ms)
open_copy
check "right after a close: nothing open" test $? = 0
echo "      (looked in $(($(ms) - S)) ms)"
flock "$REAL/user/uprising-vr.lock" sleep 2 &
sleep .3
S=$(ms)
open_copy
check "a copy that ends within the wait: taken over" test $? = 0 -a $(($(ms) - S)) -ge 1000 -a $(($(ms) - S)) -lt 5000
wait $!

export UPRISINGVR_PROGRAM="$T/app"
mkdir -p "$T/blocked" && : > "$T/blocked/UprisingVR"
XDG_DATA_HOME=$T/blocked UPRISINGVR_FRAME=0 start --flat
check "no folder: the app is started all the same, to say why" grep -q '^app --flat ' "$T/app.log"
check "Azahar VR: untouched" test "$AZAHAR_BEFORE" = "$(azahar)"
unset UPRISINGVR_PROGRAM

echo "== uninstall"
BEFORE=$(snapshot "$HOME")
STEAM_BEFORE=$(cat "$T/steam.json")
"$APP/uninstall.sh" --dry-run --purge > "$T/dry.txt" 2>&1
check "dry run: nothing changed" test "$BEFORE$STEAM_BEFORE" = "$(snapshot "$HOME")$(cat "$T/steam.json")"
"$APP/uninstall.sh" > "$T/out.txt" 2>&1 || cat "$T/out.txt"
check "the entry, the app and the icons are gone" test "$(entries names)" = "['Azahar for Frame']" -a ! -e "$APP" -a ! -e "$ICON" -a ! -e "$HOME/.local/share/applications/uprising-vr.desktop"
check "SteamVR knows only Azahar VR" no grep -q uprising-vr "$CONFIG"
check "saves and the game stay" test -f "$D/user/save" -a -f "$HOME/Games/UprisingVR/game.3ds"
check "Azahar VR: untouched" test "$AZAHAR_BEFORE" = "$(azahar)"
"$P/uninstall.sh" --purge > /dev/null 2>&1
check "--purge: saves gone, the game stays" test ! -e "$D" -a -f "$HOME/Games/UprisingVR/game.3ds"
check "Azahar VR: untouched" test "$AZAHAR_BEFORE" = "$(azahar)"
[ $FAILED = 0 ] && echo "all ok"
exit $FAILED
