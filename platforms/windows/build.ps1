# Builds dinput8.dll (MSVC x86 for 32-bit Psychonauts.exe), psycoop_relay.exe,
# PsyCoopDX.exe (native C# .NET Framework 4 Fluent UI launcher), and the single-file installer
# platforms/windows/out/PsyCoopDX_<version>_Windows_Setup.exe + .sha256.
param([string]$BuildDir = "")
$ErrorActionPreference = "Stop"
Set-Location $PSScriptRoot

$repoRoot = (Resolve-Path "..\..").Path
$cmakeText = Get-Content (Join-Path $repoRoot "CMakeLists.txt") -Raw
$verMatch = [regex]::Match($cmakeText, 'project\s*\(\s*psycoopdx\s+VERSION\s+([0-9]+\.[0-9]+\.[0-9]+)')
if (-not $verMatch.Success) { throw "Could not parse psycoopdx VERSION from CMakeLists.txt" }
$version = $verMatch.Groups[1].Value
$asmVer = "$version.0"

$outDir = Join-Path $PSScriptRoot "out"
$objDir = Join-Path $outDir "obj"
$stageDir = Join-Path $objDir "stage"
if (Test-Path $outDir) { Remove-Item -Recurse -Force $outDir }
New-Item -ItemType Directory -Force -Path $objDir, $stageDir | Out-Null

# Locate VS Build Tools, CMake, and Roslyn csc.exe
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vsPath = $null
if (Test-Path $vswhere) {
    $vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $vsPath) { $vsPath = & $vswhere -latest -products * -property installationPath }
}

$cmake = (Get-Command cmake -ErrorAction SilentlyContinue).Source
if (-not $cmake -and $vsPath) {
    $cand = Join-Path $vsPath "Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
    if (Test-Path $cand) { $cmake = $cand }
}
$ctest = if ($cmake) { Join-Path (Split-Path $cmake -Parent) "ctest.exe" } else { $null }

$csc = $null
if ($vsPath) {
    $cand = Join-Path $vsPath "MSBuild\Current\Bin\Roslyn\csc.exe"
    if (Test-Path $cand) { $csc = $cand }
}
if (-not $csc) {
    $fwCsc = "C:\Windows\Microsoft.NET\Framework\v4.0.30319\csc.exe"
    if (Test-Path $fwCsc) { $csc = $fwCsc }
}
if (-not $csc) { throw "C# compiler (csc.exe) not found." }

function Invoke-Checked([string]$what, [scriptblock]$cmd) {
    & $cmd
    if ($LASTEXITCODE -ne 0) { throw "$what failed (exit $LASTEXITCODE)" }
}

# Build C++ x86 dinput8.dll and psycoop_relay.exe if not already provided via -BuildDir
if (-not $BuildDir) {
    $BuildDir = Join-Path $repoRoot "build-win32"
}
$dllPath = Join-Path $BuildDir "Release\dinput8.dll"
$relayPath = Join-Path $BuildDir "Release\psycoop_relay.exe"
if (-not (Test-Path $dllPath) -or -not (Test-Path $relayPath)) {
    if (-not $cmake) { throw "CMake not found; required to build dinput8.dll and psycoop_relay.exe." }
    Write-Host "== Configuring & building dinput8.dll and psycoop_relay.exe (x86 for Psychonauts.exe)"
    Invoke-Checked "cmake configure" { & $cmake -S $repoRoot -B $BuildDir -A Win32 }
    Invoke-Checked "cmake build" { & $cmake --build $BuildDir --config Release }
    if ($ctest -and (Test-Path $ctest)) {
        Invoke-Checked "ctest" { & $ctest --test-dir $BuildDir -C Release --output-on-failure }
    }
}

$fw = "C:\Windows\Microsoft.NET\Framework\v4.0.30319"
$refs = @(
    "System.dll", "System.Core.dll", "System.Drawing.dll", "System.Windows.Forms.dll",
    "Accessibility.dll", "Microsoft.CSharp.dll", "System.IO.Compression.dll", "System.IO.Compression.FileSystem.dll", "System.Numerics.dll"
) | ForEach-Object { "/reference:$fw\$_" }

$iconPath = Join-Path $repoRoot "packaging\psycoopdx.ico"
$cscBase = @(
    "/nologo", "/target:winexe", "/optimize+", "/warnaserror+", "/platform:anycpu",
    "/win32manifest:$PSScriptRoot\app.manifest", "/win32icon:$iconPath", "/utf8output"
) + $refs
if ($csc -like "*Roslyn*") { $cscBase += "/langversion:7.3" }

$verCs = Join-Path $objDir "VersionInfo.generated.cs"
@"
using System.Reflection;

[assembly: AssemblyCompany("Corey Willis")]
[assembly: AssemblyProduct("PsyCoopDX")]
[assembly: AssemblyVersion("$asmVer")]
[assembly: AssemblyFileVersion("$asmVer")]
[assembly: AssemblyInformationalVersion("$version")]

namespace PsyCoopDX
{
    static partial class ProductInfo
    {
        public const string Version = "$version";
    }
}
"@ | Set-Content -LiteralPath $verCs -Encoding UTF8

$commonSrc = Get-ChildItem "$PSScriptRoot\common\*.cs" | ForEach-Object { $_.FullName }
$launcherSrc = Get-ChildItem "$PSScriptRoot\launcher\*.cs" | ForEach-Object { $_.FullName }
$setupSrc = Get-ChildItem "$PSScriptRoot\setup\*.cs" | ForEach-Object { $_.FullName }

Write-Host "== Building PsyCoopDX.exe ($version)"
$launcherExe = Join-Path $stageDir "PsyCoopDX.exe"
Invoke-Checked "PsyCoopDX.exe" {
    & $csc @cscBase "/out:$launcherExe" $verCs @commonSrc @launcherSrc
}

# Stage payload files
Copy-Item $dllPath $stageDir
Copy-Item $relayPath $stageDir
Copy-Item (Join-Path $repoRoot "psycoopdx.ini.example") $stageDir
Copy-Item (Join-Path $repoRoot "README.md") $stageDir
Copy-Item (Join-Path $repoRoot "LICENSE") $stageDir
Copy-Item (Join-Path $repoRoot "CREDITS.md") $stageDir
Copy-Item (Join-Path $repoRoot "THIRD_PARTY_NOTICES.md") $stageDir
if (Test-Path (Join-Path $repoRoot "mods")) {
    Copy-Item -Recurse (Join-Path $repoRoot "mods") (Join-Path $stageDir "mods")
}

Write-Host "== Packing embedded installer payload"
$payloadZip = Join-Path $objDir "payload.zip"
Add-Type -AssemblyName System.IO.Compression.FileSystem
[System.IO.Compression.ZipFile]::CreateFromDirectory($stageDir, $payloadZip, [System.IO.Compression.CompressionLevel]::Optimal, $false)

$setupName = "PsyCoopDX_${version}_Windows_Setup.exe"
$setupExe = Join-Path $outDir $setupName
Write-Host "== Building $setupName"
Invoke-Checked $setupName {
    & $csc @cscBase "/out:$setupExe" "/resource:$payloadZip,payload.zip" $verCs @commonSrc @setupSrc
}

$hash = (Get-FileHash $setupExe -Algorithm SHA256).Hash.ToLowerInvariant()
"$hash *$setupName" | Set-Content -LiteralPath "$setupExe.sha256" -Encoding ASCII
Write-Host ("== Done: {0} ({1:N2} MB) SHA256 {2}" -f $setupExe, ((Get-Item $setupExe).Length / 1MB), $hash)
Get-Item "$outDir\*_Setup.exe*"
