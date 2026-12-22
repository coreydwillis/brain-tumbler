# Builds and runs the checks for the controller proxy. -Game also checks a real Psychonauts.exe, without starting it.
param([string]$Game = "", [string]$OutputDirectory = (Join-Path ([System.IO.Path]::GetTempPath()) "launcher-xinput"))

$ErrorActionPreference = "Stop"
$root = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio/Installer/vswhere.exe"
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$vcvars = Join-Path $vs "VC\Auxiliary\Build\vcvars32.bat"
if (!(Test-Path $vcvars)) { throw "MSVC x86 toolset not found" }
New-Item -ItemType Directory -Force -Path $OutputDirectory | Out-Null
$source = Join-Path $root "tests\native\test_xinput_proxy.cpp"
$exe = Join-Path $OutputDirectory "test_xinput_proxy.exe"
cmd.exe /c "`"$vcvars`" >nul && cl /nologo /W3 /WX /MT /EHsc `"$source`" /Fo:`"$OutputDirectory\test_xinput_proxy.obj`" /Fe:`"$exe`" /link /BASE:0x10000000 /FIXED kernel32.lib"
if ($LASTEXITCODE -ne 0) { throw "Compilation failed" }
if ($Game) { & $exe $Game } else { & $exe }
if ($LASTEXITCODE -ne 0) { throw "Controller proxy checks failed" }
