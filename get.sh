#!/usr/bin/env bash
# Install (or update) LinuxDiskInfo for this user, from the newest release (x86_64, Qt 6.11 or newer, no sudo):
#   curl -fsSL https://raw.githubusercontent.com/kupecjan1980-pixel/linuxdiskinfo/main/get.sh | bash
# Remove: the same with `| bash -s -- --remove`. The app updates itself afterwards.
set -euo pipefail
REPO=kupecjan1980-pixel/linuxdiskinfo
BIN="$HOME/.local/bin/linuxdiskinfo"
ICON="$HOME/.local/share/icons/hicolor/scalable/apps/linuxdiskinfo.svg"
ENTRY="$HOME/.local/share/applications/linuxdiskinfo.desktop"
if [ "${1:-}" = --remove ]; then
    rm -f "$BIN" "$ICON" "$ENTRY"
    echo "Removed."
    exit 0
fi
[ "$(uname -m)" = x86_64 ] || { echo "There are only x86_64 builds."; exit 1; }
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
# The tag from where releases/latest leads, not the API (60 requests an hour for a whole home network).
TAG=$(curl -fsSI "https://github.com/$REPO/releases/latest" | tr -d '\r' | sed -n 's|^[Ll]ocation: .*/releases/tag/\(v[0-9.]*\)$|\1|p')
[ -n "$TAG" ] || { echo "Could not find the newest release on GitHub."; exit 1; }
# Each build needs at least the Qt it is named after: try from the newest down and keep the first that starts.
OK=
for QT in 6.14 6.13 6.12 6.11; do
    curl -fsSL -o "$TMP/app" "https://github.com/$REPO/releases/download/$TAG/linuxdiskinfo-x86_64-qt$QT" 2>/dev/null || continue
    chmod +x "$TMP/app"
    if "$TMP/app" --version >/dev/null 2>&1; then OK=$QT; break; fi
done
[ -n "$OK" ] || { echo "No build of $TAG starts here: it needs Qt 6.11 or newer (qt6-qtbase, qt6-qtdeclarative)."; exit 1; }
RAW="https://raw.githubusercontent.com/$REPO/$TAG/pkgbuild"
curl -fsSL -o "$TMP/icon" "$RAW/linuxdiskinfo.svg"
curl -fsSL -o "$TMP/entry" "$RAW/linuxdiskinfo.desktop"
install -Dm755 "$TMP/app" "$BIN.new" && mv -f "$BIN.new" "$BIN"
install -Dm644 "$TMP/icon" "$ICON"
mkdir -p "$(dirname "$ENTRY")"
sed "s|^Exec=linuxdiskinfo|Exec=$BIN|" "$TMP/entry" > "$ENTRY"
update-desktop-database "$(dirname "$ENTRY")" 2>/dev/null || true
echo "Installed $("$BIN" --version) (Qt $OK build). It is in the app launcher."
