param([string]$OutputDirectory = (Join-Path ([System.IO.Path]::GetTempPath()) "launcher-parity"))

$ErrorActionPreference = "Stop"
$root = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio/Installer/vswhere.exe"
$vs = & $vswhere -latest -products * -property installationPath
$csc = Join-Path $vs "MSBuild/Current/Bin/Roslyn/csc.exe"
if (!(Test-Path $csc)) { throw "Roslyn compiler not found" }
New-Item -ItemType Directory -Force -Path $OutputDirectory | Out-Null
$cmake = Get-Content (Join-Path $root "CMakeLists.txt") -Raw
$versionMatch = [regex]::Match($cmake, 'project\s*\(\s*psycoopdx\s+VERSION\s+([0-9]+\.[0-9]+\.[0-9]+)')
if (!$versionMatch.Success) { throw "Could not read project version" }
$version = $versionMatch.Groups[1].Value
$versionFile = Join-Path $OutputDirectory "Version.generated.cs"
"namespace PsyCoopDX { static partial class ProductInfo { public const string Version = `"$version`"; } }" |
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
$assembly = [Reflection.Assembly]::LoadFrom($exe)
$core = $assembly.GetType("PsyCoopDX.PsyCoopCore")
$resolve = $core.GetMethod("ResolveOnlineInvite")
$room = $resolve.Invoke($null, @("CAMP-123", "relay.example:27779"))
if ($room.RoomCode -ne "CAMP-123" -or $room.Host -ne "relay.example" -or
    $resolve.Invoke($null, @("127.0.0.1", "relay.example")) -or
    $resolve.Invoke($null, @("123", "relay.example"))) { throw "Room code routing failed" }
$rules = $assembly.GetType("PsyCoopDX.PsyCoopData").GetMethod("ModeRulesPreview")
$tag = $rules.Invoke($null, [object[]]@("tag", 90, 300, 15, 5))
$king = $rules.Invoke($null, [object[]]@("king_of_the_mind", 180, 800, 15, 5))
if ($tag -notlike "*5s*90s*" -or $king -notlike "*180s*500 pts*") {
    throw "Competitive mode previews do not match effective rules"
}
$summary = $assembly.GetType("PsyCoopDX.LauncherForm").GetMethod("SaveSummary", [Reflection.BindingFlags]"NonPublic,Static")
$slot = Join-Path $OutputDirectory "fixture.psycoop"
@("PSYCOOPSAVE1", "slot_id=slot1", "last_level=MMI1", "psi_rank=18") | Set-Content -Encoding ascii $slot
if ($summary.Invoke($null, [object[]]@($slot.PSObject.BaseObject)) -notlike "*Rank 18*") {
    throw "The Windows co-op save browser lost the saved rank"
}
