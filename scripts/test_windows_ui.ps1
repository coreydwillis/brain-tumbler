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
    "Microsoft.CSharp.dll", "System.IO.Compression.dll", "System.IO.Compression.FileSystem.dll", "System.Numerics.dll") |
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
$ed = $assembly.GetType("PsyCoopDX.Ed25519")
$verify = $ed.GetMethod("VerifyHex")
$pk1 = "d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a"
$sig1 = "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e065224901555fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b"
$pk2 = "3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c"
$sig2 = "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00"
if (-not $verify.Invoke($null, [object[]]@($pk1, "", $sig1)) -or
    -not $verify.Invoke($null, [object[]]@($pk2, "72", $sig2)) -or
    $verify.Invoke($null, [object[]]@($pk2, "73", $sig2)) -or
    $verify.Invoke($null, [object[]]@($pk1, "72", $sig2))) { throw "Release signature check failed the RFC 8032 vectors" }
$sums = $ed.GetMethod("ParseSums").Invoke($null, [object[]]@(("ab" * 32) + "  PsyCoopDX_9.9.9_Windows_Setup.exe`r`nbad line`n"))
if ($sums["PsyCoopDX_9.9.9_Windows_Setup.exe"] -ne ("ab" * 32)) { throw "SHA256SUMS parsing failed" }
$sumsBytes = [Text.Encoding]::UTF8.GetBytes(("ab" * 32) + "  PsyCoopDX_9.9.9_Windows_Setup.exe`n")
$signed = $ed.GetMethod("SignedSha256")
$fixturePub = "A6EHv/POEL4dcN0Y50vAmWfk1jCbpQ1fHdyGZBJVMbg="
$fixtureSig = "yd9+Qk22c6IHm4geoY+DwZFpH9R064Tfw3qzeXd7m9/GGF3j26XKHzwZH07FQc/LQx3A1mGG6MgIBYlhp1syCg=="
if ($signed.Invoke($null, [object[]]@($sumsBytes, $fixtureSig, "PsyCoopDX_9.9.9_Windows_Setup.exe", "v9.9.9", $fixturePub)) -ne ("ab" * 32)) {
    throw "A list signed for v9.9.9 was refused"
}
$replayRefused = $false
try { [void]$signed.Invoke($null, [object[]]@($sumsBytes, $fixtureSig, "PsyCoopDX_9.9.9_Windows_Setup.exe", "v10.0.0", $fixturePub)) } catch { $replayRefused = $true }
if (-not $replayRefused) { throw "A list signed for v9.9.9 was accepted for v10.0.0" }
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
