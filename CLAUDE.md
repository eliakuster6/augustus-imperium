# Augustus Imperium – Projektregeln

Fork von Augustus (Keriew/augustus) mit eigenen Gameplay-Änderungen („Imperium“).

## Plattformen: immer Windows **und** Mac

Jede Änderung muss für beide Plattformen gelten, nie nur für eine.

- Plattformspezifischer Code (`#ifdef _WIN32`, `__APPLE__`, Pfade, Dateidialoge, Build-Skripte) wird immer für Windows und macOS umgesetzt.
- CI (`.github/workflows/main.yml`) baut immer **Windows MinGW x64** und **macOS**. Keinen der beiden Builds entfernen oder überspringen.
- Packaging-Änderungen gelten für beide: Windows-Zip (`.ci_scripts/build_upload.ps1`) und Mac-DMG (`.ci_scripts/run_build.sh`). Was in einem Paket liegt (Assets, Karten, Handbuch), liegt auch im anderen.
- Der Release `latest` enthält immer beide Dateien: `augustus-imperium-windows-x64.zip` und `augustus-imperium-mac.dmg`.
- Das Update-Skript gibt es für beide: `res/update/Augustus-aktualisieren.command` (Mac, liegt im DMG) und `res/update/Augustus-aktualisieren.bat` + `augustus-update.ps1` (Windows, liegen im Zip). Änderungen am einen immer auch im anderen nachziehen.
- Merge erst, wenn beide Builds grün sind.

## GitHub

- Das Repo ist öffentlich (seit 2026-12-30), Actions-Minuten kosten damit nichts. Trotzdem keine zusätzlichen Plattformen in der CI ohne Rückfrage.
- Weil alles öffentlich ist: keine privaten E-Mail-Adressen in Commits, auch nicht in Merge-Commits. Nur `233937942+eliakuster6@users.noreply.github.com` verwenden.
- Pull Requests, Releases und `gh run` immer explizit gegen den Fork: `-R eliakuster6/augustus-imperium`. Nie gegen `upstream` (Keriew/augustus).
