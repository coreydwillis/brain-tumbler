@echo off
setlocal
powershell -NoProfile -ExecutionPolicy Bypass -STA -WindowStyle Hidden -File "%~dp0PsyCoopDX-Launcher.ps1" %*
endlocal
