# Builds and runs the checks for keeping saves unchanged on Windows. -Game also checks a real Psychonauts.exe, without starting it.
param([string]$Game = "", [string]$OutputDirectory = (Join-Path ([System.IO.Path]::GetTempPath()) "launcher-psysaves"))

$ErrorActionPreference = "Stop"
$root = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio/Installer/vswhere.exe"
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$vcvars = Join-Path $vs "VC\Auxiliary\Build\vcvars32.bat"
if (!(Test-Path $vcvars)) { throw "MSVC x86 toolset not found" }
New-Item -ItemType Directory -Force -Path $OutputDirectory | Out-Null
$source = Join-Path $root "tests\native\test_psysaves_win.cpp"
$exe = Join-Path $OutputDirectory "test_psysaves_win.exe"
# /MD, because the game gets fopen from a C runtime DLL too
cmd.exe /c "`"$vcvars`" >nul && cl /nologo /W3 /WX /MD /EHsc /D_CRT_SECURE_NO_WARNINGS `"$source`" /Fo:`"$OutputDirectory\test_psysaves_win.obj`" /Fe:`"$exe`" /link /BASE:0x10000000 /FIXED kernel32.lib"
if ($LASTEXITCODE -ne 0) { throw "Compilation failed" }
Push-Location $OutputDirectory
try { if ($Game) { & $exe $Game } else { & $exe } } finally { Pop-Location }
if ($LASTEXITCODE -ne 0) { throw "Save protection checks failed" }

# The same functions as multiplayer uses them
$source = Join-Path $root "tests\native\test_autosave_files.cpp"
$exe = Join-Path $OutputDirectory "test_autosave_files.exe"
$files = Join-Path $OutputDirectory "autosave"
if (Test-Path $files) { Remove-Item -Recurse -Force $files }
New-Item -ItemType Directory -Path $files | Out-Null
cmd.exe /c "`"$vcvars`" >nul && cl /nologo /std:c++20 /W3 /WX /MD /EHsc /D_CRT_SECURE_NO_WARNINGS `"$source`" /Fo:`"$OutputDirectory\test_autosave_files.obj`" /Fe:`"$exe`" /link kernel32.lib"
if ($LASTEXITCODE -ne 0) { throw "Compilation failed" }
Push-Location $files
try { & $exe } finally { Pop-Location }
if ($LASTEXITCODE -ne 0) { throw "Autosave checks failed" }
