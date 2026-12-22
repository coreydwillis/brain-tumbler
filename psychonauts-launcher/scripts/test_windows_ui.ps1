param([string]$OutputDirectory = (Join-Path ([System.IO.Path]::GetTempPath()) "launcher-parity"))

$ErrorActionPreference = "Stop"
$root = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio/Installer/vswhere.exe"
$vs = & $vswhere -latest -products * -property installationPath
$csc = Join-Path $vs "MSBuild/Current/Bin/Roslyn/csc.exe"
if (!(Test-Path $csc)) { throw "Roslyn compiler not found" }
New-Item -ItemType Directory -Force -Path $OutputDirectory | Out-Null
$version = (Get-Content (Join-Path $root "platforms/shared/product.json") -Raw | ConvertFrom-Json).version
$versionFile = Join-Path $OutputDirectory "Version.generated.cs"
"namespace PsychonautsLauncher { static partial class ProductInfo { public const string Version = `"$version`"; } }" |
    Set-Content -Encoding UTF8 $versionFile
$fw = Join-Path $env:WINDIR "Microsoft.NET/Framework/v4.0.30319"
$refs = @("System.dll", "System.Core.dll", "System.Drawing.dll", "System.Windows.Forms.dll",
    "Microsoft.CSharp.dll", "System.IO.Compression.dll", "System.IO.Compression.FileSystem.dll") |
    ForEach-Object { "/reference:$fw/$_" }
$source = @(Get-ChildItem (Join-Path $root "platforms/windows/common/*.cs"),
    (Join-Path $root "platforms/windows/launcher/*.cs") | ForEach-Object FullName)
$exe = Join-Path $OutputDirectory "LauncherTest.exe"
& $csc /nologo /target:winexe /langversion:7.3 /warnaserror+ "/out:$exe" @refs @source $versionFile
if ($LASTEXITCODE -ne 0) { throw "Compilation failed" }
$p = Start-Process $exe -ArgumentList "--navigation-test" -Wait -PassThru
if ($p.ExitCode -ne 0) { throw "Navigation test failed" }
$captures = Join-Path $OutputDirectory "captures"
foreach ($theme in "light", "dark") {
    $p = Start-Process $exe -ArgumentList "/theme=$theme", "/snapshot=`"$captures`"" -Wait -PassThru
    if ($p.ExitCode -ne 0) { throw "Snapshot failed: $theme" }
}
python (Join-Path $PSScriptRoot "check_snapshots.py") $captures
if ($LASTEXITCODE -ne 0) { throw "Snapshot validation failed" }
# Exercise the real pre-launch routine against fixtures, without starting the game.
$assembly = [Reflection.Assembly]::LoadFrom($exe)
$method = $assembly.GetType("PsychonautsLauncher.LauncherCore").GetMethod("PrepareSinglePlayer", [Reflection.BindingFlags]"NonPublic,Static")
$fixture = Join-Path $OutputDirectory ([guid]::NewGuid().ToString())
New-Item -ItemType Directory -Path $fixture | Out-Null
$proxy = Join-Path $fixture "dinput8.dll"
$start = [System.Diagnostics.ProcessStartInfo]::new()
$start.UseShellExecute = $false
$start.WorkingDirectory = $fixture
$start.EnvironmentVariables["PSYCOOP_MULTIPLAYER"] = "1"
$start.EnvironmentVariables["PSYCOOP_PASSWORD"] = "fixture"
$legacy = "MZ psycoopdx.ini psycoopdx.log PSYCOOP_MODS_DIR"
foreach ($fixtureText in "MZ third-party", "$legacy PSYCOOP_MULTIPLAYER", $legacy) {
    [IO.File]::WriteAllText($proxy, $fixtureText)
    $method.Invoke($null, [object[]]@($start.PSObject.BaseObject))
    if ($start.EnvironmentVariables.ContainsKey("PSYCOOP_MULTIPLAYER") -or $start.EnvironmentVariables.ContainsKey("PSYCOOP_PASSWORD")) {
        throw "Single-player inherited multiplayer environment"
    }
    if ($fixtureText -eq $legacy) {
        if ((Test-Path $proxy) -or [IO.File]::ReadAllText("$proxy.psycoopdx-disabled") -ne $legacy) {
            throw "Legacy proxy was not preserved and disabled"
        }
    } elseif ([IO.File]::ReadAllText($proxy) -ne $fixtureText) {
        throw "Unexpected change to third-party or current proxy"
    }
}

# PsyCoopDX: how it's started, which versions count as newer, and that nothing runs without a checksum
$flags = [Reflection.BindingFlags]"NonPublic,Public,Static"
$mod = $assembly.GetType("PsychonautsLauncher.Multiplayer")
foreach ($case in @(@("C:\My Games\Psychonauts", '--game-dir "C:\My Games\Psychonauts"'), @("C:\", '--game-dir "C:\\"'))) {
    $start = $mod.GetMethod("StartInfo", $flags).Invoke($null, [object[]]@("C:\Mods\PsyCoopDX.exe", $case[0]))
    if ($start.Arguments -ne $case[1]) { throw "Unexpected PsyCoopDX arguments: $($start.Arguments)" }
}
$newer = $mod.GetMethod("IsNewer", $flags)
foreach ($case in @(@("v1.9.0", "1.8.0", $true), @("v1.10.0", "1.9.0", $true), @("v1.8.0", "1.8.0", $false), @("v1.9.0", "", $false))) {
    if ($newer.Invoke($null, [object[]]@($case[0], $case[1])) -ne $case[2]) { throw "Wrong version order: $case" }
}
$release = [Activator]::CreateInstance($assembly.GetType("PsychonautsLauncher.ReleaseUpdateInfo"))
$release.AssetName = "PsyCoopDX_1.9.0_Windows_Setup.exe"
foreach ($case in @(@("https://github.com/x/y.exe", "checksum"), @("https://example.com/y.exe", "No PsyCoopDX installer"))) {
    $release.AssetUrl = $case[0]
    $message = ""
    try { $mod.GetMethod("Install", $flags).Invoke($null, [object[]]@($release)) } catch { $message = "$($_.Exception.InnerException.Message)" }
    if ($message -notlike "*$($case[1])*") { throw "PsyCoopDX installer wasn't refused: '$message'" }
}
