# Augustus Imperium – Projektregeln

Fork von Augustus (Keriew/augustus) mit eigenen Gameplay-Änderungen („Imperium“).

## Plattformen: immer Windows **und** Mac

Jede Änderung muss für beide Plattformen gelten, nie nur für eine.

- Plattformspezifischer Code (`#ifdef _WIN32`, `__APPLE__`, Pfade, Dateidialoge, Build-Skripte) wird immer für Windows und macOS umgesetzt.
- CI (`.github/workflows/main.yml`) baut immer **Windows MinGW x64** und **macOS**. Keinen der beiden Builds entfernen oder überspringen.
- Packaging-Änderungen gelten für beide: Windows-Zip (`.ci_scripts/build_upload.ps1`) und Mac-DMG (`.ci_scripts/run_build.sh`). Was in einem Paket liegt (Assets, Karten, Handbuch), liegt auch im anderen.
- Der Release `latest` enthält immer beide Dateien: `augustus-imperium-windows-x64.zip` und `augustus-imperium-mac.dmg`.
- Merge erst, wenn beide Builds grün sind.

## GitHub

- Das Repo ist privat und hat ein begrenztes Kontingent an Actions-Minuten. Keine zusätzlichen Plattformen in der CI ohne Rückfrage.
- Pull Requests, Releases und `gh run` immer explizit gegen den Fork: `-R eliakuster6/augustus-imperium`. Nie gegen `upstream` (Keriew/augustus).
