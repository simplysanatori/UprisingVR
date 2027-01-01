#!/bin/sh
# Puts Uprising VR, from the folder this is in, into your application menu. Run it again after moving
# the folder.
#   ./add-to-menu.sh [--remove]
here=$(cd "$(dirname "$0")" && pwd)
data=${XDG_DATA_HOME:-$HOME/.local/share}
entry=$data/applications/uprising-vr.desktop
icon=$data/icons/hicolor/256x256/apps/uprising-vr.png
case "${1:-}" in
  --remove) rm -f "$entry" "$icon"; echo "Removed from the application menu."; exit 0 ;;
  '') ;;
  *) echo "usage: $0 [--remove]" >&2; exit 2 ;;
esac
mkdir -p "$data/applications" "$(dirname "$icon")" || exit 1
cp "$here/art/icon-256.png" "$icon" || exit 1
# the path as a desktop entry wants it: quoted, with \ before \ " ` $ and every \ doubled
run=$(printf '%s' "$here/uprising-vr.sh" | sed -e 's/[\\"`$]/\\\\&/g' -e 's/%/%%/g')
while IFS= read -r line; do
  case "$line" in
    Exec=*) printf 'Exec="%s"\n' "$run" ;;
    *) printf '%s\n' "$line" ;;
  esac
done < "$here/uprising-vr.desktop" > "$entry" || exit 1
echo "Uprising VR is in the application menu."
