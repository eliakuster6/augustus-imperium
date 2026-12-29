@echo off
rem Augustus Imperium - Update fuer Windows. Doppelklicken.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0augustus-update.ps1" %*
pause
