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
"namespace BrainTumbler { static partial class ProductInfo { public const string Version = `"$version`"; } }" |
    Set-Content -Encoding UTF8 $versionFile
$fw = Join-Path $env:WINDIR "Microsoft.NET/Framework/v4.0.30319"
$refs = @("System.dll", "System.Core.dll", "System.Drawing.dll", "System.Windows.Forms.dll",
    "Microsoft.CSharp.dll", "System.IO.Compression.dll", "System.IO.Compression.FileSystem.dll") |
    ForEach-Object { "/reference:$fw/$_" }
$source = @(Get-ChildItem (Join-Path $root "platforms/windows/common/*.cs"),
    (Join-Path $root "platforms/windows/launcher/*.cs") | ForEach-Object FullName)
$exe = Join-Path $OutputDirectory "LauncherTest.exe"
& $csc /nologo /target:winexe /langversion:7.3 /warnaserror+ "/out:$exe" "/resource:$root/brain_tumbler/core/hosting-options.json,hosting-options.json" "/resource:$root/brain_tumbler/core/problem-report.json,problem-report.json" @refs @source $versionFile
if ($LASTEXITCODE -ne 0) { throw "Compilation failed" }
# Every page, at each display scale that Windows offers: does the navigation work, and does all text fit?
$problems = Join-Path $OutputDirectory "problems.txt"
foreach ($scale in "1", "1.25", "1.5", "1.75", "2") {
    $p = Start-Process $exe -ArgumentList "--navigation-test", "/scale=$scale" -Wait -PassThru -RedirectStandardError $problems
    if ($p.ExitCode -ne 0) { throw "Navigation or layout test failed at scale ${scale}:`n$(Get-Content $problems -Raw)" }
}
$captures = Join-Path $OutputDirectory "captures"
foreach ($view in @($captures, "1"), @((Join-Path $captures "150-percent"), "1.5")) {
    foreach ($theme in "light", "dark") {
        $p = Start-Process $exe -ArgumentList "/theme=$theme", "/scale=$($view[1])", "/snapshot=`"$($view[0])`"" -Wait -PassThru
        if ($p.ExitCode -ne 0) { throw "Snapshot failed: $theme at scale $($view[1])" }
    }
    python (Join-Path $PSScriptRoot "check_snapshots.py") $view[0]
    if ($LASTEXITCODE -ne 0) { throw "Snapshot validation failed" }
}
# The front page's player count, from a stand-in for the PsyNet server with 3 and 2 players in its games
$assembly = [Reflection.Assembly]::LoadFrom($exe)
# Audio settings edits preserve the other game settings.
$audioFixture = Join-Path $OutputDirectory ([guid]::NewGuid().ToString())
New-Item -ItemType Directory -Path $audioFixture | Out-Null
[IO.File]::WriteAllText((Join-Path $audioFixture "Psychonauts.exe"), "")
$audioFile = Join-Path $audioFixture "AudioSettings.ini"
$original = "[AudioSettings]`r`nMusicVolume=0.5`r`nShowSubtitles=true`r`n[Other]`r`nValue=9`r`n"
[IO.File]::WriteAllText($audioFile, $original)
$core = $assembly.GetType("BrainTumbler.LauncherCore")
$flagsAudio = [Reflection.BindingFlags]"Public,Static"
$loadAudio = $core.GetMethod("LoadShowSubtitles", $flagsAudio)
$saveAudio = $core.GetMethod("SaveShowSubtitles", $flagsAudio)
if (!$loadAudio.Invoke($null, [object[]]@([string]$audioFixture))) { throw "Subtitles were not loaded" }
$saveAudio.Invoke($null, [object[]]@([string]$audioFixture, $false))
if ($loadAudio.Invoke($null, [object[]]@([string]$audioFixture)) -or
    [IO.File]::ReadAllText($audioFile) -ne $original.Replace("ShowSubtitles=true", "ShowSubtitles=false")) {
    throw "Audio settings were not preserved"
}
$loadVolumes = $core.GetMethod("LoadAudioVolumes", $flagsAudio)
$saveVolumes = $core.GetMethod("SaveAudioVolumes", $flagsAudio)
$saveVolumes.Invoke($null, [object[]]@([string]$audioFixture, [double[]]@(0.2, 0.4, 0.6, 0.8)))
$volumes = $loadVolumes.Invoke($null, [object[]]@([string]$audioFixture))
if (($volumes -join ",") -ne "0.2,0.4,0.6,0.8" -or
    !([IO.File]::ReadAllText($audioFile).Contains("ShowSubtitles=false")) -or
    !([IO.File]::ReadAllText($audioFile).Contains("[Other]"))) {
    throw "Audio volumes were not preserved"
}
  $loadStreaming = $core.GetMethod("LoadAudioStreaming", $flagsAudio)
  $saveStreaming = $core.GetMethod("SaveAudioStreaming", $flagsAudio)
  $saveStreaming.Invoke($null, [object[]]@([string]$audioFixture, [int]25, [int]1000, $false))
  $streaming = $loadStreaming.Invoke($null, [object[]]@([string]$audioFixture))
  $savedAudio = [IO.File]::ReadAllText($audioFile)
  if (($streaming -join ",") -ne "25,1000,0" -or !$savedAudio.Contains("[Other]") -or
      !$savedAudio.Contains("ShowSubtitles=false")) { throw "Audio streaming settings were not preserved" }
  $invalidRejected = $false
  try { $saveStreaming.Invoke($null, [object[]]@([string]$audioFixture, [int]25, [int]1001, $true)) }
  catch {
    $cause = $_.Exception
    while ($cause.InnerException) { $cause = $cause.InnerException }
    if ($cause -isnot [ArgumentException]) { throw }
    $invalidRejected = $true
  }
  if (!$invalidRejected -or [IO.File]::ReadAllText($audioFile) -ne $savedAudio) {
    throw "Invalid audio packet sizes were not rejected safely"
  }
# A problem report made on this computer has this computer's Windows and none of its user's name
$made = $assembly.GetType("BrainTumbler.ProblemReport").GetMethod("Make").Invoke($null, [object[]]@($OutputDirectory))
if ($made -notmatch "(?m)^System: Windows .*build \d+" -or $made -match "Couldn't be read" -or $made.Contains($env:USERPROFILE)) { throw "Wrong problem report:`n$made" }
$online = $assembly.GetType("BrainTumbler.OnlinePlayers")
$count = $online.GetMethod("Count", [Reflection.BindingFlags]"NonPublic,Static")
$server = Start-Process python -ArgumentList "`"$(Join-Path $root "tests/fake_psynet.py")`"", "27790", "3", "2" -PassThru -NoNewWindow
try {
    Start-Sleep -Seconds 2
    $players = $count.Invoke($null, [object[]]@("127.0.0.1:27790"))
    if ($players -ne 5) { throw "Expected 5 online players, got '$players'" }
    if ($null -ne $count.Invoke($null, [object[]]@("127.0.0.1:27791"))) { throw "Counted players without a server" }
    if ($env:CI) { # it opens the app with the current user's settings
        $env:BRAIN_TUMBLER_DIRECTORY = "127.0.0.1:27790"
        foreach ($theme in "light", "dark") {
            $p = Start-Process $exe -ArgumentList "/theme=$theme", "/snapshot-home=`"$(Join-Path $captures "launcher-home-$theme.png")`"" -Wait -PassThru
            if ($p.ExitCode -ne 0) { throw "Front page snapshot failed: $theme" }
        }
        # Without a server there's no count, so the picture has to be another one
        $env:BRAIN_TUMBLER_DIRECTORY = "127.0.0.1:27791"
        $offline = Join-Path $OutputDirectory "home-offline.png"
        $p = Start-Process $exe -ArgumentList "/theme=light", "/snapshot-home=`"$offline`"" -Wait -PassThru
        if ($p.ExitCode -ne 0) { throw "Front page snapshot failed without a server" }
        if ((Get-FileHash $offline).Hash -eq (Get-FileHash (Join-Path $captures "launcher-home-light.png")).Hash) { throw "The front page doesn't show the player count" }
        $env:BRAIN_TUMBLER_DIRECTORY = $null
    }
} finally {
    if (-not $server.HasExited) { $server.Kill() }
}

# Exercise the real pre-launch routine against fixtures, without starting the game.
$method = $assembly.GetType("BrainTumbler.LauncherCore").GetMethod("PrepareSinglePlayer", [Reflection.BindingFlags]"NonPublic,Static")
$fixture = Join-Path $OutputDirectory ([guid]::NewGuid().ToString())
New-Item -ItemType Directory -Path $fixture | Out-Null
$proxy = Join-Path $fixture "dinput8.dll"
$start = [System.Diagnostics.ProcessStartInfo]::new()
$start.UseShellExecute = $false
$start.WorkingDirectory = $fixture
$start.EnvironmentVariables["BRAIN_TUMBLER_MULTIPLAYER"] = "1"
$start.EnvironmentVariables["BRAIN_TUMBLER_PASSWORD"] = "fixture"
$legacy = "MZ brain-tumbler.ini brain-tumbler.log BRAIN_TUMBLER_MODS_DIR"
foreach ($fixtureText in "MZ third-party", "$legacy BRAIN_TUMBLER_MULTIPLAYER", $legacy) {
    [IO.File]::WriteAllText($proxy, $fixtureText)
    $method.Invoke($null, [object[]]@($start.PSObject.BaseObject))
    if ($start.EnvironmentVariables.ContainsKey("BRAIN_TUMBLER_MULTIPLAYER") -or $start.EnvironmentVariables.ContainsKey("BRAIN_TUMBLER_PASSWORD")) {
        throw "Single-player inherited multiplayer environment"
    }
    if ($fixtureText -eq $legacy) {
        if ((Test-Path $proxy) -or [IO.File]::ReadAllText("$proxy.brain-tumbler-disabled") -ne $legacy) {
            throw "Legacy proxy was not preserved and disabled"
        }
    } elseif ([IO.File]::ReadAllText($proxy) -ne $fixtureText) {
        throw "Unexpected change to third-party or current proxy"
    }
}

# Multiplayer: how it's started, and that the files installed with the launcher are the ones used
$flags = [Reflection.BindingFlags]"NonPublic,Public,Static"
$mod = $assembly.GetType("BrainTumbler.Multiplayer")
foreach ($case in @(@("C:\My Games\Psychonauts", '--game-dir "C:\My Games\Psychonauts"'), @("C:\", '--game-dir "C:\\"'))) {
    $start = $mod.GetMethod("StartInfo", $flags).Invoke($null, [object[]]@("C:\Mods\BrainTumblerMultiplayer.exe", $case[0]))
    if ($start.Arguments -ne $case[1]) { throw "Unexpected multiplayer arguments: $($start.Arguments)" }
}
$find = $mod.GetMethods($flags) | Where-Object { $_.Name -eq "FindExe" -and $_.GetParameters().Count -eq 1 }
$app = [IO.Path]::Combine($env:TEMP, "brain-tumbler-" + [guid]::NewGuid())
if ($null -ne $find.Invoke($null, [object[]]@($app))) { throw "Found multiplayer files that aren't there" }
$null = New-Item -ItemType File -Force (Join-Path $app "multiplayer\BrainTumblerMultiplayer.exe")
if ($find.Invoke($null, [object[]]@($app)) -ne (Join-Path $app "multiplayer\BrainTumblerMultiplayer.exe")) { throw "Didn't find the bundled multiplayer files" }
Remove-Item -Recurse $app

# Hosting setups: tests/test_hosting.py and tests/test_hosting_file.cpp read the same file of mistakes
$hosting = $assembly.GetType("BrainTumbler.Hosting")
$new = [Activator]::CreateInstance($assembly.GetType("BrainTumbler.HostingSetup"))
$public = [Reflection.BindingFlags]"Public,Instance"
$get = { param($object, $name) $object.GetType().GetField($name, $public).GetValue($object) }
$read = { param($path) $hosting.GetMethod("Read", $flags).Invoke($null, [object[]]@([string]$path, $new)) }
$sample = Join-Path $root "tests/hosting-setup-mistakes.json"
$import = & $read $sample
$expected = @((Get-Content $sample -Raw | ConvertFrom-Json).expected_skipped) + "expected_skipped" | Sort-Object
$skipped = @(& $get $import "Skipped") | Sort-Object
if (($skipped -join ",") -ne ($expected -join ",")) { throw "Unexpected settings left out: $skipped" }
$rules = & $get (& $get $import "Setup") "Rules"
if ($rules["enemy_health_pct"] -ne 175 -or $rules["gravity_pct"] -ne 100) { throw "Unexpected rules from the hosting setup" }
$file = [IO.Path]::GetTempFileName()
foreach ($secret in $true, $false) {
    $password = if ($secret) { "fixture" } else { $null }
    $text = $hosting.GetMethod("ExportText", $flags).Invoke($null, [object[]]@($new, $password, $secret))
    [IO.File]::WriteAllText($file, $text)
    if ($text.Contains("room_code") -ne $secret -or (& $get (& $read $file) "Password") -ne $password) { throw "Unexpected export" }
}
# A file's password is used, but never saved
$import = & $read (Join-Path $root "tests/hosting-setup-password.json")
if ((& $get $import "Password") -ne "CANARY-7731") { throw "Didn't read the password in the hosting setup" }
if ($env:CI) { # this is the current user's own setup
    $null = $hosting.GetMethod("Save", $flags).Invoke($null, [object[]]@((& $get $import "Setup").PSObject.BaseObject))
    $saved = [IO.File]::ReadAllText((Join-Path $env:APPDATA "BrainTumblerMultiplayer\hosting.json"))
    if (!$saved.Contains('"Camp"') -or $saved.Contains("CANARY")) { throw "Unexpected saved hosting setup" }
}
$refused = $false
[IO.File]::WriteAllText($file, '{"format": "brain-tumbler-hosting", "version": 2}')
try { $null = & $read $file } catch { $refused = $true }
if (!$refused) { throw "Took a hosting setup from a newer version" }
Remove-Item $file

# GOG backup installer: found only with both .bin files, and started without its wizard
$gog = $assembly.GetType("BrainTumbler.GogInstaller")
$gogFind = $gog.GetMethods($flags) | Where-Object { $_.Name -eq "Find" -and $_.GetParameters().Count -eq 1 }
$downloads = [IO.Path]::Combine($env:TEMP, "gog-" + [guid]::NewGuid())
$setup = [IO.Path]::Combine($downloads, "setup_psychonauts_2.2.0.13.exe")
$null = New-Item -ItemType File -Force $setup
$null = New-Item -ItemType File (Join-Path $downloads "setup_psychonauts_2.2.0.13-1.bin")
if ($null -ne $gogFind.Invoke($null, [object[]]@(, [string[]]@($downloads)))) { throw "Found a GOG installer with a part missing" }
$null = New-Item -ItemType File (Join-Path $downloads "setup_psychonauts_2.2.0.13-2.bin")
if ($gogFind.Invoke($null, [object[]]@(, [string[]]@("C:\missing", $downloads))) -ne $setup) { throw "Didn't find the GOG installer" }
$start = $gog.GetMethod("StartInfo", $flags).Invoke($null, [object[]]@($setup, "C:\My Games\Psychonauts"))
if ($start.Arguments -notmatch '/SILENT .*/DIR="C:\\My Games\\Psychonauts"$') { throw "Unexpected GOG installer arguments: $($start.Arguments)" }
Remove-Item -Recurse $downloads
