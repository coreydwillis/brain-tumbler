@echo off
setlocal DisableDelayedExpansion
if "%~1"=="" (
    powershell -NoProfile -ExecutionPolicy Bypass -STA -WindowStyle Hidden -File "%~dp0PsyCoopDX-Launcher.ps1"
) else if /I "%~1"=="--join" (
    powershell -NoProfile -ExecutionPolicy Bypass -STA -WindowStyle Hidden -File "%~dp0PsyCoopDX-Launcher.ps1" -JoinInvite "%~2"
) else (
    powershell -NoProfile -ExecutionPolicy Bypass -STA -WindowStyle Hidden -File "%~dp0PsyCoopDX-Launcher.ps1" -JoinInvite "%~1"
)
endlocal
