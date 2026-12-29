# Starts the installed Windows app, presses its main buttons, and checks what a stand-in game was given.
# It saves settings for the current Windows user, so it runs only on a build machine.
param([Parameter(Mandatory)][string]$InstallDir)

$ErrorActionPreference = "Stop"
if (-not $env:CI) { throw "This would change your own Brain Tumbler settings. Run it on a build machine." }
$root = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio/Installer/vswhere.exe"
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$vcvars = Join-Path $vs "VC\Auxiliary\Build\vcvars32.bat"
$game = Join-Path ([IO.Path]::GetTempPath()) ("My Games " + [guid]::NewGuid().ToString("N") + "\Psychonauts")
$null = New-Item -ItemType Directory -Force $game
$source = Join-Path $root "tests\native\fake_game.c"
cmd.exe /c "`"$vcvars`" >nul && cl /nologo /W3 /MD `"$source`" /Fo:`"$game\fake.obj`" /Fe:`"$game\Psychonauts.exe`""
if ($LASTEXITCODE -ne 0) { throw "Compilation failed" }
$report = Join-Path $game "fake-game.txt"

Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes
$ui = [System.Windows.Automation.AutomationElement]
$tree = [System.Windows.Automation.TreeScope]
Add-Type -Namespace Native -Name Window -MemberDefinition '[DllImport("user32.dll")] public static extern bool PostMessage(IntPtr window, uint message, IntPtr a, IntPtr b);'

function Start-Game([string[]]$buttons) {
    Remove-Item $report -ErrorAction SilentlyContinue
    $app = Start-Process (Join-Path $InstallDir "BrainTumbler.exe") -ArgumentList "--game-dir", "`"$game`"" -PassThru
    try {
        $mine = New-Object System.Windows.Automation.PropertyCondition($ui::ProcessIdProperty, $app.Id)
        foreach ($button in $buttons) {
        $found = $null
        for ($i = 0; $i -lt 60 -and -not $found; $i++) {
            Start-Sleep -Milliseconds 500
            $window = $ui::RootElement.FindFirst($tree::Children, $mine)
            if ($window) {
                $found = $window.FindAll($tree::Descendants, [System.Windows.Automation.Condition]::TrueCondition) |
                    Where-Object { $_.Current.Name -eq $button -and $_.Current.NativeWindowHandle }
            }
        }
        if (-not $found) {
            Write-Host "App running: $(-not $app.HasExited). On the screen:"
            $ui::RootElement.FindAll($tree::Children, [System.Windows.Automation.Condition]::TrueCondition) |
                ForEach-Object { Write-Host "window $($_.Current.ProcessId) $($_.Current.Name)" }
            if ($window) {
                $window.FindAll($tree::Descendants, [System.Windows.Automation.Condition]::TrueCondition) |
                    ForEach-Object { Write-Host "  $($_.Current.ControlType.ProgrammaticName) $($_.Current.Name)" }
            }
            throw "The $button button didn't appear"
        }
        # The app's own small buttons take the space bar, and a label with the same name ignores it
        foreach ($match in @($found)) {
            $window = [IntPtr]$match.Current.NativeWindowHandle
            if ($button -eq "Launch" -or $button -eq "Join a Game" -or $button -like "*Player") { $null = [Native.Window]::PostMessage($window, 0xF5, [IntPtr]::Zero, [IntPtr]::Zero) } # BM_CLICK
            else { $null = [Native.Window]::PostMessage($window, 0x100, [IntPtr]0x20, [IntPtr]::Zero) } # WM_KEYDOWN
        }
        }
        for ($i = 0; $i -lt 60 -and -not (Test-Path $report); $i++) { Start-Sleep -Milliseconds 500 }
        if (-not (Test-Path $report)) {
            Get-Content (Join-Path $game "fake-game.tmp"), (Join-Path $game "*.log") -ErrorAction SilentlyContinue | Out-Host
            throw "${button}: the game didn't start, or stopped early"
        }
    } finally {
        if (-not $app.HasExited) { $app.Kill(); $app.WaitForExit() }
    }
    , (Get-Content $report)
}

function Assert([bool]$ok, [string]$what, $lines) {
    if (-not $ok) { $lines | Out-Host; throw "FAILED: $what" }
    Write-Host "ok: $what"
}

$graphics = "library $game\d3d9.dll"
$mod = "library $game\dinput8.dll"

$lines = Start-Game "Launch"
Assert ($lines -contains $graphics) "Launch loads the graphics library" $lines
Assert ($lines -contains $mod) "Launch loads the mod" $lines
Assert ($lines -contains "setting BRAIN_TUMBLER_MULTIPLAYER=asleep") "Launch starts on the shared brain" $lines
Assert ($lines -contains "save written") "Launch can save" $lines
Assert ([bool]($lines -like "setting PSY_TWEAKS=shared_brain,*fix*")) "Launch enables the shared brain and bug fixes" $lines
Assert ([bool](Select-String -Path (Join-Path $game "brain-tumbler.ini") -SimpleMatch "fix_known_bugs = true")) "Launch writes multiplayer settings" $lines
Assert (-not ($lines -like "setting BRAIN_TUMBLER_HOST_FILE=?*")) "Launch opens the menu without hosting" $lines

$lines = Start-Game "Join a Game"
Assert ($lines -contains "setting BRAIN_TUMBLER_MULTIPLAYER=asleep") "Join starts on the shared brain" $lines
Assert ([bool]($lines -like "setting PSY_TWEAKS=shared_brain,start_join,*")) "Join opens the in-game join menu" $lines

# A leftover level, with empty files in place of converted ones
$packs = Join-Path $game "WorkResource\PCLevelPackFiles"
$null = New-Item -ItemType Directory -Force $packs
$null = "common.ppf", "ACTIONLAND.ppf", "ACTIONLAND.apf" | ForEach-Object { [IO.File]::WriteAllText((Join-Path $packs $_), "x") }
$manifest = [IO.File]::ReadAllText((Join-Path $root "tests\native\cut-content.txt")).Replace("`r`n", "`n")
[IO.File]::WriteAllText((Join-Path $packs "brain-tumbler-cut-content.txt"), $manifest)
$lines = Start-Game "Settings", "Cut Content", "Play Level"
Assert ([bool]($lines -like "setting PSY_TWEAKS=cut_level_actionland,*")) "Play Level starts the level" $lines
Assert ($lines -contains $graphics) "Play Level loads the graphics library" $lines
Assert ($lines -contains "save kept out") "A leftover level can't save" $lines

$lines = Start-Game "Settings", "Cut Content", "Visit"
Assert ([bool]($lines -like "setting PSY_TWEAKS=cut_level_museum_doors,*")) "Visit starts the museum" $lines
Assert ($lines -contains "save kept out") "The museum can't save" $lines

$lines = Start-Game "Host a Game", "Start Hosting"
$setup = Join-Path $env:APPDATA "BrainTumblerMultiplayer\hosting.json"
Assert ($lines -contains $mod) "Start Hosting loads the mod" $lines
Assert ($lines -contains "setting BRAIN_TUMBLER_MULTIPLAYER=1") "Start Hosting turns multiplayer on" $lines
Assert (-not ($lines -like "setting PSY_TWEAKS=?*")) "Start Hosting leaves the rules to the host" $lines
Assert ($lines -contains "setting BRAIN_TUMBLER_HOST_FILE=$setup") "Start Hosting gives the game its setup" $lines
Assert ((Get-Content $setup -Raw | ConvertFrom-Json).format -eq "brain-tumbler-hosting") "The hosting setup is saved" $lines
Assert (-not (Select-String -Path $setup -SimpleMatch '"password"')) "The hosting setup has no password" $lines

$lines = Start-Game "Launch"
Assert ($lines -contains "setting BRAIN_TUMBLER_MULTIPLAYER=asleep") "Launch goes back to the shared brain after hosting" $lines
Assert (-not ($lines -like "*cut_level*") -and -not (Select-String -Path (Join-Path $game "psygraphics.ini") -SimpleMatch "cut_level")) "Launch goes back to the story" $lines

# A dedicated server starts from the command line
$profiles = Join-Path $game "Profiles"
$null = New-Item -ItemType Directory -Force $profiles
$profile1 = Join-Path $profiles "Profile 1- Raz.ini"
$prefs = Join-Path $profiles "savegameprefs.ini"
[IO.File]::WriteAllText($profile1, "[Global]`r`nMusicVolume=0.8`r`n`r`n[Input]`r`nJump=Spacebar`r`n")
[IO.File]::WriteAllText($prefs, "LastSave=1`r`n")
Remove-Item $report -ErrorAction SilentlyContinue
$serverFile = Join-Path $game "my server.ini"
$server = Start-Process (Join-Path $InstallDir "multiplayer\BrainTumblerMultiplayer.exe") -ArgumentList "--server", "`"$serverFile`"", "--game-dir", "`"$game`"" -PassThru
$stopped = $server.WaitForExit(60000)
if (-not $stopped) { $server.Kill() }
$lines = @(Get-Content $report -ErrorAction SilentlyContinue)
Assert $stopped "The dedicated server stops when the game closes" $lines
Assert ($lines -contains $mod) "The dedicated server loads the mod" $lines
Assert ($lines -contains "setting BRAIN_TUMBLER_SERVER_FILE=$serverFile") "The dedicated server gets its settings file" $lines
Assert ([bool](Select-String -Path (Join-Path $game "brain-tumbler.ini") -SimpleMatch "dedicated_server = 1")) "The dedicated server has no player" $lines
$text = [IO.File]::ReadAllText($profile1)
Assert ($text -match "(?s)^\[Global\].*InvertCamVert=true.*\[Input\].*LookUp_Alt=JoyRotY") "Multiplayer adds a profile's missing settings to its own sections" $text
Assert ([regex]::Matches($text, "\[Global\]|\[Input\]").Count -eq 2) "Multiplayer doesn't repeat a profile's sections" $text
Assert ([IO.File]::ReadAllText($prefs) -eq "LastSave=1`r`n") "Multiplayer leaves the game's own preferences alone" $prefs
