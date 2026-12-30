#!/bin/bash
# Augustus Imperium – Update für macOS.
# Lädt die neueste Version aus dem GitHub-Release "latest" und ersetzt die installierte App.
# Doppelklicken (beim ersten Mal: Rechtsklick → Öffnen).

REPO="eliakuster6/augustus-imperium"
ASSET="augustus-imperium-mac.dmg"
MARKER="$HOME/Library/Application Support/augustus-imperium-version"

fail() {
    echo
    echo "FEHLER: $1"
    echo
    read -r -p "Enter drücken zum Schließen …"
    exit 1
}

echo "=== Augustus Imperium aktualisieren ==="
echo

URL="https://github.com/$REPO/releases/download/latest/$ASSET"
API="https://api.github.com/repos/$REPO/releases/tags/latest"

# 1. Gibt es eine neue Version? (Das Repo ist öffentlich: kein GitHub-Konto nötig.)
RELEASE="$(curl -fsSL -H "Accept: application/vnd.github+json" "$API")" || fail "GitHub ist nicht erreichbar. Besteht eine Internetverbindung?"
# macOS bringt kein jq mit, aber JavaScript über osascript
REMOTE_ID="$(osascript -l JavaScript -e '
function run(argv) {
    var assets = JSON.parse(argv[0]).assets || [];
    for (var i = 0; i < assets.length; i++) {
        if (assets[i].name === argv[1]) { return assets[i].updated_at; }
    }
    return "";
}' "$RELEASE" "$ASSET" 2>/dev/null)"
[ -n "$REMOTE_ID" ] || fail "Im Release 'latest' wurde keine Mac-Version gefunden."

# Installierte App finden
APP=""
for candidate in /Applications/augustus.app "$HOME/Applications/augustus.app"; do
    if [ -d "$candidate" ]; then APP="$candidate"; break; fi
done
if [ -z "$APP" ]; then
    if [ -w /Applications ]; then APP=/Applications/augustus.app; else APP="$HOME/Applications/augustus.app"; fi
fi

if [ -d "$APP" ] && [ -f "$MARKER" ] && [ "$(cat "$MARKER")" = "$REMOTE_ID" ] && [ "$1" != "--force" ]; then
    echo "Augustus ist schon auf dem neuesten Stand (Version vom $REMOTE_ID)."
    echo
    read -r -p "Enter drücken zum Schließen …"
    exit 0
fi

# 2. Augustus darf nicht laufen
while pgrep -x augustus >/dev/null 2>&1; do
    read -r -p "Augustus läuft noch. Bitte beenden und dann Enter drücken …"
done

# 3. Herunterladen
TMP="$(mktemp -d)"
cleanup() {
    [ -d "$TMP/mnt" ] && hdiutil detach "$TMP/mnt" -quiet >/dev/null 2>&1
    rm -rf "$TMP"
}
trap cleanup EXIT

echo "Lade die neueste Version herunter …"
curl -fL --progress-bar -o "$TMP/$ASSET" "$URL" || fail "Download fehlgeschlagen."

# 4. Installieren
mkdir "$TMP/mnt"
hdiutil attach "$TMP/$ASSET" -nobrowse -readonly -quiet -mountpoint "$TMP/mnt" || fail "Die Datei $ASSET konnte nicht geöffnet werden."
[ -d "$TMP/mnt/augustus.app" ] || fail "In $ASSET wurde keine App gefunden."

echo "Installiere nach $APP …"
mkdir -p "$(dirname "$APP")" "$APP" 2>/dev/null
[ -w "$APP" ] || fail "Keine Schreibrechte für $APP."
rsync -a --delete "$TMP/mnt/augustus.app/" "$APP/" || fail "Die App konnte nicht ersetzt werden."
xattr -dr com.apple.quarantine "$APP" 2>/dev/null

# Update-Skript selbst aktualisieren
SELF="$(cd "$(dirname "$0")" && pwd)/$(basename "$0")"
if [ -f "$TMP/mnt/Augustus-aktualisieren.command" ] && [ -w "$SELF" ]; then
    cp "$TMP/mnt/Augustus-aktualisieren.command" "$SELF" 2>/dev/null && chmod +x "$SELF"
fi

mkdir -p "$(dirname "$MARKER")"
echo "$REMOTE_ID" > "$MARKER"

echo
echo "Fertig! Augustus ist aktualisiert (Version vom $REMOTE_ID)."
read -r -p "Augustus jetzt starten? [J/n] " answer
case "$answer" in
    n|N|nein|Nein) ;;
    *) open "$APP" ;;
esac
