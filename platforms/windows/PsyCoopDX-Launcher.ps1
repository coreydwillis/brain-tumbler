#Requires -Version 5.1
<#
.SYNOPSIS
    PsyCoopDX Native Windows GUI Launcher (Zero Dependencies)
    Host & Join cross-platform Psychonauts co-op sessions with Linux, macOS, and Windows.
#>
param(
    [Parameter(Position = 0)]
    [string]$JoinInvite = ""
)

Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
[System.Windows.Forms.Application]::EnableVisualStyles()

$AppVersion = "0.9.721"
$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$DiscoveryPort = 27778

$Characters = @(
    @{ Id = "raz";          Name = "Razputin Aquato - Psychic Acrobat" },
    @{ Id = "lili";         Name = "Lili Zanotto - Campground Rebel" },
    @{ Id = "dogen";        Name = "Dogen Boole - Telekinetic Tin-Foil Kid" },
    @{ Id = "sasha";        Name = "Sasha Nein - PSI-Blast Agent" },
    @{ Id = "milla";        Name = "Milla Vodello - Levitation Agent" },
    @{ Id = "ford";         Name = "Ford Cruller - Campground Grand Head" },
    @{ Id = "oleander";     Name = "Coach Oleander - Basic Braining Coach" },
    @{ Id = "boyd";         Name = "Boyd Cooper - Milkman Security Guard" },
    @{ Id = "straitjacket"; Name = "Straitjacket Raz - Asylum Disguise" },
    @{ Id = "bobby";        Name = "Bobby Zilch - Campground Bully" },
    @{ Id = "censor";       Name = "Censor - Mental Stamp Enforcer" },
    @{ Id = "sheegor";      Name = "Sheegor - Turtle Lady" },
    @{ Id = "loboto";       Name = "Dr. Loboto - Mad Brain Dentist" },
    @{ Id = "gman";         Name = "G-Man - Undercover Road Crew Agent" },
    @{ Id = "gloria";       Name = "Gloria Von Gouton - Theater Diva" },
    @{ Id = "fred";         Name = "Fred Bonaparte - Asylum Orderly" },
    @{ Id = "chloe";        Name = "Chloe Barge - Cosmic Stargazer" },
    @{ Id = "benny";        Name = "Benny Fideleo - Bobby's Sidekick" },
    @{ Id = "maloof";       Name = "Maloof Canola - Timid Camper" },
    @{ Id = "mikhail";      Name = "Mikhail Bulgakov - Bear Wrestler" },
    @{ Id = "phoebe";       Name = "Phoebe Love - Pyrokinetic Drummer" },
    @{ Id = "quentin";      Name = "Quentin Hedgemouse - Groovy Bassist" },
    @{ Id = "vernon";       Name = "Vernon Tripe - Storyteller Camper" },
    @{ Id = "matador";      Name = "El Odio - Velvetopia Matador" },
    @{ Id = "napoleon";     Name = "Napoleon Bonaparte - Waterloo Strategist" },
    @{ Id = "bvraz";        Name = "Velvetopia Raz - Blacklight Raz" },
    @{ Id = "ninjaford";    Name = "Ninja Ford - Stealth Master" },
    @{ Id = "chefford";     Name = "Chef Ford - Lodge Kitchen Cook" },
    @{ Id = "kidcoach";     Name = "Young Oleander - Boyhood Coach" },
    @{ Id = "cobra";        Name = "El Cobra - Velvetopia Luchador" },
    @{ Id = "butcher";      Name = "The Butcher - Meat Circus Boss" },
    @{ Id = "fredtshirt";   Name = "Casual Fred - Off-Duty Orderly" },
    @{ Id = "crystal";      Name = "Crystal Flowers - Cheerleader Camper" },
    @{ Id = "elton";        Name = "Elton Fir - Canoe Enthusiast" },
    @{ Id = "nils";         Name = "Nils Lutefisk - Romantic Camper" },
    @{ Id = "jt";           Name = "J.T. Hoofburger - Banjo Cowboy" },
    @{ Id = "kitty";        Name = "Kitty Bubai - Cheerleader Camper" },
    @{ Id = "franke";       Name = "Franke Athens - Cheerleader Camper" },
    @{ Id = "clem";         Name = "Clem Foote - Camp Cheer Captain" },
    @{ Id = "scoutford";    Name = "Scoutmaster Ford - Camp Badge Guide" },
    @{ Id = "skipperford";  Name = "Admiral Ford - Lake Boathouse Captain" },
    @{ Id = "tiger";        Name = "El Tiger - Velvetopia Luchador" },
    @{ Id = "dragon";       Name = "El Dragon - Velvetopia Luchador" },
    @{ Id = "eagle";        Name = "El Eagle - Velvetopia Luchador" },
    @{ Id = "edgar";        Name = "Edgar Teglee - Velvetopia Artist" },
    @{ Id = "crispin";      Name = "Crispin Whytehead - Asylum Gatekeeper" },
    @{ Id = "becky";        Name = "Becky - Theater Stagehand" },
    @{ Id = "jasper";       Name = "Jasper Rolls - Theater Critic" },
    @{ Id = "phantom";      Name = "The Phantom - Theater Saboteur" },
    @{ Id = "denmother";    Name = "Den Mother - Rainbow Scout Leader" },
    @{ Id = "squirt";       Name = "Rainbow Squirt - Girl Scout Agent" },
    @{ Id = "kochamara";    Name = "Kochamara - Ultra Coach Hero" },
    @{ Id = "knifethrower"; Name = "Knife Thrower - Meat Circus Performer" },
    @{ Id = "augustus";     Name = "Augustus Aquato - Circus Ringmaster" },
    @{ Id = "demonbunny";   Name = "Meat Circus Bunny - Haunted Plush" },
    @{ Id = "burlycensor";  Name = "Burly Censor - Heavy Mental Brawler" },
    @{ Id = "bulldog";      Name = "Bulldog Painter - Velvetopia Artist" },
    @{ Id = "knight";       Name = "Hearty Knight - Waterloo Vanguard" },
    @{ Id = "milka";        Name = "Milka Phage - Invisible Camper" },
    @{ Id = "chops";        Name = "James Chops - Camp DJ" }
)

$Worlds = @(
    @{ Code = "CAMA"; Name = "Campgrounds: Main Grounds (CAMA)" },
    @{ Code = "CAGP"; Name = "Campgrounds: GPC & Wilderness (CAGP)" },
    @{ Code = "CAKC"; Name = "Campgrounds: Kids' Cabins (CAKC)" },
    @{ Code = "CABH"; Name = "Campgrounds: Boathouse & Beach (CABH)" },
    @{ Code = "CARE"; Name = "Campgrounds: Reception Area (CARE)" },
    @{ Code = "CALI"; Name = "Campgrounds: Main Lodge (CALI)" },
    @{ Code = "CABU"; Name = "Campgrounds: Bunkhouse (CABU)" },
    @{ Code = "CAJA"; Name = "Campgrounds: Ford's Sanctuary (CAJA)" },
    @{ Code = "CASA"; Name = "Campgrounds: Sasha's Underground Lab (CASA)" },
    @{ Code = "LLLL"; Name = "Lake: Lair of the Lungfish (LLLL)" },
    @{ Code = "CAMA_NIGHT"; Name = "Campgrounds (Night): Main Grounds (CAMA_NIGHT)" },
    @{ Code = "CAGP_NIGHT"; Name = "Campgrounds (Night): GPC & Wilderness (CAGP_NIGHT)" },
    @{ Code = "CAKC_NIGHT"; Name = "Campgrounds (Night): Kids' Cabins (CAKC_NIGHT)" },
    @{ Code = "CABH_NIGHT"; Name = "Campgrounds (Night): Boathouse & Beach (CABH_NIGHT)" },
    @{ Code = "CARE_NIGHT"; Name = "Campgrounds (Night): Reception Area (CARE_NIGHT)" },
    @{ Code = "CALI_NIGHT"; Name = "Campgrounds (Night): Main Lodge (CALI_NIGHT)" },
    @{ Code = "ASGR"; Name = "Asylum: Grounds (ASGR)" },
    @{ Code = "ASCO"; Name = "Asylum: Lower Floors (ASCO)" },
    @{ Code = "ASUP"; Name = "Asylum: Upper Floors (ASUP)" },
    @{ Code = "ASLB"; Name = "Asylum: Dr. Loboto's Lab (ASLB)" },
    @{ Code = "ASRU"; Name = "Asylum: Ruins (ASRU)" },
    @{ Code = "BBA1"; Name = "Basic Braining: Course 1 (BBA1)" },
    @{ Code = "BBA2"; Name = "Basic Braining: Course 2 (BBA2)" },
    @{ Code = "BBLT"; Name = "Basic Braining: Finale (BBLT)" },
    @{ Code = "SACU"; Name = "Sasha's Shooting Gallery (SACU)" },
    @{ Code = "NIMP"; Name = "Brain Tumbler: The Woods (NIMP)" },
    @{ Code = "NIBA"; Name = "Brain Tumbler: Brain Tank (NIBA)" },
    @{ Code = "MIFL"; Name = "Milla's Dance Party: Lounge (MIFL)" },
    @{ Code = "MIMM"; Name = "Milla's Dance Party: Race (MIMM)" },
    @{ Code = "MILL"; Name = "Milla's Dance Party: Party (MILL)" },
    @{ Code = "LOMA"; Name = "Lungfishopolis (LOMA)" },
    @{ Code = "LOCB"; Name = "Lungfishopolis: Kochamara (LOCB)" },
    @{ Code = "MMI1"; Name = "The Milkman Conspiracy: Neighborhood (MMI1)" },
    @{ Code = "MMI2"; Name = "The Milkman Conspiracy: Book Depository (MMI2)" },
    @{ Code = "MMDM"; Name = "The Milkman Conspiracy: Den Mother (MMDM)" },
    @{ Code = "THMS"; Name = "Gloria's Theater: Stage (THMS)" },
    @{ Code = "THCW"; Name = "Gloria's Theater: Catwalks (THCW)" },
    @{ Code = "THFB"; Name = "Gloria's Theater: Boss (THFB)" },
    @{ Code = "WWMA"; Name = "Waterloo World (WWMA)" },
    @{ Code = "BVES"; Name = "Black Velvetopia: Sanctuary (BVES)" },
    @{ Code = "BVRB"; Name = "Black Velvetopia: Bull Run (BVRB)" },
    @{ Code = "BVMA"; Name = "Black Velvetopia: Matador Arena (BVMA)" },
    @{ Code = "BVWT"; Name = "Black Velvetopia: El Tiger (BVWT)" },
    @{ Code = "BVWE"; Name = "Black Velvetopia: El Eagle (BVWE)" },
    @{ Code = "BVWD"; Name = "Black Velvetopia: El Dragon (BVWD)" },
    @{ Code = "BVWC"; Name = "Black Velvetopia: El Cobra (BVWC)" },
    @{ Code = "MCTC"; Name = "Meat Circus: Tent City (MCTC)" },
    @{ Code = "MCBB"; Name = "Meat Circus: The Big Top (MCBB)" }
)

$Modes = @(
    @{ Id = "coop";             Name = "Co-op Campaign (Shared World & Progression)";       Summary = "CO-OP: Shared PSI powers, collectibles, breakables, F4 Psychic Rally (+2 health), and team Discovery Feed." },
    @{ Id = "freeroam";         Name = "Free-Roam Hangout (Open Sandbox)";                  Summary = "FREE-ROAM: Chill sandbox with all 8 PSI powers, key items & 48 maps unlocked! Drop portals (/townportal), emote (B), or /photo." },
    @{ Id = "hide_and_seek";    Name = "Hide & Seek (Seeker Freeze, Tags & Scores)";        Summary = "HIDE & SEEK: 20s Seeker freeze countdown, hidden radar opponents, +100/tag, +250 hider survival win." },
    @{ Id = "tag";              Name = "Psychic Tag (Timed Hot-Potato & Survival Points)";  Summary = "PSYCHIC TAG: 120s chase with 3s shield, +10 pts/2s survival, +25 pts to transfer IT." },
    @{ Id = "figment_hunt";     Name = "Figment Hunt (Collectible Race to 200 Pts)";        Summary = "FIGMENT HUNT: First to 200 pts wins (Figments +10, First Find +15, Cards/Vaults/Baggage +25)." },
    @{ Id = "king_of_the_mind"; Name = "King of the Mind (Hold Rotating Psychic Beacon)";   Summary = "KING OF THE MIND: Hold rotating golden 3D beacon (+10/s solo, +5/s contested). First to 150 pts wins." },
    @{ Id = "mental_race";      Name = "Mental Race (5-Checkpoint Circuit Race)";           Summary = "MENTAL RACE: Follow personal cyan 3D & radar beacons through 5 checkpoints (+25 each, +100 finish)." },
    @{ Id = "infection";        Name = "Censor Infection (Survive the Growing Censor Swarm)"; Summary = "CENSOR INFECTION: Alpha Censor morphs & hunts Survivors (+15/3s). Survive 90s (+250) or infect all." },
    @{ Id = "boss_rush";        Name = "Boss Rush (7-Boss Co-op Speedrun Gauntlet)"; Summary = "BOSS RUSH: Defeat all 7 Psychonauts bosses back-to-back with speedrun timer, All PSI Powers & Revive!" },
    @{ Id = "keep_away";        Name = "Psychic Crown (Golden Relic Keep-Away)"; Summary = "PSYCHIC CROWN: Hold the golden relic (+10 pts/s) and evade rivals; tag holder after 2.5s shield to steal (+25 pts)!" },
    @{ Id = "floor_is_lava";    Name = "Floor Is Lava (Rising Psychic Lava Survival)"; Summary = "FLOOR IS LAVA: Climb to high ground before each rising lava wave erupts! +30 pts/wave, +150 pts last standing!" },
    @{ Id = "freeze_tag";       Name = "Psychic Freeze Tag (Team Stasis & Thaw)"; Summary = "FREEZE TAG: Taggers freeze Runners (+25); unfrozen teammates touch frozen allies to thaw (+25 pts & 2.5s shield)!" },
    @{ Id = "hot_potato";       Name = "Psychic Hot Potato (Ticking Bomb Survival)"; Summary = "HOT POTATO: Pass the shrinking-fuse Psychic Bomb (+20 pts) before detonation eliminates the holder! Last standing wins (+150 pts)!" },
    @{ Id = "bounty_hunt";      Name = "Psychic Bounty Hunt (Most Wanted PvP)"; Summary = "BOUNTY HUNT: Hunt the pulsing red Most Wanted target for escalating 50-150 PT bounties! PvP auto-enables; first to target score wins!" },
    @{ Id = "battle_royale";    Name = "Psychic Battle Royale (Sky-Drop Survival)"; Summary = "BATTLE ROYALE: Float slowly from the sky into the map (WASD to steer), stay inside the shrinking Safe Zone, and be Last Mind Standing (+150 pts)!" }
)

function Sanitize-IniValue([string]$val, [int]$maxLen = 64) {
    if ($null -eq $val) { return "" }
    $clean = [Regex]::Replace($val, '[\x00-\x1F\x7F]', ' ').Trim()
    if ($clean.Length -gt $maxLen) { $clean = $clean.Substring(0, $maxLen) }
    return $clean
}

function Get-PsychonautsLauncherConfig {
    try {
        $cfgPath = Join-Path $env:APPDATA "Psychonauts Launcher\config.json"
        if (Test-Path -LiteralPath $cfgPath) {
            $parsed = Get-Content -LiteralPath $cfgPath -Raw -Encoding UTF8 | ConvertFrom-Json
            if ($parsed) { return $parsed }
        }
    } catch {}
    return $null
}

function Get-ValidPort([string]$raw, [int]$fallback = 27777) {
    $parsed = 0
    if ($null -ne $raw -and [int]::TryParse($raw.Trim(), [ref]$parsed) -and $parsed -ge 1 -and $parsed -le 65535) {
        return $parsed
    }
    return $fallback
}

function Apply-InheritedProfileFixes([string]$gameDir, $plCfg) {
    if (-not $plCfg) { return }
    $f = if ($plCfg.fixes) { $plCfg.fixes } else { @{} }
    $globalUpdates = @{}
    if ($null -eq $f.uninvert_camera -or $f.uninvert_camera) {
        # In Psychonauts (2005), true = modern uninverted 3rd-person camera; InvertFPCam=false = normal 1st-person
        $globalUpdates["InvertCamVert"] = "true"
        $globalUpdates["InvertCamHoriz"] = "true"
        $globalUpdates["InvertFPCam"] = "false"
    }
    if ($f.disable_smart_camera) { $globalUpdates["SmartCamera"] = "false" }
    $inputUpdates = @{}
    if ($null -eq $f.fix_controller_spin -or $f.fix_controller_spin) {
        $inputUpdates["LookUp_Alt"] = "JoyRotY"
        $inputUpdates["LookDown_Alt"] = "JoyRotY"
        $inputUpdates["LookLeft_Alt"] = "JoyRotX"
        $inputUpdates["LookRight_Alt"] = "JoyRotX"
    }
    if ($globalUpdates.Count -eq 0 -and $inputUpdates.Count -eq 0) { return }

    $profileRoots = @(
        (Join-Path $gameDir "Profiles"),
        (Join-Path $env:APPDATA "Psychonauts\Profiles")
    )
    foreach ($root in $profileRoots) {
        if (-not (Test-Path -LiteralPath $root)) { continue }
        Get-ChildItem -LiteralPath $root -Filter "*.ini" -Recurse -File -ErrorAction SilentlyContinue | ForEach-Object {
            try {
                $utf8NoBom = New-Object System.Text.UTF8Encoding($false)
                $raw = [System.IO.File]::ReadAllText($_.FullName, $utf8NoBom)
                if ($null -eq $raw) { $raw = "" }
                $nl = if ($raw.Contains("`r`n")) { "`r`n" } else { "`n" }
                $hadTrailingNl = $raw.EndsWith("`n") -or $raw.EndsWith("`r")
                $trimmedRaw = $raw -replace "(\r?\n)$", ""
                $lines = if ($trimmedRaw.Length -eq 0) { @() } else { $trimmedRaw -split "\r?\n" }
                $out = New-Object 'System.Collections.Generic.List[string]'
                $sec = ""
                $doneG = @{}; $doneI = @{}
                foreach ($line in $lines) {
                    $t = $line.Trim()
                    if ($t.StartsWith("[") -and $t.EndsWith("]")) {
                        if ($sec -eq "global") {
                            foreach ($k in $globalUpdates.Keys) { if (-not $doneG[$k.ToLower()]) { [void]$out.Add("$k=$($globalUpdates[$k])"); $doneG[$k.ToLower()] = $true } }
                        } elseif ($sec -eq "input") {
                            foreach ($k in $inputUpdates.Keys) { if (-not $doneI[$k.ToLower()]) { [void]$out.Add("$k=$($inputUpdates[$k])"); $doneI[$k.ToLower()] = $true } }
                        }
                        $sec = $t.Substring(1, $t.Length - 2).Trim().ToLower()
                        [void]$out.Add($line)
                        continue
                    }
                    if (($sec -eq "global" -or $sec -eq "input") -and $line.Contains("=") -and -not $t.StartsWith("#") -and -not $t.StartsWith(";")) {
                        $kp = $line.Split('=', 2)[0].Trim().ToLower()
                        $tbl = if ($sec -eq "global") { $globalUpdates } else { $inputUpdates }
                        $matched = $null
                        foreach ($k in $tbl.Keys) { if ($k.ToLower() -eq $kp) { $matched = $k; break } }
                        if ($matched) {
                            [void]$out.Add("$matched=$($tbl[$matched])")
                            if ($sec -eq "global") { $doneG[$kp] = $true } else { $doneI[$kp] = $true }
                            continue
                        }
                    }
                    [void]$out.Add($line)
                }
                if ($sec -eq "global") {
                    foreach ($k in $globalUpdates.Keys) { if (-not $doneG[$k.ToLower()]) { [void]$out.Add("$k=$($globalUpdates[$k])"); $doneG[$k.ToLower()] = $true } }
                } elseif ($sec -eq "input") {
                    foreach ($k in $inputUpdates.Keys) { if (-not $doneI[$k.ToLower()]) { [void]$out.Add("$k=$($inputUpdates[$k])"); $doneI[$k.ToLower()] = $true } }
                }
                $missingG = @($globalUpdates.Keys | Where-Object { -not $doneG[$_.ToLower()] })
                if ($missingG.Count -gt 0) {
                    [void]$out.Add("[Global]")
                    foreach ($k in $missingG) { [void]$out.Add("$k=$($globalUpdates[$k])") }
                }
                $missingI = @($inputUpdates.Keys | Where-Object { -not $doneI[$_.ToLower()] })
                if ($missingI.Count -gt 0) {
                    [void]$out.Add("[Input]")
                    foreach ($k in $missingI) { [void]$out.Add("$k=$($inputUpdates[$k])") }
                }
                $updated = ($out -join $nl) + $(if ($hadTrailingNl -or $raw.Length -eq 0) { $nl } else { "" })
                if ($updated -ne $raw) { [System.IO.File]::WriteAllText($_.FullName, $updated, $utf8NoBom) }
            } catch {}
        }
    }
}

function Find-PsychonautsDir {
    $candidates = New-Object 'System.Collections.Generic.List[string]'
    [void]$candidates.Add((Join-Path $ScriptDir "Psychonauts.exe"))
    $plCfg = Get-PsychonautsLauncherConfig
    if ($plCfg -and $plCfg.game_dir) {
        [void]$candidates.Add((Join-Path "$($plCfg.game_dir)" "Psychonauts.exe"))
    }

    # Auto-detect Steam installation & all secondary Steam library folders from libraryfolders.vdf
    $steamRoots = New-Object 'System.Collections.Generic.List[string]'
    try {
        $regPath = (Get-ItemProperty -Path "HKCU:\Software\Valve\Steam" -Name "SteamPath" -ErrorAction SilentlyContinue).SteamPath
        if ($regPath) { [void]$steamRoots.Add(($regPath -replace '/', '\')) }
    } catch {}
    foreach ($defRoot in @("C:\Program Files (x86)\Steam", "C:\Program Files\Steam", "D:\Steam")) {
        if (-not $steamRoots.Contains($defRoot)) { [void]$steamRoots.Add($defRoot) }
    }
    foreach ($root in $steamRoots) {
        [void]$candidates.Add((Join-Path $root "steamapps\common\Psychonauts\Psychonauts.exe"))
        $vdf = Join-Path $root "steamapps\libraryfolders.vdf"
        if (Test-Path -LiteralPath $vdf) {
            try {
                $vdfText = Get-Content -LiteralPath $vdf -Raw -Encoding UTF8
                foreach ($m in [Regex]::Matches($vdfText, '"path"\s+"([^"]+)"')) {
                    $libPath = $m.Groups[1].Value.Replace('\\', '\').Trim()
                    if ($libPath) {
                        [void]$candidates.Add((Join-Path $libPath "steamapps\common\Psychonauts\Psychonauts.exe"))
                    }
                }
            } catch {}
        }
    }

    foreach ($extra in @(
        "D:\SteamLibrary\steamapps\common\Psychonauts\Psychonauts.exe",
        "E:\SteamLibrary\steamapps\common\Psychonauts\Psychonauts.exe",
        "C:\GOG Games\Psychonauts\Psychonauts.exe",
        "C:\Program Files (x86)\GOG Galaxy\Games\Psychonauts\Psychonauts.exe",
        "D:\GOG Games\Psychonauts\Psychonauts.exe"
    )) {
        [void]$candidates.Add($extra)
    }

    foreach ($exe in $candidates) {
        if ($exe -and (Test-Path -LiteralPath $exe)) {
            return Split-Path -Parent $exe
        }
    }
    return ""
}

function Get-LocalLanIp {
    try {
        $sock = New-Object System.Net.Sockets.Socket([System.Net.Sockets.AddressFamily]::InterNetwork, [System.Net.Sockets.SocketType]::Dgram, [System.Net.Sockets.ProtocolType]::Udp)
        $sock.Connect("8.8.8.8", 80)
        $ip = ([System.Net.IPEndPoint]$sock.LocalEndPoint).Address.ToString()
        $sock.Close()
        return $ip
    } catch {
        return "127.0.0.1"
    }
}

function Encode-InviteCode([string]$ip, [int]$port) {
    try {
        $addr = [System.Net.IPAddress]::Parse($ip)
        $b = $addr.GetAddressBytes()
        if ($b.Length -ne 4) { return "PSY-LOCAL" }
        $pHi = [byte](($port -shr 8) -band 0xFF)
        $pLo = [byte]($port -band 0xFF)
        return ("PSY-{0:X2}{1:X2}-{2:X2}{3:X2}-{4:X2}{5:X2}" -f $b[0], $b[1], $b[2], $b[3], $pHi, $pLo)
    } catch {
        return "PSY-LOCAL"
    }
}

function Decode-InviteCode([string]$code) {
    $clean = ($code.Trim().ToUpper() -replace '^PSY-', '' -replace '[-\s]+', '')
    if ($clean -notmatch '^[0-9A-F]{12}$') { return $null }
    $ip = "{0}.{1}.{2}.{3}" -f [Convert]::ToInt32($clean.Substring(0,2),16),
                               [Convert]::ToInt32($clean.Substring(2,2),16),
                               [Convert]::ToInt32($clean.Substring(4,2),16),
                               [Convert]::ToInt32($clean.Substring(6,2),16)
    $port = ([Convert]::ToInt32($clean.Substring(8,2),16) -shl 8) -bor [Convert]::ToInt32($clean.Substring(10,2),16)
    if ($port -lt 1 -or $port -gt 65535) { return $null }
    return @{ Ip = $ip; Port = $port }
}

function Scan-LanLobbies([int]$timeoutMs = 1800) {
    $found = @{}
    $localLan = Get-LocalLanIp
    $localSub = if ($localLan -match '^(\d+\.\d+\.\d+)\.') { $Matches[1] } else { "" }
    $udp = $null
    try {
        $udp = New-Object System.Net.Sockets.UdpClient
        $udp.Client.SetSocketOption([System.Net.Sockets.SocketOptionLevel]::Socket, [System.Net.Sockets.SocketOptionName]::ReuseAddress, $true)
        $udp.Client.Bind((New-Object System.Net.IPEndPoint([System.Net.IPAddress]::Any, $DiscoveryPort)))
        $udp.Client.ReceiveTimeout = 200
        $sw = [System.Diagnostics.Stopwatch]::StartNew()
        while ($sw.ElapsedMilliseconds -lt $timeoutMs) {
            try {
                $ep = New-Object System.Net.IPEndPoint([System.Net.IPAddress]::Any, 0)
                $bytes = $udp.Receive([ref]$ep)
                $text = [System.Text.Encoding]::UTF8.GetString($bytes)
                if ($text.StartsWith("PSYCOOP1|")) {
                    $parts = $text.Split('|')
                    if ($parts.Length -ge 7) {
                        $parsedPort = 0
                        if (-not [int]::TryParse($parts[1], [ref]$parsedPort) -or $parsedPort -lt 1 -or $parsedPort -gt 65535) { continue }
                        $senderIp = $ep.Address.ToString()
                        # Deduplicate multi-NIC hosts (Ethernet + Wi-Fi) by hostName + port
                        $key = "$($parts[6].Trim().ToLower()):$parsedPort"
                        $chosenIp = $senderIp
                        if ($found.ContainsKey($key) -and $found[$key].Ip -ne $senderIp) {
                            $exSame = $localSub -and $found[$key].Ip.StartsWith("$localSub.")
                            $newSame = $localSub -and $senderIp.StartsWith("$localSub.")
                            if ($exSame -and -not $newSame) { $chosenIp = $found[$key].Ip }
                        }
                        $hasPw = ($parts.Length -ge 8) -and ($parts[7].Trim() -eq "1")
                        $sname = if ($parts.Length -ge 9 -and $parts[8].Trim()) { $parts[8].Trim() } else { "$($parts[6])'s Lobby" }
                        $found[$key] = @{
                            Ip = $chosenIp
                            Port = $parsedPort
                            Players = "$($parts[2])/$($parts[3])"
                            Mode = $parts[4]
                            Level = $parts[5]
                            Host = $parts[6]
                            HasPassword = $hasPw
                            ServerName = $sname
                        }
                    }
                }
            } catch [System.Net.Sockets.SocketException] {
                # timeout slice
            }
        }
    } catch {
        # port busy or firewall
    } finally {
        if ($udp) { $udp.Close() }
    }
    return ,@($found.Values)
}

function Test-WordBlocked([string]$candidate) {
    if (-not $candidate) { return $false }
    if (-not $script:WordFilterLoaded) {
        $script:WordFilterLoaded = $true
        $script:BlockedWords = New-Object 'System.Collections.Generic.HashSet[string]'
        $script:BlockedPhrases = New-Object 'System.Collections.Generic.List[string]'
        $cacheDir = Join-Path $env:LOCALAPPDATA "PsyCoopDX"
        $cacheFile = Join-Path $cacheDir "word_filter_cache.txt"
        $needFetch = $true
        if (Test-Path -LiteralPath $cacheFile) {
            try {
                if (((Get-Date) - (Get-Item -LiteralPath $cacheFile).LastWriteTime).TotalDays -lt 7) { $needFetch = $false }
            } catch {}
        }
        if ($needFetch) {
            try {
                [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
                $url = "https://raw.githubusercontent.com/LDNOOBW/List-of-Dirty-Naughty-Obscene-and-Otherwise-Bad-Words/master/en"
                $txt = Invoke-RestMethod -Uri $url -Headers @{ "User-Agent" = "PsyCoopDX-WinLauncher/$AppVersion" } -TimeoutSec 6
                if ($txt -and $txt.Length -le 524288) {
                    New-Item -ItemType Directory -Path $cacheDir -Force | Out-Null
                    Set-Content -LiteralPath $cacheFile -Value $txt -Encoding UTF8
                }
            } catch {}
        }
        if (Test-Path -LiteralPath $cacheFile) {
            try {
                $cachedLines = Get-Content -LiteralPath $cacheFile -Encoding UTF8
                if ($cachedLines) {
                    foreach ($line in $cachedLines) {
                        if ($null -eq $line) { continue }
                        $t = $line.Trim()
                        if (-not $t -or $t.StartsWith("#")) { continue }
                        $norm = Normalize-FilterText $t
                        if ($norm.Length -lt 2) { continue }
                        if ($norm.Contains(" ")) { [void]$script:BlockedPhrases.Add($norm) }
                        else { [void]$script:BlockedWords.Add($norm) }
                    }
                }
            } catch {}
        }
    }
    $n = Normalize-FilterText $candidate
    if (-not $n) { return $false }
    $padded = " $n "
    foreach ($ph in $script:BlockedPhrases) {
        if ($padded.Contains(" $ph ")) { return $true }
    }
    foreach ($tok in $n.Split(' ')) {
        if ($script:BlockedWords.Contains($tok)) { return $true }
    }
    $compact = $n.Replace(" ", "")
    if ($compact.Length -ge 4 -and $script:BlockedWords.Contains($compact)) { return $true }
    return $false
}

function Normalize-FilterText([string]$raw) {
    if (-not $raw) { return "" }
    $s = $raw.ToLowerInvariant().Replace('@','a').Replace('4','a').Replace('3','e').Replace('1','i').Replace('0','o').Replace('$','s').Replace('5','s').Replace('7','t')
    $s = [Regex]::Replace($s, '[^a-z0-9]+', ' ').Trim()
    return $s
}

function New-PsyRoomCode {
    $prefixes = @("CAMP", "MIND", "VELV", "MILK", "PSI", "BRAIN", "ROCK", "LUNG", "CUBE", "VAULT")
    $p = $prefixes[(Get-Random -Minimum 0 -Maximum $prefixes.Count)]
    $n = Get-Random -Minimum 100 -Maximum 1000
    return "$p-$n"
}

function Parse-RelayHostPort([string]$raw, [int]$defaultPort = 27779) {
    $s = if ($raw) { $raw.Trim() } else { "" }
    if (-not $s) { return $null }
    if ($s.ToLowerInvariant().StartsWith("udp://")) { $s = $s.Substring(6).Trim() }
    if ($s.Contains("://") -or $s.Contains("/") -or $s -match '\s') { return $null }
    $h = $s; $p = $defaultPort
    if ($s -match '^([^:]+):(\d+)$') {
        $h = $Matches[1].Trim()
        $parsedP = 0
        if (-not [int]::TryParse($Matches[2], [ref]$parsedP) -or $parsedP -lt 1 -or $parsedP -gt 65535) { return $null }
        $p = $parsedP
    } elseif ($s.Contains(":")) {
        return $null
    }
    if (-not $h -or $h -match '^\d+$' -or $h.Length -gt 253) { return $null }
    if ($h -notmatch '^[A-Za-z0-9](?:[A-Za-z0-9-]{0,61}[A-Za-z0-9])?(?:\.[A-Za-z0-9](?:[A-Za-z0-9-]{0,61}[A-Za-z0-9])?)*$') { return $null }
    return @{ Host = $h; Port = $p }
}

function Get-RelayError([string]$raw) {
    $s = if ($raw) { $raw.Trim() } else { "" }
    if (-not $s) { return "Enter a PsyNet relay server address (e.g. relay.example.com:27779)." }
    if ($s -match '^\d+$') { return "'$s' is a port number, not a server address. Include the hostname or IP (e.g. myserver.com:$s)." }
    return "Invalid relay address. Use hostname:port or IP:port (e.g. relay.example.com:27779)."
}

function Parse-OnlineInvite([string]$raw) {
    $s = if ($raw) { $raw.Trim() } else { "" }
    if (-not $s) { return $null }
    if ($s.ToLowerInvariant().StartsWith("psycoop://")) {
        $rest = $s.Substring(10).Trim()
        if ($rest -match '^([^/]+)/([A-Za-z0-9_-]{2,32})/?$') {
            $parsed = Parse-RelayHostPort $Matches[1] 27779
            $rc = $Matches[2]
            if ($parsed -and $rc -notmatch '^\d+$') {
                return @{ RoomCode = $rc; Host = $parsed.Host; Port = $parsed.Port }
            }
        }
        return $null
    }
    if ($s -match '^([A-Za-z0-9_-]{2,32})@(.+)$') {
        $rc = $Matches[1]
        $parsed = Parse-RelayHostPort $Matches[2] 27779
        if ($parsed -and $rc -notmatch '^\d+$') {
            return @{ RoomCode = $rc; Host = $parsed.Host; Port = $parsed.Port }
        }
    }
    return $null
}

function Test-RelayServer([string]$relaySpec) {
    $parsed = Parse-RelayHostPort $relaySpec 27779
    if (-not $parsed) {
        return @{ Reachable = $false; LatencyMs = 0; PublicRooms = 0; Message = (Get-RelayError $relaySpec) }
    }
    $udp = $null
    try {
        $udp = New-Object System.Net.Sockets.UdpClient
        $udp.Client.ReceiveTimeout = 1200
        $sw = [System.Diagnostics.Stopwatch]::StartNew()
        $req = [System.Text.Encoding]::UTF8.GetBytes("PSYRELAY1|PING")
        [void]$udp.Send($req, $req.Length, $parsed.Host, $parsed.Port)
        $ep = New-Object System.Net.IPEndPoint([System.Net.IPAddress]::Any, 0)
        $bytes = $udp.Receive([ref]$ep)
        $ms = [Math]::Max(1, [int]$sw.ElapsedMilliseconds)
        $line = [System.Text.Encoding]::UTF8.GetString($bytes).Trim()
        $parts = $line.Split('|')
        if ($parts.Length -ge 2 -and $parts[0] -eq "PSYRELAY1" -and $parts[1] -eq "PONG") {
            $pub = 0
            if ($parts.Length -ge 3) { [void][int]::TryParse($parts[2], [ref]$pub) }
            $label = if ($parts.Length -ge 5 -and $parts[4].Trim()) { "$($parts[4].Trim()) - " } else { "" }
            $motd = if ($parts.Length -ge 6 -and $parts[5].Trim()) { " | $($parts[5].Trim())" } else { "" }
            $noun = if ($pub -eq 1) { "public server" } else { "public servers" }
            return @{ Reachable = $true; LatencyMs = $ms; PublicRooms = $pub; Message = "${label}Online ($ms ms) - $pub $noun$motd" }
        }
        return @{ Reachable = $false; LatencyMs = 0; PublicRooms = 0; Message = "Unexpected response from $($parsed.Host):$($parsed.Port)." }
    } catch {
        return @{ Reachable = $false; LatencyMs = 0; PublicRooms = 0; Message = "No response from $($parsed.Host):$($parsed.Port) (is psycoop_relay running on UDP $($parsed.Port)?)." }
    } finally {
        if ($udp) { $udp.Close() }
    }
}

function Query-RelayLobbies([string]$relaySpec) {
    $parsed = Parse-RelayHostPort $relaySpec 27779
    if (-not $parsed) {
        return @{ Reachable = $false; LatencyMs = 0; Lobbies = @(); Message = (Get-RelayError $relaySpec) }
    }
    $rHost = $parsed.Host; $rPort = $parsed.Port
    $found = @{}
    $reachable = $false
    $latencyMs = 0
    $udp = $null
    try {
        $udp = New-Object System.Net.Sockets.UdpClient
        $udp.Client.ReceiveTimeout = 350
        $sw = [System.Diagnostics.Stopwatch]::StartNew()
        $req = [System.Text.Encoding]::UTF8.GetBytes("PSYRELAY1|LIST")
        [void]$udp.Send($req, $req.Length, $rHost, $rPort)
        while ($sw.ElapsedMilliseconds -lt 1200) {
            try {
                $ep = New-Object System.Net.IPEndPoint([System.Net.IPAddress]::Any, 0)
                $bytes = $udp.Receive([ref]$ep)
                if ($latencyMs -eq 0) { $latencyMs = [Math]::Max(1, [int]$sw.ElapsedMilliseconds) }
                $line = [System.Text.Encoding]::UTF8.GetString($bytes).Trim()
                $parts = $line.Split('|')
                if ($parts.Length -ge 2 -and $parts[0] -eq "PSYRELAY1" -and $parts[1] -eq "LIST_END") {
                    $reachable = $true
                    break
                }
                if ($parts.Length -ge 10 -and $parts[0] -eq "PSYRELAY1" -and $parts[1] -eq "LOBBY") {
                    $reachable = $true
                    $parsedPort = 0
                    if (-not [int]::TryParse($parts[4], [ref]$parsedPort) -or $parsedPort -lt 1 -or $parsedPort -gt 65535) { continue }
                    $hasPw = ($parts.Length -ge 11 -and $parts[10] -eq "1")
                    $sName = if ($parts.Length -ge 12 -and $parts[11].Trim()) { $parts[11].Trim() } else { "$($parts[9])'s Lobby" }
                    if ((Test-WordBlocked $sName) -or (Test-WordBlocked $parts[9])) { continue }
                    $found[$parts[2]] = @{
                        RoomCode    = $parts[2]
                        Ip          = $parts[3]
                        Port        = $parsedPort
                        Players     = "$($parts[5])/$($parts[6])"
                        Mode        = $parts[7]
                        Level       = $parts[8]
                        Host        = $parts[9]
                        HasPassword = $hasPw
                        ServerName  = $sName
                        RelayHost   = $rHost
                        RelayPort   = $rPort
                    }
                }
            } catch [System.Net.Sockets.SocketException] {
                if ($found.Count -gt 0) { break }
            }
        }
    } catch {
        return @{ Reachable = $false; LatencyMs = 0; Lobbies = @(); Message = "Could not reach ${rHost}:${rPort} ($($_.Exception.Message))." }
    } finally {
        if ($udp) { $udp.Close() }
    }
    $list = @($found.Values)
    if ($reachable) {
        $noun = if ($list.Count -eq 1) { "public server" } else { "public servers" }
        return @{ Reachable = $true; LatencyMs = $latencyMs; Lobbies = $list; Message = "Online ($latencyMs ms) - $($list.Count) $noun" }
    }
    return @{ Reachable = $false; LatencyMs = 0; Lobbies = @(); Message = "No response from ${rHost}:${rPort}. Check address or start psycoop_relay." }
}

function Launch-PsyCoop([hashtable]$opts) {
    $gameDir = $opts.GameDir.Trim()
    if (-not $gameDir -or -not (Test-Path -LiteralPath (Join-Path $gameDir "Psychonauts.exe"))) {
        [System.Windows.Forms.MessageBox]::Show(
            "Please select a valid Psychonauts folder containing Psychonauts.exe.",
            "PsyCoopDX", "OK", "Warning") | Out-Null
        return
    }

    $srcDll = Join-Path $ScriptDir "dinput8.dll"
    $dstDll = Join-Path $gameDir "dinput8.dll"
    $samePath = (Test-Path -LiteralPath $srcDll) -and (Test-Path -LiteralPath $dstDll) -and
                ([System.IO.Path]::GetFullPath($srcDll) -ieq [System.IO.Path]::GetFullPath($dstDll))
    $alreadyIdentical = $false
    if ((Test-Path -LiteralPath $srcDll) -and (Test-Path -LiteralPath $dstDll) -and -not $samePath) {
        try {
            $h1 = (Get-FileHash -LiteralPath $srcDll -Algorithm SHA256).Hash
            $h2 = (Get-FileHash -LiteralPath $dstDll -Algorithm SHA256).Hash
            if ($h1 -and $h1 -eq $h2) { $alreadyIdentical = $true }
        } catch {}
    }
    if ((Test-Path -LiteralPath $srcDll) -and -not $samePath -and -not $alreadyIdentical) {
        try {
            Copy-Item -LiteralPath $srcDll -Destination $dstDll -Force
        } catch {
            if (-not (Test-Path -LiteralPath $dstDll)) {
                [System.Windows.Forms.MessageBox]::Show(
                    "Could not copy dinput8.dll into the game folder:`n$($_.Exception.Message)",
                    "PsyCoopDX", "OK", "Error") | Out-Null
                return
            }
        }
    } elseif (-not (Test-Path -LiteralPath $dstDll)) {
        [System.Windows.Forms.MessageBox]::Show(
            "dinput8.dll was not found next to this launcher or in the Psychonauts folder.",
            "PsyCoopDX", "OK", "Error") | Out-Null
        return
    }

    $iniPath = Join-Path $gameDir "psycoopdx.ini"
    $modeStr = Sanitize-IniValue $opts.Mode 16
    $hostIp  = Sanitize-IniValue $opts.HostIp 64
    $portVal = Get-ValidPort "$($opts.Port)" 27777
    $pName   = Sanitize-IniValue $opts.PlayerName 32
    if (-not $pName) { $pName = "Raz" }
    $sName   = if ($opts.ServerName) { (Sanitize-IniValue $opts.ServerName).Replace('|', '-') } else { "" }
    $rHost   = if ($opts.RelayHost) { Sanitize-IniValue $opts.RelayHost } else { "" }
    $rPort   = if ($opts.RelayPort) { [Math]::Max(1, [Math]::Min(65535, [int]$opts.RelayPort)) } else { 27779 }
    $rCode   = if ($opts.RoomCode) { [Regex]::Replace("$($opts.RoomCode)", '[^A-Za-z0-9_-]', '') } else { "" }
    $pubVal  = if ($null -ne $opts.PublicListing -and -not $opts.PublicListing) { "false" } else { "true" }
    $pwVal   = if ($opts.Password) { Sanitize-IniValue $opts.Password } else { "" }

    if ((Test-WordBlocked $pName) -or (Test-WordBlocked $sName) -or (Test-WordBlocked $rCode)) {
        [System.Windows.Forms.MessageBox]::Show(
            "Player Name, Server Name, or Room Code contains blocked language. Please choose a different name.",
            "PsyCoopDX", "OK", "Warning") | Out-Null
        return
    }

    $charId  = Sanitize-IniValue $opts.Character
    $gMode   = Sanitize-IniValue $opts.Gamemode
    $level   = Sanitize-IniValue $opts.StartLevel
    $skipVal = if ($opts.SkipIntro) { "true" } else { "false" }
    $keepVal = if ($opts.KeepCutscenes) { "true" } else { "false" }
    $allPowVal = if ($opts.UnlockAllPowers) { "true" } else { "false" }
    $allItemsVal = if ($opts.UnlockAllItems) { "true" } else { "false" }
    $collVal = if ($opts.PlayerCollision) { "true" } else { "false" }
    $ffVal = if ($opts.FriendlyFire) { "true" } else { "false" }
    $eDmgVal = if ($opts.EnemyDamagePct) { [Math]::Max(50, [Math]::Min(400, [int]$opts.EnemyDamagePct)) } else { 100 }
    $eHpVal = if ($opts.EnemyHealthPct) { [Math]::Max(50, [Math]::Min(500, [int]$opts.EnemyHealthPct)) } else { 100 }
    $eSpdVal = if ($opts.EnemySpeedPct) { [Math]::Max(50, [Math]::Min(250, [int]$opts.EnemySpeedPct)) } else { 100 }
    $gravVal = if ($opts.GravityPct) { [Math]::Max(25, [Math]::Min(200, [int]$opts.GravityPct)) } else { 100 }
    $pSpdVal = if ($opts.PlayerSpeedPct) { [Math]::Max(50, [Math]::Min(250, [int]$opts.PlayerSpeedPct)) } else { 100 }
    $pScaleVal = if ($opts.PlayerScalePct) { [Math]::Max(50, [Math]::Min(175, [int]$opts.PlayerScalePct)) } else { 100 }
    $oneHitVal = if ($opts.OneHitKo) { "true" } else { "false" }
    $enemiesAtkVal = if ($null -ne $opts.EnemiesAttack -and -not $opts.EnemiesAttack) { "false" } else { "true" }
    $atkPassiveVal = if ($null -ne $opts.AttackPassiveAnimals -and -not $opts.AttackPassiveAnimals) { "false" } else { "true" }
    $peacefulAggVal = if ($opts.PeacefulAggressiveAnimals) { "true" } else { "false" }
    $reviveVal = if ($null -ne $opts.CoopRevive -and -not $opts.CoopRevive) { "false" } else { "true" }
    $sharedHealVal = if ($null -ne $opts.SharedHealing -and -not $opts.SharedHealing) { "false" } else { "true" }
    $radarOn = if ($null -ne $opts.ShowRadar) { [bool]$opts.ShowRadar } elseif ($null -ne $script:chkShowRadar) { [bool]$script:chkShowRadar.Checked } else { $true }
    $compactOn = if ($null -ne $opts.CompactHud) { [bool]$opts.CompactHud } elseif ($null -ne $script:chkCompactHud) { [bool]$script:chkCompactHud.Checked } else { $false }
    $showRadarVal = if ($radarOn) { "true" } else { "false" }
    $compactHudVal = if ($compactOn) { "true" } else { "false" }
    $portalVal = if ($null -ne $opts.HubWarpPortal -and -not $opts.HubWarpPortal) { "false" } else { "true" }
    $storyIntroVal = if ($opts.ShowStoryIntro) { "true" } else { "false" }
    $freeRoamVal = if ($opts.FreeRoamOverride) { "true" } else { "false" }
    $saveSlotVal = if ($opts.CoopSaveSlot) { [Regex]::Replace("$($opts.CoopSaveSlot)".ToLower(), '[^a-z0-9_-]', '') } else { "" }
    $hideTimeVal = if ($opts.HideTimeSec) { [Math]::Max(5, [Math]::Min(120, [int]$opts.HideTimeSec)) } else { 20 }
    $roundTimeVal = if ($opts.RoundTimeSec) { [Math]::Max(30, [Math]::Min(600, [int]$opts.RoundTimeSec)) } else { 180 }
    $caughtVal = if ($null -ne $opts.CaughtJoinSeekers -and -not $opts.CaughtJoinSeekers) { "false" } else { "true" }
    $initSeekVal = if ($opts.InitialSeekers) { [Math]::Max(1, [Math]::Min(3, [int]$opts.InitialSeekers)) } else { 1 }
    $seekerMapVal = if ($opts.SeekerStartMap) { Sanitize-IniValue $opts.SeekerStartMap 16 } else { "CAMA" }
    $tagShieldVal = if ($opts.TagShieldSec) { [Math]::Max(1, [Math]::Min(10, [int]$opts.TagShieldSec)) } else { 3 }
    $scoreGoalVal = if ($opts.ScoreGoal) { [Math]::Max(50, [Math]::Min(1000, [int]$opts.ScoreGoal)) } else { 200 }

    $iniLines = @(
        "[psycoopdx]"
        "mode = $modeStr"
        "host = $hostIp"
        "port = $portVal"
        "name = $pName"
        "character = $charId"
        "gamemode = $gMode"
        "skip_intro = $skipVal"
        "keep_cutscenes = $keepVal"
        "start_level = $level"
        "relay_host = $rHost"
        "relay_port = $rPort"
        "room_code = $rCode"
        "server_name = $sName"
        "public_listing = $pubVal"
        "unlock_all_powers = $allPowVal"
        "unlock_all_items = $allItemsVal"
        "player_collision = $collVal"
        "friendly_fire = $ffVal"
        "enemy_damage_pct = $eDmgVal"
        "enemy_health_pct = $eHpVal"
        "enemy_speed_pct = $eSpdVal"
        "gravity_pct = $gravVal"
        "player_speed_pct = $pSpdVal"
        "player_scale_pct = $pScaleVal"
        "one_hit_ko = $oneHitVal"
        "enemies_attack = $enemiesAtkVal"
        "attack_passive_animals = $atkPassiveVal"
        "peaceful_aggressive_animals = $peacefulAggVal"
        "coop_revive = $reviveVal"
        "shared_healing = $sharedHealVal"
        "show_radar = $showRadarVal"
        "compact_hud = $compactHudVal"
        "hub_warp_portal = $portalVal"
        "show_story_intro = $storyIntroVal"
        "free_roam_override = $freeRoamVal"
        "coop_save_slot = $saveSlotVal"
        "hide_time_sec = $hideTimeVal"
        "round_time_sec = $roundTimeVal"
        "caught_join_seekers = $caughtVal"
        "initial_seekers = $initSeekVal"
        "seeker_start_map = $seekerMapVal"
        "tag_shield_sec = $tagShieldVal"
        "score_goal = $scoreGoalVal"
    )
    $utf8NoBom = New-Object System.Text.UTF8Encoding($false)
    try {
        [System.IO.File]::WriteAllText($iniPath, ($iniLines -join "`r`n") + "`r`n", $utf8NoBom)
    } catch {
        [System.Windows.Forms.MessageBox]::Show(
            "Could not write psycoopdx.ini to '$gameDir'.`r`n`r`nIf Psychonauts is installed in Program Files, right-click PsyCoopDX-Launcher.bat and choose 'Run as administrator' (or move the game to a user-writable folder).`r`n`r`nError: $($_.Exception.Message)",
            "Permissions Error", "OK", "Error"
        ) | Out-Null
        return
    }

    $psi = New-Object System.Diagnostics.ProcessStartInfo
    $psi.FileName = Join-Path $gameDir "Psychonauts.exe"
    $psi.WorkingDirectory = $gameDir
    $psi.UseShellExecute = $false
    # Inherit Psychonauts Launcher modernization fixes & extra args if installed on this PC
    $plCfg = Get-PsychonautsLauncherConfig
    if ($plCfg) {
        Apply-InheritedProfileFixes $gameDir $plCfg
        if ($plCfg.extra_args) { $psi.Arguments = "$($plCfg.extra_args)".Trim() }
        $fixesObj = if ($plCfg.fixes) { $plCfg.fixes } else { @{} }
        $uninv = ($null -eq $fixesObj.uninvert_camera -or $fixesObj.uninvert_camera)
        if ($plCfg.enhanced_graphics) {
            $eg = $plCfg.enhanced_graphics
            if ($eg.lod_mode) { $psi.EnvironmentVariables["PSY_GFX_LOD"] = "$($eg.lod_mode)" }
            if ($null -ne $eg.draw_distance_scale) { $psi.EnvironmentVariables["PSY_GFX_DRAW_DIST"] = ([double]$eg.draw_distance_scale).ToString("0.00", [System.Globalization.CultureInfo]::InvariantCulture) }
            if ($eg.fog_mode) { $psi.EnvironmentVariables["PSY_GFX_FOG"] = "$($eg.fog_mode)" }
            if ($null -ne $eg.anisotropic_filtering) { $psi.EnvironmentVariables["PSY_GFX_AF"] = "$([int]$eg.anisotropic_filtering)" }
            if ($null -ne $eg.msaa_samples) { $psi.EnvironmentVariables["PSY_GFX_MSAA"] = "$([int]$eg.msaa_samples)" }
            if ($null -ne $eg.texture_lod_bias) { $psi.EnvironmentVariables["PSY_GFX_MIP_BIAS"] = ([double]$eg.texture_lod_bias).ToString("0.00", [System.Globalization.CultureInfo]::InvariantCulture) }
            if ($null -ne $eg.fov_override) { $psi.EnvironmentVariables["PSY_GFX_FOV"] = "$([int]$eg.fov_override)" }
            if ($null -ne $eg.hud_scale) { $psi.EnvironmentVariables["PSY_GFX_HUD_SCALE"] = ([double]$eg.hud_scale).ToString("0.00", [System.Globalization.CultureInfo]::InvariantCulture) }
            if ($null -ne $eg.hud_fix_aspect) { $psi.EnvironmentVariables["PSY_GFX_HUD_ASPECT"] = if ($eg.hud_fix_aspect) { "1" } else { "0" } }
            if ($null -ne $eg.blur_quality) { $psi.EnvironmentVariables["PSY_GFX_BLUR_QUALITY"] = "$([int]$eg.blur_quality)" }
            if ($null -ne $eg.shadow_resolution) { $psi.EnvironmentVariables["PSY_GFX_SHADOW_RES"] = "$([int]$eg.shadow_resolution)" }
            if ($null -ne $eg.shadow_distance_scale) { $psi.EnvironmentVariables["PSY_GFX_SHADOW_DIST"] = ([double]$eg.shadow_distance_scale).ToString("0.00", [System.Globalization.CultureInfo]::InvariantCulture) }
            if ($null -ne $eg.alpha_to_coverage) { $psi.EnvironmentVariables["PSY_GFX_ALPHA_TO_COV"] = if ($eg.alpha_to_coverage) { "1" } else { "0" } }
            if ($null -ne $eg.trilinear_filtering) { $psi.EnvironmentVariables["PSY_GFX_TRILINEAR"] = if ($eg.trilinear_filtering) { "1" } else { "0" } }
            if ($null -ne $eg.disable_bloom) { $psi.EnvironmentVariables["PSY_GFX_NO_BLOOM"] = if ($eg.disable_bloom) { "1" } else { "0" } }
            if ($null -ne $eg.disable_motion_blur) { $psi.EnvironmentVariables["PSY_GFX_NO_MOTION_BLUR"] = if ($eg.disable_motion_blur) { "1" } else { "0" } }
            if ($null -ne $eg.disable_volume_fog) { $psi.EnvironmentVariables["PSY_GFX_NO_VOLUME_FOG"] = if ($eg.disable_volume_fog) { "1" } else { "0" } }
            if ($null -ne $eg.disable_screen_distortion) { $psi.EnvironmentVariables["PSY_GFX_NO_DISTORTION"] = if ($eg.disable_screen_distortion) { "1" } else { "0" } }
        }
        $psi.EnvironmentVariables["PSYCOOP_UNINVERT_CAMERA"] = if ($uninv) { "1" } else { "0" }
        $psi.EnvironmentVariables["PSYCOOP_DISABLE_SMART_CAMERA"] = if ($fixesObj.disable_smart_camera) { "1" } else { "0" }
        $layers = New-Object 'System.Collections.Generic.List[string]'
        $existingLayer = $psi.EnvironmentVariables["__COMPAT_LAYER"]
        if ($existingLayer) { foreach ($tok in ($existingLayer -split '\s+')) { if ($tok) { [void]$layers.Add($tok) } } }
        if (($null -eq $fixesObj.windows_high_dpi_fix -or $fixesObj.windows_high_dpi_fix) -and -not $layers.Contains("HIGHDPIAWARE")) {
            [void]$layers.Add("HIGHDPIAWARE")
        }
        if ($fixesObj.windows_compat_mode -and -not $layers.Contains("WINXPSP3")) {
            [void]$layers.Add("WINXPSP3")
        }
        if ($layers.Count -gt 0) { $psi.EnvironmentVariables["__COMPAT_LAYER"] = ($layers -join " ") }
    }
    # Pass password via process env var so plaintext passwords are never saved to psycoopdx.ini
    $psi.EnvironmentVariables["PSYCOOP_PASSWORD"] = $pwVal
    # Set SteamAppId=3830 automatically when launching a Steam Psychonauts installation
    $isSteam = ($gameDir.ToLowerInvariant().Contains("steamapps")) -or
               (Test-Path -LiteralPath (Join-Path $gameDir "steam_api.dll")) -or
               (Test-Path -LiteralPath (Join-Path $gameDir "steam_appid.txt"))
    if ($isSteam) {
        $psi.EnvironmentVariables["SteamAppId"] = "3830"
        $psi.EnvironmentVariables["SteamGameId"] = "3830"
    }
    try {
        $proc = [System.Diagnostics.Process]::Start($psi)
        if ($proc -and $plCfg -and $plCfg.fixes -and $plCfg.fixes.windows_limit_cpu_cores) {
            try { $proc.ProcessorAffinity = [IntPtr]3 } catch {}
        }
    } catch {
        [System.Windows.Forms.MessageBox]::Show(
            "Failed to launch Psychonauts.exe:`n$($_.Exception.Message)",
            "PsyCoopDX", "OK", "Error") | Out-Null
    }
}

# --- Dark Theme Colors ---
$bgMain   = [System.Drawing.Color]::FromArgb(24, 24, 30)
$bgCard   = [System.Drawing.Color]::FromArgb(34, 35, 44)
$bgInput  = [System.Drawing.Color]::FromArgb(46, 48, 60)
$bgHover  = [System.Drawing.Color]::FromArgb(58, 62, 78)
$bdrSubtle = [System.Drawing.Color]::FromArgb(68, 72, 90)
$accent   = [System.Drawing.Color]::FromArgb(53, 132, 228)
$accentHover = [System.Drawing.Color]::FromArgb(72, 148, 240)
$fgText   = [System.Drawing.Color]::FromArgb(240, 242, 248)
$fgMuted  = [System.Drawing.Color]::FromArgb(165, 170, 185)

function Style-FlatButton($btn, [bool]$Primary = $false) {
    $btn.FlatStyle = "Flat"
    $btn.Cursor = [System.Windows.Forms.Cursors]::Hand
    if ($Primary) {
        $btn.BackColor = $accent
        $btn.ForeColor = [System.Drawing.Color]::White
        $btn.FlatAppearance.BorderSize = 0
        $btn.FlatAppearance.MouseOverBackColor = $accentHover
    } else {
        $btn.FlatAppearance.BorderSize = 1
        $btn.FlatAppearance.BorderColor = $bdrSubtle
        $btn.FlatAppearance.MouseOverBackColor = $bgHover
    }
}

$form = New-Object System.Windows.Forms.Form
$form.Text = "PsyCoopDX v$AppVersion - Psychonauts Multiplayer"
$form.AutoScaleMode = [System.Windows.Forms.AutoScaleMode]::Dpi
$form.Size = New-Object System.Drawing.Size(600, 788)
$form.StartPosition = "CenterScreen"
$form.BackColor = $bgMain
$form.ForeColor = $fgText
$form.Font = New-Object System.Drawing.Font("Segoe UI", 9.5)
$form.FormBorderStyle = "FixedDialog"
$form.MaximizeBox = $false

$toolTip = New-Object System.Windows.Forms.ToolTip
$toolTip.AutoPopDelay = 6000
$toolTip.InitialDelay = 350

$icoPath = Join-Path $ScriptDir "psycoopdx.ico"
$pngPath = Join-Path $ScriptDir "psycoopdx-256.png"
if (Test-Path -LiteralPath $icoPath) {
    try { $form.Icon = New-Object System.Drawing.Icon($icoPath) } catch {}
}

# Header with canonical Raz welding goggles app icon
$titleX = 20
if ((Test-Path -LiteralPath $pngPath) -or (Test-Path -LiteralPath $icoPath)) {
    try {
        $picLogo = New-Object System.Windows.Forms.PictureBox
        $picLogo.Location = New-Object System.Drawing.Point(20, 14)
        $picLogo.Size = New-Object System.Drawing.Size(52, 52)
        $picLogo.SizeMode = [System.Windows.Forms.PictureBoxSizeMode]::Zoom
        if (Test-Path -LiteralPath $pngPath) {
            $picLogo.Image = [System.Drawing.Image]::FromFile($pngPath)
        } else {
            $picLogo.Image = (New-Object System.Drawing.Icon($icoPath, 64, 64)).ToBitmap()
        }
        $form.Controls.Add($picLogo)
        $titleX = 82
    } catch {}
}

$lblTitle = New-Object System.Windows.Forms.Label
$lblTitle.Text = "PsyCoopDX"
$lblTitle.Font = New-Object System.Drawing.Font("Segoe UI", 18, [System.Drawing.FontStyle]::Bold)
$lblTitle.Location = New-Object System.Drawing.Point($titleX, 14)
$lblTitle.AutoSize = $true
$form.Controls.Add($lblTitle)

$plSyncedBanner = ""
$plCheck = Get-PsychonautsLauncherConfig
if ($plCheck) { $plSyncedBanner = "  •  Launcher Fixes Synced" }
$lblSub = New-Object System.Windows.Forms.Label
$lblSub.Text = "Cross-Platform Psychonauts Multiplayer  •  v$AppVersion$plSyncedBanner"
$lblSub.ForeColor = $fgMuted
$lblSub.Location = New-Object System.Drawing.Point(($titleX + 2), 48)
$lblSub.AutoSize = $true
$form.Controls.Add($lblSub)

# Game Directory Row
$lblDir = New-Object System.Windows.Forms.Label
$lblDir.Text = "Psychonauts Folder:"
$lblDir.Location = New-Object System.Drawing.Point(22, 80)
$lblDir.AutoSize = $true
$form.Controls.Add($lblDir)

$lblDirStatus = New-Object System.Windows.Forms.Label
$lblDirStatus.Font = New-Object System.Drawing.Font("Segoe UI", 8.5, [System.Drawing.FontStyle]::Bold)
$lblDirStatus.Location = New-Object System.Drawing.Point(155, 81)
$lblDirStatus.AutoSize = $true
$form.Controls.Add($lblDirStatus)

$txtDir = New-Object System.Windows.Forms.TextBox
$txtDir.Location = New-Object System.Drawing.Point(22, 102)
$txtDir.Size = New-Object System.Drawing.Size(445, 26)
$txtDir.BackColor = $bgInput
$txtDir.ForeColor = $fgText
$txtDir.BorderStyle = "FixedSingle"
$txtDir.Text = Find-PsychonautsDir
$form.Controls.Add($txtDir)

function Update-DirInstallStatus {
    $d = $txtDir.Text.Trim()
    if ($d -and (Test-Path -LiteralPath (Join-Path $d "Psychonauts.exe"))) {
        $lblDirStatus.Text = "Psychonauts.exe Ready"
        $lblDirStatus.ForeColor = [System.Drawing.Color]::FromArgb(110, 225, 130)
    } else {
        $lblDirStatus.Text = "Not Found (Click Browse...)"
        $lblDirStatus.ForeColor = [System.Drawing.Color]::FromArgb(255, 180, 95)
    }
}
$txtDir.Add_TextChanged({ Update-DirInstallStatus })
Update-DirInstallStatus

$btnBrowse = New-Object System.Windows.Forms.Button
$btnBrowse.Text = "Browse..."
$btnBrowse.Location = New-Object System.Drawing.Point(475, 101)
$btnBrowse.Size = New-Object System.Drawing.Size(88, 28)
$btnBrowse.BackColor = $bgCard
$btnBrowse.ForeColor = $fgText
Style-FlatButton $btnBrowse $false
$toolTip.SetToolTip($btnBrowse, "Select the folder containing Psychonauts.exe")
$btnBrowse.Add_Click({
    $dlg = New-Object System.Windows.Forms.FolderBrowserDialog
    $dlg.Description = "Select your Psychonauts install folder (containing Psychonauts.exe)"
    if ($dlg.ShowDialog() -eq "OK") { $txtDir.Text = $dlg.SelectedPath }
})
$form.Controls.Add($btnBrowse)

# Dark-Themed Owner-Drawn Tabs
$tabs = New-Object System.Windows.Forms.TabControl
$tabs.Location = New-Object System.Drawing.Point(20, 140)
$tabs.Size = New-Object System.Drawing.Size(544, 528)
$tabs.DrawMode = [System.Windows.Forms.TabDrawMode]::OwnerDrawFixed
$tabs.SizeMode = [System.Windows.Forms.TabSizeMode]::Fixed
$tabs.ItemSize = New-Object System.Drawing.Size(106, 28)
$tabs.Add_DrawItem({
    param($sender, $e)
    $g = $e.Graphics
    $page = $sender.TabPages[$e.Index]
    $isSel = ($e.Index -eq $sender.SelectedIndex)
    $fillBrush = New-Object System.Drawing.SolidBrush($(if ($isSel) { $bgCard } else { $bgMain }))
    $g.FillRectangle($fillBrush, $e.Bounds)
    $fillBrush.Dispose()
    if ($isSel) {
        $accBrush = New-Object System.Drawing.SolidBrush($accent)
        $g.FillRectangle($accBrush, $e.Bounds.Left, $e.Bounds.Bottom - 3, $e.Bounds.Width, 3)
        $accBrush.Dispose()
    }
    $sf = New-Object System.Drawing.StringFormat
    $sf.Alignment = [System.Drawing.StringAlignment]::Center
    $sf.LineAlignment = [System.Drawing.StringAlignment]::Center
    $txtBrush = New-Object System.Drawing.SolidBrush($(if ($isSel) { $fgText } else { $fgMuted }))
    $tabFont = New-Object System.Drawing.Font("Segoe UI", 8.8, $(if ($isSel) { [System.Drawing.FontStyle]::Bold } else { [System.Drawing.FontStyle]::Regular }))
    $g.DrawString($page.Text.Trim(), $tabFont, $txtBrush, [System.Drawing.RectangleF]$e.Bounds, $sf)
    $tabFont.Dispose()
    $txtBrush.Dispose()
    $sf.Dispose()
})
$form.Controls.Add($tabs)

$tabHost = New-Object System.Windows.Forms.TabPage
$tabHost.Text = "Host Game"
$tabHost.BackColor = $bgCard
$tabHost.ForeColor = $fgText
$tabHost.AutoScroll = $true
$tabs.TabPages.Add($tabHost)

$tabJoin = New-Object System.Windows.Forms.TabPage
$tabJoin.Text = "Join LAN"
$tabJoin.BackColor = $bgCard
$tabJoin.ForeColor = $fgText
$tabJoin.AutoScroll = $true
$tabs.TabPages.Add($tabJoin)

$tabOnline = New-Object System.Windows.Forms.TabPage
$tabOnline.Text = "Online"
$tabOnline.BackColor = $bgCard
$tabOnline.ForeColor = $fgText
$tabOnline.AutoScroll = $true
$tabs.TabPages.Add($tabOnline)

$tabProfile = New-Object System.Windows.Forms.TabPage
$tabProfile.Text = "Profile"
$tabProfile.BackColor = $bgCard
$tabProfile.ForeColor = $fgText
$tabProfile.AutoScroll = $true
$tabs.TabPages.Add($tabProfile)

$tabGuide = New-Object System.Windows.Forms.TabPage
$tabGuide.Text = "Guide"
$tabGuide.BackColor = $bgCard
$tabGuide.ForeColor = $fgText
$tabs.TabPages.Add($tabGuide)

$txtGuide = New-Object System.Windows.Forms.TextBox
$txtGuide.Multiline = $true
$txtGuide.ReadOnly = $true
$txtGuide.ScrollBars = "Vertical"
$txtGuide.Location = New-Object System.Drawing.Point(14, 14)
$txtGuide.Size = New-Object System.Drawing.Size(506, 466)
$txtGuide.BackColor = $bgInput
$txtGuide.ForeColor = $fgText
$txtGuide.BorderStyle = "FixedSingle"
$txtGuide.Font = New-Object System.Drawing.Font("Consolas", 9.0)
$txtGuide.Text = @"
IN-GAME MULTIPLAYER HOTKEYS
------------------------------------------------------------
F2         Interactive Quick-Action Menu & 60-Char Browser
F3 or /    In-Game Chat & Slash Console (TAB autocomplete)
B          8-Slice Radial Emote Wheel (Anim & Voiceline)
F4         Quick Emote & Co-op Psychic Rally (+2 HP)
F5         Drop Psychic Waypoint Ping + Radar Marker
F6         Cycle Playable Character (2.5s cooldown)
F7         Teleport / Warp to Teammate
F8         Summon All Players to Your Map (Host)
TAB / F9   Centered Player Roster, Ping (ms) & Scores
F10        Start / Restart Competitive Round (Host)
F11        Switch Across All 15 Gamemodes Live (Host)
F12 (x2)   Leave Multiplayer -> Return to Main Menu

POPULAR CHAT COMMANDS
------------------------------------------------------------
/char <name|random>     Swap across all 60 playable models
/goto <world> | /hub    Warp to any of 48 levels or Hub
/cu | /townportal       Collective Unconscious / Town Portal
/mode <mode>            Switch across all 15 modes (Host)
/brstart [world]        Start Psychic Battle Royale (Sky Drop)
/freeroam | /hangout    Free-Roam Hangout open sandbox (Host)
/peaceful [on|off]      Toggle Enemies Attack / Peaceful Mode
/passiveanimals [on|off] Toggle whether passive animals (squirrels/birds/bunnies) can be attacked
/peacefulanimals [on|off] Make aggressive animals (bears/cougars/rats) peaceful & unattackable
/loadout                Re-equip recommended 3-slot PSI kit
/bountystart [world]    Start Psychic Bounty Hunt (Host)
/readycheck [sec|cancel]20s Lobby Ready-Check w/ auto-start
/merits | /title <name> 10 Psychic Merit Badges & Roster Title
/chaos [roll|off|1..5]  Party Chaos Mutator presets (Host)
/playlist [on|chaos|off]Auto-rotate party modes (Host)
/vote <mode|world>      Start a lobby vote (/yes or /no)
/duel <player>          1v1 Psychic Duel (/accept, /decline)
/radar | /compacthud    Toggle Radar or Compact HUD layout
/photo [on|off]         Hide HUD for clean screenshots
/scale <tiny|normal|giant> | /onehit | /countdown | /mvp
/gravity | /speed       Server Gravity & Player Speed (Host)
/checkpoint | /returncp Drop / warp to Team Checkpoint
/w <player> <msg>       Private whisper to a teammate
/help                   List all commands in chat
"@
$tabGuide.Controls.Add($txtGuide)

# --- PROFILE TAB (Single Player Name & Character used everywhere!) ---
$lblProfIntro = New-Object System.Windows.Forms.Label
$lblProfIntro.Text = "Set your display name and playable character once here. Used automatically whenever you Host or Join (or swap live in-game with F6)."
$lblProfIntro.ForeColor = $fgMuted
$lblProfIntro.Location = New-Object System.Drawing.Point(16, 16)
$lblProfIntro.Size = New-Object System.Drawing.Size(504, 38)
$tabProfile.Controls.Add($lblProfIntro)

$lblProfName = New-Object System.Windows.Forms.Label
$lblProfName.Text = "Display Name:"
$lblProfName.Location = New-Object System.Drawing.Point(16, 68)
$lblProfName.AutoSize = $true
$tabProfile.Controls.Add($lblProfName)

$txtHostName = New-Object System.Windows.Forms.TextBox
$txtHostName.Text = "Raz"
$txtHostName.Location = New-Object System.Drawing.Point(150, 65)
$txtHostName.Size = New-Object System.Drawing.Size(370, 25)
$txtHostName.BackColor = $bgInput; $txtHostName.ForeColor = $fgText; $txtHostName.BorderStyle = "FixedSingle"
$tabProfile.Controls.Add($txtHostName)

$lblProfChar = New-Object System.Windows.Forms.Label
$lblProfChar.Text = "Character ($($Characters.Count)):"
$lblProfChar.Location = New-Object System.Drawing.Point(16, 106)
$lblProfChar.AutoSize = $true
$tabProfile.Controls.Add($lblProfChar)

$script:FilteredCharacters = @($Characters)
$cmbHostChar = New-Object System.Windows.Forms.ComboBox
$cmbHostChar.DropDownStyle = "DropDownList"
$cmbHostChar.DropDownWidth = 340
$cmbHostChar.Location = New-Object System.Drawing.Point(150, 103)
$cmbHostChar.Size = New-Object System.Drawing.Size(282, 25)
$cmbHostChar.BackColor = $bgInput; $cmbHostChar.ForeColor = $fgText
foreach ($c in $Characters) { [void]$cmbHostChar.Items.Add($c.Name) }
$cmbHostChar.SelectedIndex = 0
$tabProfile.Controls.Add($cmbHostChar)

$btnRandChar = New-Object System.Windows.Forms.Button
$btnRandChar.Text = "Random"
$btnRandChar.Location = New-Object System.Drawing.Point(438, 102)
$btnRandChar.Size = New-Object System.Drawing.Size(82, 26)
$btnRandChar.BackColor = $bgInput; $btnRandChar.ForeColor = $fgText; $btnRandChar.FlatStyle = "Flat"
$btnRandChar.Add_Click({
    if ($script:FilteredCharacters.Count -gt 1) {
        $nextIdx = Get-Random -Minimum 0 -Maximum $script:FilteredCharacters.Count
        if ($nextIdx -eq $cmbHostChar.SelectedIndex) { $nextIdx = ($nextIdx + 1) % $script:FilteredCharacters.Count }
        $cmbHostChar.SelectedIndex = $nextIdx
    }
})
$tabProfile.Controls.Add($btnRandChar)

$lblCharSearch = New-Object System.Windows.Forms.Label
$lblCharSearch.Text = "Filter Roster:"
$lblCharSearch.Location = New-Object System.Drawing.Point(16, 142)
$lblCharSearch.AutoSize = $true
$tabProfile.Controls.Add($lblCharSearch)

$txtCharSearch = New-Object System.Windows.Forms.TextBox
$txtCharSearch.Location = New-Object System.Drawing.Point(150, 139)
$txtCharSearch.Size = New-Object System.Drawing.Size(282, 25)
$txtCharSearch.BackColor = $bgInput; $txtCharSearch.ForeColor = $fgText; $txtCharSearch.BorderStyle = "FixedSingle"

$lblCharMatch = New-Object System.Windows.Forms.Label
$lblCharMatch.Text = "$($Characters.Count) of $($Characters.Count)"
$lblCharMatch.ForeColor = $fgMuted
$lblCharMatch.Font = New-Object System.Drawing.Font("Segoe UI", 8.5)
$lblCharMatch.Location = New-Object System.Drawing.Point(440, 143)
$lblCharMatch.AutoSize = $true
$tabProfile.Controls.Add($lblCharMatch)

$txtCharSearch.Add_TextChanged({
    $q = $txtCharSearch.Text.Trim().ToLower()
    $curId = if ($cmbHostChar.SelectedIndex -ge 0 -and $cmbHostChar.SelectedIndex -lt $script:FilteredCharacters.Count) {
        $script:FilteredCharacters[$cmbHostChar.SelectedIndex].Id
    } else { "raz" }
    $matches = @($Characters | Where-Object { (-not $q) -or $_.Name.ToLower().Contains($q) -or $_.Id.ToLower().Contains($q) })
    if ($matches.Count -eq 0) {
        $lblCharMatch.Text = "0 matches"
        $lblCharMatch.ForeColor = [System.Drawing.Color]::FromArgb(255, 180, 95)
        $matches = @($Characters)
    } else {
        $lblCharMatch.Text = "$($matches.Count) of $($Characters.Count)"
        $lblCharMatch.ForeColor = $fgMuted
    }
    $script:FilteredCharacters = $matches
    $cmbHostChar.BeginUpdate()
    $cmbHostChar.Items.Clear()
    $selIdx = 0
    for ($i = 0; $i -lt $matches.Count; $i++) {
        [void]$cmbHostChar.Items.Add($matches[$i].Name)
        if ($matches[$i].Id -eq $curId) { $selIdx = $i }
    }
    $cmbHostChar.SelectedIndex = $selIdx
    $cmbHostChar.EndUpdate()
})
$tabProfile.Controls.Add($txtCharSearch)

$script:chkShowRadar = New-Object System.Windows.Forms.CheckBox
$script:chkShowRadar.Text = "Show Psychic Compass Radar (/radar)"
$script:chkShowRadar.Checked = $true
$script:chkShowRadar.Location = New-Object System.Drawing.Point(16, 178)
$script:chkShowRadar.AutoSize = $true
$tabProfile.Controls.Add($script:chkShowRadar)

$script:chkCompactHud = New-Object System.Windows.Forms.CheckBox
$script:chkCompactHud.Text = "Compact HUD Layout (/compacthud)"
$script:chkCompactHud.Checked = $false
$script:chkCompactHud.Location = New-Object System.Drawing.Point(276, 178)
$script:chkCompactHud.AutoSize = $true
$tabProfile.Controls.Add($script:chkCompactHud)

# --- HOST TAB ---
$lanIp = Get-LocalLanIp
function Add-FieldLabel($parent, [string]$text, [int]$x, [int]$y) {
    $l = New-Object System.Windows.Forms.Label
    $l.Text = $text
    $l.Location = New-Object System.Drawing.Point($x, $y)
    $l.AutoSize = $true
    $parent.Controls.Add($l)
    return $l
}

Add-FieldLabel $tabHost "How Friends Join:" 16 14 | Out-Null
$cmbHostConn = New-Object System.Windows.Forms.ComboBox
$cmbHostConn.DropDownStyle = "DropDownList"
$cmbHostConn.DropDownWidth = 370
$cmbHostConn.Location = New-Object System.Drawing.Point(150, 11)
$cmbHostConn.Size = New-Object System.Drawing.Size(370, 25)
$cmbHostConn.BackColor = $bgInput; $cmbHostConn.ForeColor = $fgText
[void]$cmbHostConn.Items.Add("Wi-Fi / LAN & Direct Invite Code")
[void]$cmbHostConn.Items.Add("Online Relay Server (Public Browser or Room Code)")
$cmbHostConn.SelectedIndex = 0
$tabHost.Controls.Add($cmbHostConn)

$lblInvite = New-Object System.Windows.Forms.Label
$lblInvite.Text = "LAN Auto-Discovery: ${lanIp}:27777  |  Code: $(Encode-InviteCode $lanIp 27777)"
$lblInvite.ForeColor = [System.Drawing.Color]::FromArgb(130, 195, 255)
$lblInvite.Location = New-Object System.Drawing.Point(16, 46)
$lblInvite.Size = New-Object System.Drawing.Size(400, 22)
$tabHost.Controls.Add($lblInvite)

$btnCopyInvite = New-Object System.Windows.Forms.Button
$btnCopyInvite.Text = "Copy Invite"
$btnCopyInvite.Location = New-Object System.Drawing.Point(424, 42)
$btnCopyInvite.Size = New-Object System.Drawing.Size(96, 26)
$btnCopyInvite.BackColor = $bgInput
$btnCopyInvite.ForeColor = $fgText
$btnCopyInvite.FlatStyle = "Flat"
$tabHost.Controls.Add($btnCopyInvite)

Add-FieldLabel $tabHost "Game Mode:" 16 80 | Out-Null
$cmbHostMode = New-Object System.Windows.Forms.ComboBox
$cmbHostMode.DropDownStyle = "DropDownList"
$cmbHostMode.DropDownWidth = 370
$cmbHostMode.Location = New-Object System.Drawing.Point(150, 77)
$cmbHostMode.Size = New-Object System.Drawing.Size(370, 25)
$cmbHostMode.BackColor = $bgInput; $cmbHostMode.ForeColor = $fgText
foreach ($m in $Modes) { [void]$cmbHostMode.Items.Add($m.Name) }
$cmbHostMode.SelectedIndex = 0
$tabHost.Controls.Add($cmbHostMode)

$lblHostWorld = Add-FieldLabel $tabHost "Arena / Map:" 16 114
$cmbHostWorld = New-Object System.Windows.Forms.ComboBox
$cmbHostWorld.DropDownStyle = "DropDownList"
$cmbHostWorld.DropDownWidth = 380
$cmbHostWorld.Location = New-Object System.Drawing.Point(150, 111)
$cmbHostWorld.Size = New-Object System.Drawing.Size(370, 25)
$cmbHostWorld.BackColor = $bgInput; $cmbHostWorld.ForeColor = $fgText
foreach ($w in $Worlds) { [void]$cmbHostWorld.Items.Add($w.Name) }
$cmbHostWorld.SelectedIndex = 0
$tabHost.Controls.Add($cmbHostWorld)

$lblSaveSlot = Add-FieldLabel $tabHost "Co-op Save Slot:" 16 148
$cmbSaveSlot = New-Object System.Windows.Forms.ComboBox
$cmbSaveSlot.DropDownStyle = "DropDownList"
$cmbSaveSlot.DropDownWidth = 340
$cmbSaveSlot.Location = New-Object System.Drawing.Point(150, 145)
$cmbSaveSlot.Size = New-Object System.Drawing.Size(210, 25)
$cmbSaveSlot.BackColor = $bgInput; $cmbSaveSlot.ForeColor = $fgText
$SaveSlotIds = @("", "slot1", "slot2", "slot3")
[void]$cmbSaveSlot.Items.Add("New Adventure (Unsaved)")
[void]$cmbSaveSlot.Items.Add("Co-op Save Slot 1")
[void]$cmbSaveSlot.Items.Add("Co-op Save Slot 2")
[void]$cmbSaveSlot.Items.Add("Co-op Save Slot 3")
$cmbSaveSlot.SelectedIndex = 0
$tabHost.Controls.Add($cmbSaveSlot)

$lblHideTime = Add-FieldLabel $tabHost "Hide / Round (s):" 16 148
$cmbHideTime = New-Object System.Windows.Forms.ComboBox
$cmbHideTime.DropDownStyle = "DropDownList"
$cmbHideTime.Location = New-Object System.Drawing.Point(150, 145)
$cmbHideTime.Size = New-Object System.Drawing.Size(100, 25)
$cmbHideTime.BackColor = $bgInput; $cmbHideTime.ForeColor = $fgText
$HideTimeVals = @(10, 15, 20, 30, 45, 60)
foreach ($ht in $HideTimeVals) { [void]$cmbHideTime.Items.Add("${ht}s hide") }
$cmbHideTime.SelectedIndex = 2
$tabHost.Controls.Add($cmbHideTime)

$cmbRoundTime = New-Object System.Windows.Forms.ComboBox
$cmbRoundTime.DropDownStyle = "DropDownList"
$cmbRoundTime.Location = New-Object System.Drawing.Point(258, 145)
$cmbRoundTime.Size = New-Object System.Drawing.Size(102, 25)
$cmbRoundTime.BackColor = $bgInput; $cmbRoundTime.ForeColor = $fgText
$RoundTimeVals = @(60, 90, 120, 180, 240, 300)
foreach ($rt in $RoundTimeVals) { [void]$cmbRoundTime.Items.Add("${rt}s round") }
$cmbRoundTime.SelectedIndex = 3
$tabHost.Controls.Add($cmbRoundTime)

$lblHostPort = Add-FieldLabel $tabHost "Port:" 370 148
$txtHostPort = New-Object System.Windows.Forms.TextBox
$txtHostPort.Text = "27777"
$txtHostPort.Location = New-Object System.Drawing.Point(412, 145)
$txtHostPort.Size = New-Object System.Drawing.Size(108, 25)
$txtHostPort.BackColor = $bgInput; $txtHostPort.ForeColor = $fgText; $txtHostPort.BorderStyle = "FixedSingle"
$tabHost.Controls.Add($txtHostPort)

$lblSeekerMap = Add-FieldLabel $tabHost "Seeker Start Map:" 16 182
$cmbSeekerMap = New-Object System.Windows.Forms.ComboBox
$cmbSeekerMap.DropDownStyle = "DropDownList"
$cmbSeekerMap.DropDownWidth = 380
$cmbSeekerMap.Location = New-Object System.Drawing.Point(150, 179)
$cmbSeekerMap.Size = New-Object System.Drawing.Size(250, 25)
$cmbSeekerMap.BackColor = $bgInput; $cmbSeekerMap.ForeColor = $fgText
foreach ($w in $Worlds) { [void]$cmbSeekerMap.Items.Add($w.Name) }
$cmbSeekerMap.SelectedIndex = 0
$tabHost.Controls.Add($cmbSeekerMap)

$cmbInitSeekers = New-Object System.Windows.Forms.ComboBox
$cmbInitSeekers.DropDownStyle = "DropDownList"
$cmbInitSeekers.Location = New-Object System.Drawing.Point(408, 179)
$cmbInitSeekers.Size = New-Object System.Drawing.Size(112, 25)
$cmbInitSeekers.BackColor = $bgInput; $cmbInitSeekers.ForeColor = $fgText
[void]$cmbInitSeekers.Items.Add("1 Seeker")
[void]$cmbInitSeekers.Items.Add("2 Seekers")
[void]$cmbInitSeekers.Items.Add("3 Seekers")
$cmbInitSeekers.SelectedIndex = 0
$tabHost.Controls.Add($cmbInitSeekers)

$ScoreGoalVals = @(100, 150, 200, 300)
$cmbScoreGoal = New-Object System.Windows.Forms.ComboBox
$cmbScoreGoal.DropDownStyle = "DropDownList"
$cmbScoreGoal.Location = New-Object System.Drawing.Point(150, 179)
$cmbScoreGoal.Size = New-Object System.Drawing.Size(140, 25)
$cmbScoreGoal.BackColor = $bgInput; $cmbScoreGoal.ForeColor = $fgText
foreach ($sg in $ScoreGoalVals) { [void]$cmbScoreGoal.Items.Add("${sg} pts goal") }
$cmbScoreGoal.SelectedIndex = 2
$cmbScoreGoal.Visible = $false
$tabHost.Controls.Add($cmbScoreGoal)

$TagShieldVals = @(1, 3, 5, 8)
$cmbTagShield = New-Object System.Windows.Forms.ComboBox
$cmbTagShield.DropDownStyle = "DropDownList"
$cmbTagShield.Location = New-Object System.Drawing.Point(150, 179)
$cmbTagShield.Size = New-Object System.Drawing.Size(140, 25)
$cmbTagShield.BackColor = $bgInput; $cmbTagShield.ForeColor = $fgText
foreach ($ts in $TagShieldVals) { [void]$cmbTagShield.Items.Add("${ts}s tag shield") }
$cmbTagShield.SelectedIndex = 1
$cmbTagShield.Visible = $false
$tabHost.Controls.Add($cmbTagShield)

Add-FieldLabel $tabHost "Password (Opt):" 16 216 | Out-Null
$txtHostPass = New-Object System.Windows.Forms.TextBox
$txtHostPass.UseSystemPasswordChar = $true
$txtHostPass.Location = New-Object System.Drawing.Point(150, 213)
$txtHostPass.Size = New-Object System.Drawing.Size(170, 25)
$txtHostPass.BackColor = $bgInput; $txtHostPass.ForeColor = $fgText; $txtHostPass.BorderStyle = "FixedSingle"
$tabHost.Controls.Add($txtHostPass)

$chkUnlockPowers = New-Object System.Windows.Forms.CheckBox
$chkUnlockPowers.Text = "Unlock All 8 PSI Powers"
$chkUnlockPowers.Checked = $false
$chkUnlockPowers.Location = New-Object System.Drawing.Point(332, 215)
$chkUnlockPowers.AutoSize = $true
$tabHost.Controls.Add($chkUnlockPowers)

$chkUnlockItems = New-Object System.Windows.Forms.CheckBox
$chkUnlockItems.Text = "Unlock All Items && CU Doors"
$chkUnlockItems.Checked = $false
$chkUnlockItems.Location = New-Object System.Drawing.Point(306, 266)
$chkUnlockItems.AutoSize = $true
$tabHost.Controls.Add($chkUnlockItems)

$chkCaughtJoin = New-Object System.Windows.Forms.CheckBox
$chkCaughtJoin.Text = "Caught Become Seekers"
$chkCaughtJoin.Checked = $true
$chkCaughtJoin.Location = New-Object System.Drawing.Point(332, 215)
$chkCaughtJoin.AutoSize = $true
$tabHost.Controls.Add($chkCaughtJoin)

$chkStoryIntro = New-Object System.Windows.Forms.CheckBox
$chkStoryIntro.Text = "Play Opening Story Cutscene"
$chkStoryIntro.Checked = $false
$chkStoryIntro.Location = New-Object System.Drawing.Point(16, 244)
$chkStoryIntro.AutoSize = $true
$tabHost.Controls.Add($chkStoryIntro)

$chkKeepCutscenes = New-Object System.Windows.Forms.CheckBox
$chkKeepCutscenes.Text = "Keep In-Game Cutscenes"
$chkKeepCutscenes.Checked = $false
$chkKeepCutscenes.Location = New-Object System.Drawing.Point(306, 244)
$chkKeepCutscenes.AutoSize = $true
$tabHost.Controls.Add($chkKeepCutscenes)

$chkFreeRoam = New-Object System.Windows.Forms.CheckBox
$chkFreeRoam.Text = "Override Gated Areas (48 Maps)"
$chkFreeRoam.Checked = $false
$chkFreeRoam.Location = New-Object System.Drawing.Point(16, 266)
$chkFreeRoam.AutoSize = $true
$tabHost.Controls.Add($chkFreeRoam)

$chkCoopRevive = New-Object System.Windows.Forms.CheckBox
$chkCoopRevive.Text = "Co-op Psychic Revive"
$chkCoopRevive.Checked = $true
$chkCoopRevive.Location = New-Object System.Drawing.Point(16, 288)
$chkCoopRevive.AutoSize = $true
$tabHost.Controls.Add($chkCoopRevive)

$chkSharedHeal = New-Object System.Windows.Forms.CheckBox
$chkSharedHeal.Text = "Shared Team Healing"
$chkSharedHeal.Checked = $true
$chkSharedHeal.Location = New-Object System.Drawing.Point(306, 288)
$chkSharedHeal.AutoSize = $true
$tabHost.Controls.Add($chkSharedHeal)

$chkPlayerCollision = New-Object System.Windows.Forms.CheckBox
$chkPlayerCollision.Text = "Collision"
$chkPlayerCollision.Checked = $false
$chkPlayerCollision.Location = New-Object System.Drawing.Point(16, 310)
$chkPlayerCollision.AutoSize = $true
$tabHost.Controls.Add($chkPlayerCollision)

$chkFriendlyFire = New-Object System.Windows.Forms.CheckBox
$chkFriendlyFire.Text = "Friendly Fire (PvP)"
$chkFriendlyFire.Checked = $false
$chkFriendlyFire.Location = New-Object System.Drawing.Point(150, 310)
$chkFriendlyFire.AutoSize = $true
$tabHost.Controls.Add($chkFriendlyFire)

$chkOneHitKo = New-Object System.Windows.Forms.CheckBox
$chkOneHitKo.Text = "One-Hit KO"
$chkOneHitKo.Checked = $false
$chkOneHitKo.Location = New-Object System.Drawing.Point(298, 310)
$chkOneHitKo.AutoSize = $true
$tabHost.Controls.Add($chkOneHitKo)

$chkEnemiesAttack = New-Object System.Windows.Forms.CheckBox
$chkEnemiesAttack.Text = "Enemies Attack"
$chkEnemiesAttack.Checked = $true
$chkEnemiesAttack.Location = New-Object System.Drawing.Point(404, 310)
$chkEnemiesAttack.AutoSize = $true
$tabHost.Controls.Add($chkEnemiesAttack)

$hostTip = New-Object System.Windows.Forms.ToolTip
$hostTip.SetToolTip($chkPlayerCollision, "Players bump into and can bounce off each other in-world.")
$hostTip.SetToolTip($chkFriendlyFire, "Allow PSI powers and melee attacks to damage other players.")
$hostTip.SetToolTip($chkOneHitKo, "Hardcore mode: any enemy or PvP hit causes instant KO / revive stasis.")
$hostTip.SetToolTip($chkEnemiesAttack, "Uncheck for Peaceful Mode: enemies and bosses will not attack players (great for Free-Roam Hangout).")

Add-FieldLabel $tabHost "Enemy Scaling:" 16 338 | Out-Null
$EnemyDmgVals = @(50, 100, 150, 200, 300, 400)
$cmbEnemyDmg = New-Object System.Windows.Forms.ComboBox
$cmbEnemyDmg.DropDownStyle = "DropDownList"
$cmbEnemyDmg.Location = New-Object System.Drawing.Point(130, 335)
$cmbEnemyDmg.Size = New-Object System.Drawing.Size(124, 24)
$cmbEnemyDmg.BackColor = $bgInput; $cmbEnemyDmg.ForeColor = $fgText
@("DMG 0.5x", "DMG 1.0x", "DMG 1.5x", "DMG 2.0x", "DMG 3.0x", "DMG 4.0x") | ForEach-Object { [void]$cmbEnemyDmg.Items.Add($_) }
$cmbEnemyDmg.SelectedIndex = 1
$tabHost.Controls.Add($cmbEnemyDmg)

$EnemyHpVals = @(50, 100, 150, 200, 300, 500)
$cmbEnemyHp = New-Object System.Windows.Forms.ComboBox
$cmbEnemyHp.DropDownStyle = "DropDownList"
$cmbEnemyHp.Location = New-Object System.Drawing.Point(260, 335)
$cmbEnemyHp.Size = New-Object System.Drawing.Size(124, 24)
$cmbEnemyHp.BackColor = $bgInput; $cmbEnemyHp.ForeColor = $fgText
@("HP 0.5x", "HP 1.0x", "HP 1.5x", "HP 2.0x", "HP 3.0x", "HP 5.0x") | ForEach-Object { [void]$cmbEnemyHp.Items.Add($_) }
$cmbEnemyHp.SelectedIndex = 1
$tabHost.Controls.Add($cmbEnemyHp)

$EnemySpdVals = @(75, 100, 125, 150, 200)
$cmbEnemySpd = New-Object System.Windows.Forms.ComboBox
$cmbEnemySpd.DropDownStyle = "DropDownList"
$cmbEnemySpd.Location = New-Object System.Drawing.Point(390, 335)
$cmbEnemySpd.Size = New-Object System.Drawing.Size(130, 24)
$cmbEnemySpd.BackColor = $bgInput; $cmbEnemySpd.ForeColor = $fgText
@("SPD 0.75x", "SPD 1.0x", "SPD 1.25x", "SPD 1.5x", "SPD 2.0x") | ForEach-Object { [void]$cmbEnemySpd.Items.Add($_) }
$cmbEnemySpd.SelectedIndex = 1
$tabHost.Controls.Add($cmbEnemySpd)

Add-FieldLabel $tabHost "Fun Physics:" 16 368 | Out-Null
$GravityVals = @(50, 75, 100, 150)
$cmbGravity = New-Object System.Windows.Forms.ComboBox
$cmbGravity.DropDownStyle = "DropDownList"
$cmbGravity.Location = New-Object System.Drawing.Point(130, 365)
$cmbGravity.Size = New-Object System.Drawing.Size(124, 24)
$cmbGravity.BackColor = $bgInput; $cmbGravity.ForeColor = $fgText
@("Grav: 50% Moon", "Grav: 75% Low", "Grav: 100%", "Grav: 150% Hvy") | ForEach-Object { [void]$cmbGravity.Items.Add($_) }
$cmbGravity.SelectedIndex = 2
$tabHost.Controls.Add($cmbGravity)

$PlayerSpdVals = @(75, 100, 125, 150, 200)
$cmbPlayerSpd = New-Object System.Windows.Forms.ComboBox
$cmbPlayerSpd.DropDownStyle = "DropDownList"
$cmbPlayerSpd.Location = New-Object System.Drawing.Point(260, 365)
$cmbPlayerSpd.Size = New-Object System.Drawing.Size(124, 24)
$cmbPlayerSpd.BackColor = $bgInput; $cmbPlayerSpd.ForeColor = $fgText
@("Spd: 75% Slow", "Spd: 100%", "Spd: 125% Fast", "Spd: 150% Turbo", "Spd: 200% Hyper") | ForEach-Object { [void]$cmbPlayerSpd.Items.Add($_) }
$cmbPlayerSpd.SelectedIndex = 1
$tabHost.Controls.Add($cmbPlayerSpd)

$PlayerScaleVals = @(55, 75, 100, 135, 165)
$cmbPlayerScale = New-Object System.Windows.Forms.ComboBox
$cmbPlayerScale.DropDownStyle = "DropDownList"
$cmbPlayerScale.Location = New-Object System.Drawing.Point(390, 365)
$cmbPlayerScale.Size = New-Object System.Drawing.Size(130, 24)
$cmbPlayerScale.BackColor = $bgInput; $cmbPlayerScale.ForeColor = $fgText
@("Size: 55% Tiny", "Size: 75% Sm", "Size: 100%", "Size: 135% Big", "Size: 165% Giant") | ForEach-Object { [void]$cmbPlayerScale.Items.Add($_) }
$cmbPlayerScale.SelectedIndex = 2
$tabHost.Controls.Add($cmbPlayerScale)

$chkAttackPassiveAnimals = New-Object System.Windows.Forms.CheckBox
$chkAttackPassiveAnimals.Text = "Attack Passive Animals"
$chkAttackPassiveAnimals.Checked = $true
$chkAttackPassiveAnimals.Location = New-Object System.Drawing.Point(16, 394)
$chkAttackPassiveAnimals.AutoSize = $true
$tabHost.Controls.Add($chkAttackPassiveAnimals)

$chkPeacefulAggressiveAnimals = New-Object System.Windows.Forms.CheckBox
$chkPeacefulAggressiveAnimals.Text = "Peaceful Aggressive Animals (Safe)"
$chkPeacefulAggressiveAnimals.Checked = $false
$chkPeacefulAggressiveAnimals.Location = New-Object System.Drawing.Point(210, 394)
$chkPeacefulAggressiveAnimals.AutoSize = $true
$tabHost.Controls.Add($chkPeacefulAggressiveAnimals)

$hostTip.SetToolTip($chkAttackPassiveAnimals, "Uncheck to protect non-aggressive wildlife (squirrels, birds, crows, bunnies & fish) so they cannot be attacked or harmed.")
$hostTip.SetToolTip($chkPeacefulAggressiveAnimals, "Check to make aggressive wildlife (bears, cougars, rats, etc.) not attack players and impossible to attack.")

$chkSkipIntro = New-Object System.Windows.Forms.CheckBox
$chkSkipIntro.Checked = $true
$chkSkipIntro.Visible = $false
$tabHost.Controls.Add($chkSkipIntro)

function Update-HostModeUI {
    $selId = $Modes[$cmbHostMode.SelectedIndex].Id
    $isCoop = ($selId -eq "coop")
    $isFreeRoam = ($selId -eq "freeroam")
    $isBossRush = ($selId -eq "boss_rush")
    $freeRoam = $chkFreeRoam.Checked
    $showMap = (-not $isBossRush) -and ((-not $isCoop) -or $freeRoam)
    $lblHostWorld.Visible = $showMap
    $cmbHostWorld.Visible = $showMap
    $lblSaveSlot.Visible = $isCoop
    $cmbSaveSlot.Visible = $isCoop
    $chkUnlockPowers.Visible = $isCoop
    $chkUnlockItems.Visible = $isCoop
    $chkStoryIntro.Visible = $isCoop
    $chkKeepCutscenes.Visible = $isCoop
    $chkFreeRoam.Visible = $isCoop
    $chkCoopRevive.Visible = $isCoop -or $isBossRush
    $chkSharedHeal.Visible = $isCoop -or $isBossRush
    $isParty = (-not $isCoop) -and (-not $isBossRush) -and (-not $isFreeRoam)
    $isHideSeek = ($selId -eq "hide_and_seek")
    $hasSeekers = ($selId -eq "hide_and_seek") -or ($selId -eq "infection") -or ($selId -eq "freeze_tag")
    $hasScoreGoal = ($selId -eq "figment_hunt") -or ($selId -eq "king_of_the_mind") -or ($selId -eq "keep_away") -or ($selId -eq "bounty_hunt")
    $hasTagShield = ($selId -eq "tag")
    $lblHideTime.Visible = $isParty
    $lblHideTime.Text = if ($isHideSeek) { "Hide / Round (s):" } else { "Round Length (s):" }
    $cmbHideTime.Visible = $isHideSeek
    $cmbRoundTime.Visible = $isParty
    $cmbRoundTime.Location = if ($isHideSeek) { New-Object System.Drawing.Point(258, 145) } else { New-Object System.Drawing.Point(150, 145) }
    $lblSeekerMap.Visible = $hasSeekers -or $hasScoreGoal -or $hasTagShield
    $lblSeekerMap.Text = if ($isHideSeek) { "Seeker Start Map:" } elseif ($hasSeekers) { "Seekers / Alphas:" } elseif ($hasScoreGoal) { "Target Score:" } else { "Tag-Back Shield:" }
    $cmbSeekerMap.Visible = $isHideSeek
    $cmbInitSeekers.Visible = $hasSeekers
    $cmbInitSeekers.Location = if ($isHideSeek) { New-Object System.Drawing.Point(408, 179) } else { New-Object System.Drawing.Point(150, 179) }
    $cmbScoreGoal.Visible = $hasScoreGoal
    $cmbTagShield.Visible = $hasTagShield
    $chkCaughtJoin.Visible = $isHideSeek
}
$chkFreeRoam.Add_CheckedChanged({ Update-HostModeUI })

# Online Relay Panel (visible ONLY when "Online - PsyNet Relay" is selected)
$pnlHostRelay = New-Object System.Windows.Forms.Panel
$pnlHostRelay.Location = New-Object System.Drawing.Point(16, 420)
$pnlHostRelay.Size = New-Object System.Drawing.Size(504, 114)
$pnlHostRelay.BackColor = [System.Drawing.Color]::FromArgb(40, 42, 54)
$pnlHostRelay.BorderStyle = "FixedSingle"
$pnlHostRelay.Visible = $false
$tabHost.Controls.Add($pnlHostRelay)

Add-FieldLabel $pnlHostRelay "Relay (host:27779):" 8 10 | Out-Null
$txtHostRelay = New-Object System.Windows.Forms.TextBox
$txtHostRelay.Text = ""
$txtHostRelay.Location = New-Object System.Drawing.Point(134, 7)
$txtHostRelay.Size = New-Object System.Drawing.Size(276, 24)
$txtHostRelay.BackColor = $bgInput; $txtHostRelay.ForeColor = $fgText; $txtHostRelay.BorderStyle = "FixedSingle"
$pnlHostRelay.Controls.Add($txtHostRelay)

$btnTestHostRelay = New-Object System.Windows.Forms.Button
$btnTestHostRelay.Text = "Test"
$btnTestHostRelay.Location = New-Object System.Drawing.Point(418, 6)
$btnTestHostRelay.Size = New-Object System.Drawing.Size(76, 25)
$btnTestHostRelay.BackColor = $bgCard; $btnTestHostRelay.ForeColor = $fgText; $btnTestHostRelay.FlatStyle = "Flat"
$pnlHostRelay.Controls.Add($btnTestHostRelay)

Add-FieldLabel $pnlHostRelay "Room Code:" 8 40 | Out-Null
$txtHostRoom = New-Object System.Windows.Forms.TextBox
$txtHostRoom.Text = New-PsyRoomCode
$txtHostRoom.Location = New-Object System.Drawing.Point(134, 37)
$txtHostRoom.Size = New-Object System.Drawing.Size(120, 24)
$txtHostRoom.BackColor = $bgInput; $txtHostRoom.ForeColor = $fgText; $txtHostRoom.BorderStyle = "FixedSingle"
$pnlHostRelay.Controls.Add($txtHostRoom)

$btnGenRoom = New-Object System.Windows.Forms.Button
$btnGenRoom.Text = "Gen"
$btnGenRoom.Location = New-Object System.Drawing.Point(258, 36)
$btnGenRoom.Size = New-Object System.Drawing.Size(44, 25)
$btnGenRoom.BackColor = $bgCard; $btnGenRoom.ForeColor = $fgText; $btnGenRoom.FlatStyle = "Flat"
$pnlHostRelay.Controls.Add($btnGenRoom)

Add-FieldLabel $pnlHostRelay "Name:" 308 40 | Out-Null
$txtServerName = New-Object System.Windows.Forms.TextBox
$txtServerName.Text = ""
$txtServerName.Location = New-Object System.Drawing.Point(354, 37)
$txtServerName.Size = New-Object System.Drawing.Size(140, 24)
$txtServerName.BackColor = $bgInput; $txtServerName.ForeColor = $fgText; $txtServerName.BorderStyle = "FixedSingle"
$pnlHostRelay.Controls.Add($txtServerName)

$chkPublicListing = New-Object System.Windows.Forms.CheckBox
$chkPublicListing.Text = "List Publicly in Online Browser (uncheck for Room Code only)"
$chkPublicListing.Checked = $true
$chkPublicListing.Location = New-Object System.Drawing.Point(8, 67)
$chkPublicListing.AutoSize = $true
$pnlHostRelay.Controls.Add($chkPublicListing)

$lblHostRelayStatus = New-Object System.Windows.Forms.Label
$lblHostRelayStatus.Text = "Enter a psycoop_relay server (hostname:27779) and click Test."
$lblHostRelayStatus.ForeColor = $fgMuted
$lblHostRelayStatus.Font = New-Object System.Drawing.Font("Segoe UI", 8.0)
$lblHostRelayStatus.Location = New-Object System.Drawing.Point(8, 91)
$lblHostRelayStatus.Size = New-Object System.Drawing.Size(488, 18)
$pnlHostRelay.Controls.Add($lblHostRelayStatus)

# Non-relay helper card (shown when LAN or Direct / Tailscale is selected)
$pnlHostHint = New-Object System.Windows.Forms.Panel
$pnlHostHint.Location = New-Object System.Drawing.Point(16, 420)
$pnlHostHint.Size = New-Object System.Drawing.Size(504, 58)
$pnlHostHint.BackColor = [System.Drawing.Color]::FromArgb(40, 42, 54)
$pnlHostHint.BorderStyle = "FixedSingle"
$lblHostConnHint = New-Object System.Windows.Forms.Label
$lblHostConnHint.Location = New-Object System.Drawing.Point(10, 8)
$lblHostConnHint.Size = New-Object System.Drawing.Size(484, 46)
$lblHostConnHint.ForeColor = [System.Drawing.Color]::FromArgb(195, 215, 245)
$lblHostConnHint.Font = New-Object System.Drawing.Font("Segoe UI", 8.5)
$pnlHostHint.Controls.Add($lblHostConnHint)
$tabHost.Controls.Add($pnlHostHint)

$pnlModePreview = New-Object System.Windows.Forms.Panel
$pnlModePreview.Location = New-Object System.Drawing.Point(16, 484)
$pnlModePreview.Size = New-Object System.Drawing.Size(504, 42)
$pnlModePreview.BackColor = $bgInput
$pnlModePreview.BorderStyle = "FixedSingle"
$lblModePreview = New-Object System.Windows.Forms.Label
$lblModePreview.Location = New-Object System.Drawing.Point(8, 4)
$lblModePreview.Size = New-Object System.Drawing.Size(488, 36)
$lblModePreview.ForeColor = [System.Drawing.Color]::FromArgb(200, 224, 255)
$lblModePreview.Font = New-Object System.Drawing.Font("Segoe UI", 8.0)
$lblModePreview.Text = $Modes[0].Summary + "  [F10 Start | F11 Switch Live]"
$pnlModePreview.Controls.Add($lblModePreview)
$tabHost.Controls.Add($pnlModePreview)

function Update-HostConnUI {
    $hp = 27777
    if (-not ([int]::TryParse($txtHostPort.Text.Trim(), [ref]$hp) -and $hp -ge 1 -and $hp -le 65535)) { $hp = 27777 }
    $code = Encode-InviteCode $lanIp $hp
    $idx = $cmbHostConn.SelectedIndex
    if ($idx -eq 1) {
        $pnlHostRelay.Visible = $true
        $pnlHostHint.Visible = $false
        $pnlModePreview.Visible = $true
        $pnlModePreview.Location = New-Object System.Drawing.Point(16, 540)
        if ($btnHostLaunch) { $btnHostLaunch.Location = New-Object System.Drawing.Point(16, 590) }
        $lblHostPort.Visible = $false
        $txtHostPort.Visible = $false
        $rc = if ($txtHostRoom.Text.Trim()) { $txtHostRoom.Text.Trim() } else { "CAMP-101" }
        $parsed = Parse-RelayHostPort $txtHostRelay.Text 27779
        if ($parsed) {
            $lblInvite.Text = "Online Invite:  $rc@$($parsed.Host):$($parsed.Port)"
        } else {
            $lblInvite.Text = "Online Room Code:  $rc   (Enter Relay Server below)"
        }
        $btnCopyInvite.Text = "Copy Invite"
    } else {
        $pnlHostRelay.Visible = $false
        $pnlHostHint.Visible = $true
        $pnlModePreview.Visible = $true
        $pnlModePreview.Location = New-Object System.Drawing.Point(16, 484)
        if ($btnHostLaunch) { $btnHostLaunch.Location = New-Object System.Drawing.Point(16, 534) }
        $lblHostPort.Visible = $true
        $txtHostPort.Visible = $true
        $lblInvite.Text = "LAN && Direct Invite:  $code   (${lanIp}:$hp)"
        $lblHostConnHint.Text = "Wi-Fi / LAN && Direct: Friends on Wi-Fi see your lobby automatically under Join LAN, or share the Invite Code over Tailscale / Direct UDP."
        $btnCopyInvite.Text = "Copy Invite"
    }
}

$cmbHostConn.Add_SelectedIndexChanged({ Update-HostConnUI })
$txtHostPort.Add_TextChanged({ Update-HostConnUI })
$txtHostRoom.Add_TextChanged({ Update-HostConnUI })
$txtHostRelay.Add_TextChanged({
    if ($txtOnlineRelay -and $txtOnlineRelay.Text.Trim() -ne $txtHostRelay.Text.Trim()) { $txtOnlineRelay.Text = $txtHostRelay.Text.Trim() }
    Update-HostConnUI
})
$txtHostRelay.Add_KeyDown({
    if ($_.KeyCode -eq "Enter") { $_.SuppressKeyPress = $true; $btnTestHostRelay.PerformClick() }
})
$btnGenRoom.Add_Click({
    $txtHostRoom.Text = New-PsyRoomCode
    Update-HostConnUI
})
$RecentRelaysPath = Join-Path (Join-Path $env:LOCALAPPDATA "psycoopdx") "recent-relays.json"
function Get-RecentRelays {
    try {
        if (Test-Path -LiteralPath $RecentRelaysPath) {
            $arr = Get-Content -LiteralPath $RecentRelaysPath -Raw -Encoding UTF8 | ConvertFrom-Json
            if ($arr) { return ,@($arr | ForEach-Object { "$_".Trim() } | Where-Object { $_ }) }
        }
    } catch {}
    return ,@()
}
function Save-RecentRelay([string]$rawSpec) {
    $parsed = Parse-RelayHostPort $rawSpec 27779
    if (-not $parsed) { return }
    $norm = "$($parsed.Host):$($parsed.Port)"
    $list = New-Object 'System.Collections.Generic.List[string]'
    [void]$list.Add($norm)
    foreach ($item in (Get-RecentRelays)) {
        if ($item.ToLower() -ne $norm.ToLower() -and $list.Count -lt 6) { [void]$list.Add($item) }
    }
    try {
        $dir = Split-Path -Parent $RecentRelaysPath
        if (-not (Test-Path -LiteralPath $dir)) { New-Item -ItemType Directory -Path $dir -Force | Out-Null }
        ConvertTo-Json @($list) | Set-Content -LiteralPath $RecentRelaysPath -Encoding UTF8
    } catch {}
}

$btnTestHostRelay.Add_Click({
    $btnTestHostRelay.Enabled = $false
    $lblHostRelayStatus.Text = "Testing relay..."
    $form.Refresh()
    $res = Test-RelayServer $txtHostRelay.Text
    $lblHostRelayStatus.Text = $res.Message
    $lblHostRelayStatus.ForeColor = if ($res.Reachable) { [System.Drawing.Color]::FromArgb(110, 225, 130) } else { [System.Drawing.Color]::FromArgb(255, 135, 120) }
    if ($res.Reachable) { Save-RecentRelay $txtHostRelay.Text; if ($script:RefreshRecentRelaysUi) { & $script:RefreshRecentRelaysUi } }
    $btnTestHostRelay.Enabled = $true
})
$copyResetTimer = New-Object System.Windows.Forms.Timer
$copyResetTimer.Interval = 1800
$copyResetTimer.Add_Tick({
    $copyResetTimer.Stop()
    $btnCopyInvite.Text = "Copy Invite"
})
$btnCopyInvite.Add_Click({
    if ($cmbHostConn.SelectedIndex -eq 1) {
        $rc = if ($txtHostRoom.Text.Trim()) { $txtHostRoom.Text.Trim() } else { "CAMP-101" }
        $parsed = Parse-RelayHostPort $txtHostRelay.Text 27779
        $shareVal = if ($parsed) { "$rc@$($parsed.Host):$($parsed.Port)" } else { $rc }
        [System.Windows.Forms.Clipboard]::SetText($shareVal)
    } else {
        $p = Get-ValidPort $txtHostPort.Text 27777
        $code = Encode-InviteCode $lanIp $p
        [System.Windows.Forms.Clipboard]::SetText($code)
    }
    $btnCopyInvite.Text = "Copied!"
    $copyResetTimer.Stop()
    $copyResetTimer.Start()
})
$cmbHostMode.Add_SelectedIndexChanged({
    if ($cmbHostMode.SelectedIndex -ge 0 -and $cmbHostMode.SelectedIndex -lt $Modes.Count) {
        $lblModePreview.Text = $Modes[$cmbHostMode.SelectedIndex].Summary + "  [F10 Start | F11 Switch Live]"
        $newModeId = $Modes[$cmbHostMode.SelectedIndex].Id
        if ($newModeId -eq "freeroam") { $chkEnemiesAttack.Checked = $false }
        elseif ($script:LastHostModeId -eq "freeroam") { $chkEnemiesAttack.Checked = $true }
        $script:LastHostModeId = $newModeId
    }
    Update-HostModeUI
})

$btnHostLaunch = New-Object System.Windows.Forms.Button
$btnHostLaunch.Text = "Host && Launch Psychonauts"
$btnHostLaunch.Location = New-Object System.Drawing.Point(16, 534)
$btnHostLaunch.Size = New-Object System.Drawing.Size(504, 38)
$btnHostLaunch.BackColor = $accent
$btnHostLaunch.ForeColor = [System.Drawing.Color]::White
$btnHostLaunch.Font = New-Object System.Drawing.Font("Segoe UI", 11, [System.Drawing.FontStyle]::Bold)
$btnHostLaunch.FlatStyle = "Flat"
$btnHostLaunch.Add_Click({
    $p = Get-ValidPort $txtHostPort.Text 27777
    $rHost = ""; $rPort = 27779; $rCode = ""; $isPublic = $false
    if ($cmbHostConn.SelectedIndex -eq 1) {
        $parsed = Parse-RelayHostPort $txtHostRelay.Text 27779
        if (-not $parsed) {
            [System.Windows.Forms.MessageBox]::Show((Get-RelayError $txtHostRelay.Text), "Invalid PsyNet Relay Server", "OK", "Warning") | Out-Null
            return
        }
        $rHost = $parsed.Host
        $rPort = $parsed.Port
        Save-RecentRelay "$($parsed.Host):$($parsed.Port)"
        if ($script:RefreshRecentRelaysUi) { & $script:RefreshRecentRelaysUi }
        $rCode = ($txtHostRoom.Text -replace '[^A-Za-z0-9_-]', '')
        if ($rCode.Length -gt 32) { $rCode = $rCode.Substring(0, 32) }
        if (-not $rCode) {
            $rCode = New-PsyRoomCode
            $txtHostRoom.Text = $rCode
        } elseif ($rCode.Length -lt 2 -or $rCode -match '^\d+$') {
            [System.Windows.Forms.MessageBox]::Show("Room Code must be 2-32 letters/numbers (not digits only), e.g. CAMP-482.", "psycoopdx", "OK", "Warning") | Out-Null
            return
        }
        $txtHostRoom.Text = $rCode
        $isPublic = $chkPublicListing.Checked
    }
    $selModeId = $Modes[$cmbHostMode.SelectedIndex].Id
    $isCoop = ($selModeId -eq "coop")
    $isBossRush = ($selModeId -eq "boss_rush")
    $selChar = if ($cmbHostChar.SelectedIndex -ge 0 -and $cmbHostChar.SelectedIndex -lt $script:FilteredCharacters.Count) {
        $script:FilteredCharacters[$cmbHostChar.SelectedIndex].Id
    } else { "raz" }
    Launch-PsyCoop @{
        GameDir           = $txtDir.Text
        Mode              = "host"
        HostIp            = "127.0.0.1"
        Port              = $p
        PlayerName        = $txtHostName.Text
        Character         = $selChar
        Gamemode          = $selModeId
        StartLevel        = if ($isBossRush) { "LLLL" } elseif ($isCoop -and -not $chkFreeRoam.Checked) { "CAMA" } else { $Worlds[$cmbHostWorld.SelectedIndex].Code }
        SkipIntro         = $true
        KeepCutscenes     = if ($isCoop) { $chkKeepCutscenes.Checked } else { $false }
        RelayHost         = $rHost
        RelayPort         = $rPort
        RoomCode          = $rCode
        ServerName        = $txtServerName.Text
        Password          = $txtHostPass.Text
        PublicListing     = $isPublic
        UnlockAllPowers   = if ($isCoop) { $chkUnlockPowers.Checked } else { $true }
        UnlockAllItems    = if ($isCoop) { $chkUnlockItems.Checked } else { $true }
        PlayerCollision   = $chkPlayerCollision.Checked
        FriendlyFire      = $chkFriendlyFire.Checked
        EnemyDamagePct    = $EnemyDmgVals[$cmbEnemyDmg.SelectedIndex]
        EnemyHealthPct    = $EnemyHpVals[$cmbEnemyHp.SelectedIndex]
        EnemySpeedPct     = $EnemySpdVals[$cmbEnemySpd.SelectedIndex]
        GravityPct        = $GravityVals[$cmbGravity.SelectedIndex]
        PlayerSpeedPct    = $PlayerSpdVals[$cmbPlayerSpd.SelectedIndex]
        PlayerScalePct    = $PlayerScaleVals[$cmbPlayerScale.SelectedIndex]
        OneHitKo          = $chkOneHitKo.Checked
        EnemiesAttack             = $chkEnemiesAttack.Checked
        AttackPassiveAnimals      = $chkAttackPassiveAnimals.Checked
        PeacefulAggressiveAnimals = $chkPeacefulAggressiveAnimals.Checked
        CoopRevive        = if ($isCoop -or $isBossRush) { $chkCoopRevive.Checked } else { $false }
        SharedHealing     = if ($isCoop -or $isBossRush) { $chkSharedHeal.Checked } else { $false }
        HubWarpPortal     = if ($isCoop) { $chkFreeRoam.Checked } else { $true }
        ShowStoryIntro    = if ($isCoop) { $chkStoryIntro.Checked } else { $false }
        FreeRoamOverride  = if ($isCoop) { $chkFreeRoam.Checked } else { $true }
        CoopSaveSlot      = if ($isCoop) { $SaveSlotIds[$cmbSaveSlot.SelectedIndex] } else { "" }
        HideTimeSec       = $HideTimeVals[$cmbHideTime.SelectedIndex]
        RoundTimeSec      = $RoundTimeVals[$cmbRoundTime.SelectedIndex]
        CaughtJoinSeekers = $chkCaughtJoin.Checked
        InitialSeekers    = $cmbInitSeekers.SelectedIndex + 1
        SeekerStartMap    = $Worlds[$cmbSeekerMap.SelectedIndex].Code
        ScoreGoal         = $ScoreGoalVals[$cmbScoreGoal.SelectedIndex]
        TagShieldSec      = $TagShieldVals[$cmbTagShield.SelectedIndex]
    }
})
$tabHost.Controls.Add($btnHostLaunch)
Update-HostModeUI
Update-HostConnUI

# --- JOIN TAB (Uses single profile from Your Profile tab!) ---
$lblJoinProfileNote = Add-FieldLabel $tabJoin "Joining as Raz - Razputin Aquato" 16 18
$lblJoinProfileNote.ForeColor = [System.Drawing.Color]::FromArgb(200, 224, 255)
$lblJoinProfileNote.Font = New-Object System.Drawing.Font("Segoe UI", 9.0, [System.Drawing.FontStyle]::Bold)

$btnEditProfJoin = New-Object System.Windows.Forms.Button
$btnEditProfJoin.Text = "Edit Profile"
$btnEditProfJoin.Location = New-Object System.Drawing.Point(424, 13)
$btnEditProfJoin.Size = New-Object System.Drawing.Size(96, 26)
$btnEditProfJoin.BackColor = $bgInput; $btnEditProfJoin.ForeColor = $fgText
Style-FlatButton $btnEditProfJoin $false
$btnEditProfJoin.Add_Click({ $tabs.SelectedTab = $tabProfile })
$tabJoin.Controls.Add($btnEditProfJoin)

function Update-ProfileSummaryUI {
    $nm = if ($txtHostName.Text.Trim()) { $txtHostName.Text.Trim() } else { "Raz" }
    $ch = if ($cmbHostChar.SelectedIndex -ge 0 -and $cmbHostChar.SelectedIndex -lt $script:FilteredCharacters.Count) {
        $script:FilteredCharacters[$cmbHostChar.SelectedIndex].Name
    } else { "Razputin Aquato" }
    $lblJoinProfileNote.Text = "Joining as $nm  -  $ch"
}
$txtHostName.Add_TextChanged({ Update-ProfileSummaryUI })
$cmbHostChar.Add_SelectedIndexChanged({ Update-ProfileSummaryUI })
Update-ProfileSummaryUI

Add-FieldLabel $tabJoin "Password (Opt):" 16 52 | Out-Null
$txtJoinPass = New-Object System.Windows.Forms.TextBox
$txtJoinPass.UseSystemPasswordChar = $true
$txtJoinPass.Location = New-Object System.Drawing.Point(170, 49)
$txtJoinPass.Size = New-Object System.Drawing.Size(220, 25)
$txtJoinPass.BackColor = $bgInput; $txtJoinPass.ForeColor = $fgText; $txtJoinPass.BorderStyle = "FixedSingle"
$txtJoinPass.Add_KeyDown({
    if ($_.KeyCode -eq "Enter") { $_.SuppressKeyPress = $true; $btnJoinLaunch.PerformClick() }
})
$tabJoin.Controls.Add($txtJoinPass)

$txtJoinName = $txtHostName
$cmbJoinChar = $cmbHostChar

Add-FieldLabel $tabJoin "Invite Code, IP, or Room:" 16 90 | Out-Null
$txtJoinTarget = New-Object System.Windows.Forms.TextBox
$txtJoinTarget.Text = ""
$txtJoinTarget.Location = New-Object System.Drawing.Point(170, 87)
$txtJoinTarget.Size = New-Object System.Drawing.Size(164, 25)
$txtJoinTarget.BackColor = $bgInput; $txtJoinTarget.ForeColor = $fgText; $txtJoinTarget.BorderStyle = "FixedSingle"
$txtJoinTarget.Add_KeyDown({
    if ($_.KeyCode -eq "Enter") { $_.SuppressKeyPress = $true; $btnJoinLaunch.PerformClick() }
})
$tabJoin.Controls.Add($txtJoinTarget)

$btnPasteJoin = New-Object System.Windows.Forms.Button
$btnPasteJoin.Text = "Paste"
$btnPasteJoin.Location = New-Object System.Drawing.Point(338, 86)
$btnPasteJoin.Size = New-Object System.Drawing.Size(54, 26)
$btnPasteJoin.BackColor = $bgInput; $btnPasteJoin.ForeColor = $fgText
Style-FlatButton $btnPasteJoin $false
$toolTip.SetToolTip($btnPasteJoin, "Paste Invite Code, Online Invite, or IP from clipboard")
$btnPasteJoin.Add_Click({
    try {
        $clip = [System.Windows.Forms.Clipboard]::GetText()
        if ($clip) { $txtJoinTarget.Text = $clip.Trim() }
    } catch {}
})
$tabJoin.Controls.Add($btnPasteJoin)

Add-FieldLabel $tabJoin "Port:" 400 90 | Out-Null
$txtJoinPort = New-Object System.Windows.Forms.TextBox
$txtJoinPort.Text = "27777"
$txtJoinPort.Location = New-Object System.Drawing.Point(440, 87)
$txtJoinPort.Size = New-Object System.Drawing.Size(80, 25)
$txtJoinPort.BackColor = $bgInput; $txtJoinPort.ForeColor = $fgText; $txtJoinPort.BorderStyle = "FixedSingle"
$tabJoin.Controls.Add($txtJoinPort)

$lblJoinDetect = New-Object System.Windows.Forms.Label
$lblJoinDetect.Text = "Click Scan LAN below, or paste a PSY-... Invite Code, Host IP, or Online Room Code."
$lblJoinDetect.ForeColor = $fgMuted
$lblJoinDetect.Font = New-Object System.Drawing.Font("Segoe UI", 8.2)
$lblJoinDetect.Location = New-Object System.Drawing.Point(16, 118)
$lblJoinDetect.Size = New-Object System.Drawing.Size(504, 18)
$tabJoin.Controls.Add($lblJoinDetect)

$txtJoinTarget.Add_TextChanged({
    $raw = $txtJoinTarget.Text.Trim()
    $bundled = Parse-OnlineInvite $raw
    if (-not $raw) {
        $lblJoinDetect.Text = "Click Scan LAN below, or paste an Online Invite (CAMP-482@host:27779), PSY-... Code, or IP."
        $lblJoinDetect.ForeColor = $fgMuted
    } elseif ($bundled) {
        $lblJoinDetect.Text = "Detected: 1-Step Online Invite -> Room '$($bundled.RoomCode)' on $($bundled.Host):$($bundled.Port)"
        $lblJoinDetect.ForeColor = [System.Drawing.Color]::FromArgb(110, 225, 130)
    } elseif ($raw.ToUpper().StartsWith("PSY-")) {
        $dec = Decode-InviteCode $raw
        if ($dec) {
            $lblJoinDetect.Text = "Detected: Direct Invite Code -> $($dec.Ip):$($dec.Port)"
            $lblJoinDetect.ForeColor = [System.Drawing.Color]::FromArgb(110, 225, 130)
        } else {
            $lblJoinDetect.Text = "Incomplete Invite Code (expected PSY-XXXX-XXXX-XXXX)."
            $lblJoinDetect.ForeColor = [System.Drawing.Color]::FromArgb(255, 180, 95)
        }
    } elseif ($raw -match '^(\d{1,3})\.(\d{1,3})\.(\d{1,3})\.(\d{1,3})(?::(\d+))?$') {
        $octetsOk = ([int]$Matches[1] -le 255) -and ([int]$Matches[2] -le 255) -and ([int]$Matches[3] -le 255) -and ([int]$Matches[4] -le 255)
        $portOk = (-not $Matches[5]) -or (([int]$Matches[5] -ge 1) -and ([int]$Matches[5] -le 65535))
        if ($octetsOk -and $portOk) {
            $lblJoinDetect.Text = "Detected: Direct IP Address ($raw)"
            $lblJoinDetect.ForeColor = [System.Drawing.Color]::FromArgb(110, 225, 130)
        } else {
            $lblJoinDetect.Text = "Invalid IPv4 address or port (octets 0-255, port 1-65535)."
            $lblJoinDetect.ForeColor = [System.Drawing.Color]::FromArgb(255, 135, 120)
        }
    } elseif ($raw -match '^[A-Za-z0-9_-]{2,32}$' -and $raw -notmatch '^\d+$') {
        $pRelay = Parse-RelayHostPort $txtOnlineRelay.Text 27779
        if ($pRelay) {
            $lblJoinDetect.Text = "Detected: Online Room Code '$raw' via $($pRelay.Host):$($pRelay.Port)"
            $lblJoinDetect.ForeColor = [System.Drawing.Color]::FromArgb(110, 225, 130)
        } else {
            $lblJoinDetect.Text = "Detected: Online Room Code '$raw' - set Relay Server on the Online Browser tab."
            $lblJoinDetect.ForeColor = [System.Drawing.Color]::FromArgb(255, 180, 95)
        }
    } else {
        $lblJoinDetect.Text = "Enter a valid PSY-... Invite Code, IP:Port, or Room Code."
        $lblJoinDetect.ForeColor = [System.Drawing.Color]::FromArgb(255, 135, 120)
    }
})

Add-FieldLabel $tabJoin "Local Network (LAN) Lobbies:" 16 148 | Out-Null
$btnScan = New-Object System.Windows.Forms.Button
$btnScan.Text = "Scan LAN"
$btnScan.Location = New-Object System.Drawing.Point(424, 143)
$btnScan.Size = New-Object System.Drawing.Size(96, 26)
$btnScan.BackColor = $bgInput; $btnScan.ForeColor = $fgText; $btnScan.FlatStyle = "Flat"
$tabJoin.Controls.Add($btnScan)

$lstLan = New-Object System.Windows.Forms.ListBox
$lstLan.Location = New-Object System.Drawing.Point(16, 176)
$lstLan.Size = New-Object System.Drawing.Size(504, 210)
$lstLan.BackColor = $bgInput; $lstLan.ForeColor = $fgText; $lstLan.BorderStyle = "FixedSingle"
$lstLan.Add_DoubleClick({
    if ($lstLan.SelectedIndex -ge 0 -and $lstLan.SelectedIndex -lt $script:LanResults.Count) {
        $btnJoinLaunch.PerformClick()
    }
})
$tabJoin.Controls.Add($lstLan)

function Show-PasswordPromptDialog([string]$ServerLabel) {
    $dlg = New-Object System.Windows.Forms.Form
    $dlg.Text = "Password Required"
    $dlg.Size = New-Object System.Drawing.Size(390, 175)
    $dlg.StartPosition = "CenterParent"
    $dlg.FormBorderStyle = "FixedDialog"
    $dlg.MaximizeBox = $false
    $dlg.MinimizeBox = $false
    $dlg.BackColor = $bgCard
    $dlg.ForeColor = $fgText

    $lbl = New-Object System.Windows.Forms.Label
    $lbl.Text = "'$ServerLabel' is password protected. Enter the server password:"
    $lbl.Location = New-Object System.Drawing.Point(16, 16)
    $lbl.Size = New-Object System.Drawing.Size(344, 34)
    $lbl.ForeColor = $fgText
    $dlg.Controls.Add($lbl)

    $tb = New-Object System.Windows.Forms.TextBox
    $tb.Location = New-Object System.Drawing.Point(16, 56)
    $tb.Size = New-Object System.Drawing.Size(344, 26)
    $tb.UseSystemPasswordChar = $true
    $tb.BackColor = $bgInput; $tb.ForeColor = $fgText; $tb.BorderStyle = "FixedSingle"
    $dlg.Controls.Add($tb)

    $btnCancel = New-Object System.Windows.Forms.Button
    $btnCancel.Text = "Cancel"
    $btnCancel.Location = New-Object System.Drawing.Point(186, 96)
    $btnCancel.Size = New-Object System.Drawing.Size(82, 30)
    $btnCancel.BackColor = $bgInput; $btnCancel.ForeColor = $fgText; $btnCancel.FlatStyle = "Flat"
    $btnCancel.DialogResult = [System.Windows.Forms.DialogResult]::Cancel
    $dlg.Controls.Add($btnCancel)

    $btnOk = New-Object System.Windows.Forms.Button
    $btnOk.Text = "Join Server"
    $btnOk.Location = New-Object System.Drawing.Point(274, 96)
    $btnOk.Size = New-Object System.Drawing.Size(86, 30)
    $btnOk.BackColor = $accent; $btnOk.ForeColor = [System.Drawing.Color]::White; $btnOk.FlatStyle = "Flat"
    $btnOk.Add_Click({
        if (-not $tb.Text.Trim()) {
            $lbl.Text = "Please enter the server password for '$ServerLabel':"
            $lbl.ForeColor = [System.Drawing.Color]::FromArgb(255, 135, 120)
            $tb.Focus() | Out-Null
            return
        }
        $dlg.DialogResult = [System.Windows.Forms.DialogResult]::OK
        $dlg.Close()
    })
    $dlg.Controls.Add($btnOk)

    $dlg.AcceptButton = $btnOk
    $dlg.CancelButton = $btnCancel
    if ($dlg.ShowDialog($form) -eq [System.Windows.Forms.DialogResult]::OK) {
        return $tb.Text.Trim()
    }
    return $null
}

$script:LanResults = @()
$btnScan.Add_Click({
    $btnScan.Enabled = $false
    $btnScan.Text = "Scanning..."
    $form.Refresh()
    $lstLan.Items.Clear()
    $script:LanResults = @(Scan-LanLobbies 1800)
    if ($script:LanResults.Count -eq 0) {
        [void]$lstLan.Items.Add("No LAN lobbies found. Click Scan LAN again, or check the Online Browser tab.")
    } else {
        foreach ($l in $script:LanResults) {
            $lockTag = if ($l.HasPassword) { "[PASSWORD REQUIRED] " } else { "" }
            $title = if ($l.ServerName) { $l.ServerName } else { $l.Host }
            [void]$lstLan.Items.Add("$lockTag$title  -  $($l.Ip):$($l.Port)  ($($l.Players), $($l.Mode), $($l.Level))")
        }
    }
    $btnScan.Text = "Scan LAN"
    $btnScan.Enabled = $true
})

$lstLan.Add_SelectedIndexChanged({
    if ($lstLan.SelectedIndex -ge 0 -and $lstLan.SelectedIndex -lt $script:LanResults.Count) {
        $sel = $script:LanResults[$lstLan.SelectedIndex]
        $txtJoinTarget.Text = $sel.Ip
        $txtJoinPort.Text = "$($sel.Port)"
    }
})

$btnJoinLaunch = New-Object System.Windows.Forms.Button
$btnJoinLaunch.Text = "Join && Launch Psychonauts"
$btnJoinLaunch.Location = New-Object System.Drawing.Point(16, 422)
$btnJoinLaunch.Size = New-Object System.Drawing.Size(504, 42)
$btnJoinLaunch.BackColor = $accent
$btnJoinLaunch.ForeColor = [System.Drawing.Color]::White
$btnJoinLaunch.Font = New-Object System.Drawing.Font("Segoe UI", 11, [System.Drawing.FontStyle]::Bold)
$btnJoinLaunch.FlatStyle = "Flat"
$btnJoinLaunch.Add_Click({
    $target = $txtJoinTarget.Text.Trim()
    $p = Get-ValidPort $txtJoinPort.Text 27777
    if (-not $target) {
        [System.Windows.Forms.MessageBox]::Show("Select a LAN lobby or enter an Online Invite (CAMP-482@host:27779), PSY-... Code, Host IP, or Room Code.", "PsyCoopDX", "OK", "Warning") | Out-Null
        return
    }
    $bundledInvite = Parse-OnlineInvite $target
    if ($bundledInvite) {
        $invitePw = $txtJoinPass.Text.Trim()
        if (-not $invitePw) {
            foreach ($ol in $script:OnlineResults) {
                if ($ol.RoomCode -and ($ol.RoomCode -ieq $bundledInvite.RoomCode) -and $ol.HasPassword) {
                    $prompted = Show-PasswordPromptDialog $ol.ServerName
                    if (-not $prompted) { return }
                    $invitePw = $prompted
                    break
                }
            }
        }
        Save-RecentRelay "$($bundledInvite.Host):$($bundledInvite.Port)"
        if ($script:RefreshRecentRelaysUi) { & $script:RefreshRecentRelaysUi }
        Launch-PsyCoop @{
            GameDir       = $txtDir.Text
            Mode          = "client"
            HostIp        = $bundledInvite.Host
            Port          = $bundledInvite.Port
            PlayerName    = $txtJoinName.Text
            Character     = if ($cmbJoinChar.SelectedIndex -ge 0 -and $cmbJoinChar.SelectedIndex -lt $script:FilteredCharacters.Count) { $script:FilteredCharacters[$cmbJoinChar.SelectedIndex].Id } else { "raz" }
            Gamemode      = "coop"
            StartLevel    = ""
            SkipIntro     = $chkSkipIntro.Checked
            KeepCutscenes = $false
            RelayHost     = $bundledInvite.Host
            RelayPort     = $bundledInvite.Port
            RoomCode      = $bundledInvite.RoomCode
            Password      = $invitePw
        }
        return
    }
    $ipObj = $null
    if ($target.ToUpper().StartsWith("PSY-")) {
        $decoded = Decode-InviteCode $target
        if (-not $decoded) {
            [System.Windows.Forms.MessageBox]::Show("Invalid invite code format. Expected PSY-XXXX-XXXX-XXXX.", "PsyCoopDX", "OK", "Warning") | Out-Null
            return
        }
        $target = $decoded.Ip
        $p = $decoded.Port
    } elseif ($target -match '^(\d{1,3}(?:\.\d{1,3}){3}):(\d+)$') {
        $parsedP = 0
        if (-not [System.Net.IPAddress]::TryParse($Matches[1].Trim(), [ref]$ipObj) -or
            -not ([int]::TryParse($Matches[2], [ref]$parsedP) -and $parsedP -ge 1 -and $parsedP -le 65535)) {
            [System.Windows.Forms.MessageBox]::Show("Invalid IP:Port address '$target'. Port must be 1-65535.", "PsyCoopDX", "OK", "Warning") | Out-Null
            return
        }
        $target = $Matches[1].Trim()
        $p = $parsedP
    } elseif ([System.Net.IPAddress]::TryParse($target, [ref]$ipObj)) {
        # Direct IPv4 address using Join Port box
    } elseif ($target -match '^[A-Za-z0-9_-]{2,32}$' -and $target -notmatch '^\d+$') {
        # Treat as Online Room Code via PsyNet Relay
        $pRelay = Parse-RelayHostPort $txtOnlineRelay.Text 27779
        if (-not $pRelay) {
            [System.Windows.Forms.MessageBox]::Show("'$target' looks like an Online Room Code. First enter a PsyNet Relay Server on the Online Browser tab.", "PsyNet Relay Required", "OK", "Warning") | Out-Null
            $tabs.SelectedTab = $tabOnline
            return
        }
        $roomPw = $txtJoinPass.Text.Trim()
        if (-not $roomPw) {
            foreach ($ol in $script:OnlineResults) {
                if ($ol.RoomCode -and ($ol.RoomCode -ieq $target) -and $ol.HasPassword) {
                    $prompted = Show-PasswordPromptDialog $ol.ServerName
                    if (-not $prompted) { return }
                    $roomPw = $prompted
                    break
                }
            }
        }
        Save-RecentRelay "$($pRelay.Host):$($pRelay.Port)"
        if ($script:RefreshRecentRelaysUi) { & $script:RefreshRecentRelaysUi }
        Launch-PsyCoop @{
            GameDir       = $txtDir.Text
            Mode          = "client"
            HostIp        = $pRelay.Host
            Port          = $pRelay.Port
            PlayerName    = $txtJoinName.Text
            Character     = if ($cmbJoinChar.SelectedIndex -ge 0 -and $cmbJoinChar.SelectedIndex -lt $script:FilteredCharacters.Count) { $script:FilteredCharacters[$cmbJoinChar.SelectedIndex].Id } else { "raz" }
            Gamemode      = "coop"
            StartLevel    = ""
            SkipIntro     = $chkSkipIntro.Checked
            KeepCutscenes = $false
            RelayHost     = $pRelay.Host
            RelayPort     = $pRelay.Port
            RoomCode      = $target
            Password      = $roomPw
        }
        return
    } else {
        [System.Windows.Forms.MessageBox]::Show("Invalid join target '$target'. Enter an Online Invite (CAMP-482@host:27779), PSY-... Code, IP:Port, or Room Code.", "PsyCoopDX", "OK", "Warning") | Out-Null
        return
    }
    $joinPw = $txtJoinPass.Text.Trim()
    if (-not $joinPw) {
        foreach ($lan in $script:LanResults) {
            if ($lan.Ip -eq $target -and $lan.Port -eq $p -and $lan.HasPassword) {
                $prompted = Show-PasswordPromptDialog $lan.ServerName
                if (-not $prompted) { return }
                $joinPw = $prompted
                break
            }
        }
    }
    Launch-PsyCoop @{
        GameDir       = $txtDir.Text
        Mode          = "client"
        HostIp        = $target
        Port          = $p
        PlayerName    = $txtJoinName.Text
        Character     = if ($cmbJoinChar.SelectedIndex -ge 0 -and $cmbJoinChar.SelectedIndex -lt $script:FilteredCharacters.Count) { $script:FilteredCharacters[$cmbJoinChar.SelectedIndex].Id } else { "raz" }
        Gamemode      = "coop"
        StartLevel    = ""
        SkipIntro     = $chkSkipIntro.Checked
        KeepCutscenes = $false
        Password      = $joinPw
    }
})
$tabJoin.Controls.Add($btnJoinLaunch)

# --- ONLINE SERVER BROWSER TAB ---
Add-FieldLabel $tabOnline "Relay (host:27779):" 16 18 | Out-Null
$txtOnlineRelay = New-Object System.Windows.Forms.TextBox
$txtOnlineRelay.Text = ""
$txtOnlineRelay.Location = New-Object System.Drawing.Point(145, 15)
$txtOnlineRelay.Size = New-Object System.Drawing.Size(218, 25)
$txtOnlineRelay.BackColor = $bgInput; $txtOnlineRelay.ForeColor = $fgText; $txtOnlineRelay.BorderStyle = "FixedSingle"
$txtOnlineRelay.Add_TextChanged({
    if ($txtHostRelay.Text.Trim() -ne $txtOnlineRelay.Text.Trim()) { $txtHostRelay.Text = $txtOnlineRelay.Text.Trim() }
})
$tabOnline.Controls.Add($txtOnlineRelay)

$btnTestOnlineRelay = New-Object System.Windows.Forms.Button
$btnTestOnlineRelay.Text = "Test"
$btnTestOnlineRelay.Location = New-Object System.Drawing.Point(370, 14)
$btnTestOnlineRelay.Size = New-Object System.Drawing.Size(62, 26)
$btnTestOnlineRelay.BackColor = $bgInput; $btnTestOnlineRelay.ForeColor = $fgText; $btnTestOnlineRelay.FlatStyle = "Flat"
$tabOnline.Controls.Add($btnTestOnlineRelay)

$btnRefreshOnline = New-Object System.Windows.Forms.Button
$btnRefreshOnline.Text = "Refresh"
$btnRefreshOnline.Location = New-Object System.Drawing.Point(438, 14)
$btnRefreshOnline.Size = New-Object System.Drawing.Size(82, 26)
$btnRefreshOnline.BackColor = $accent; $btnRefreshOnline.ForeColor = [System.Drawing.Color]::White; $btnRefreshOnline.FlatStyle = "Flat"
$tabOnline.Controls.Add($btnRefreshOnline)

$lblOnlineStatus = New-Object System.Windows.Forms.Label
$lblOnlineStatus.Text = "Enter a psycoop_relay server address (hostname:27779) above and click Refresh."
$lblOnlineStatus.ForeColor = $fgMuted
$lblOnlineStatus.Font = New-Object System.Drawing.Font("Segoe UI", 8.2)
$lblOnlineStatus.Location = New-Object System.Drawing.Point(16, 46)
$lblOnlineStatus.Size = New-Object System.Drawing.Size(346, 18)
$tabOnline.Controls.Add($lblOnlineStatus)

$cmbRecentRelays = New-Object System.Windows.Forms.ComboBox
$cmbRecentRelays.DropDownStyle = "DropDownList"
$cmbRecentRelays.Location = New-Object System.Drawing.Point(368, 43)
$cmbRecentRelays.Size = New-Object System.Drawing.Size(152, 22)
$cmbRecentRelays.BackColor = $bgInput; $cmbRecentRelays.ForeColor = $fgText
$cmbRecentRelays.Add_SelectedIndexChanged({
    if ($cmbRecentRelays.SelectedIndex -gt 0) {
        $picked = "$($cmbRecentRelays.SelectedItem)".Trim()
        if ($picked) {
            $txtOnlineRelay.Text = $picked
            $txtHostRelay.Text = $picked
        }
    }
})
$tabOnline.Controls.Add($cmbRecentRelays)
$script:RefreshRecentRelaysUi = {
    $cmbRecentRelays.Items.Clear()
    [void]$cmbRecentRelays.Items.Add("Recent Relays...")
    foreach ($r in (Get-RecentRelays)) { [void]$cmbRecentRelays.Items.Add($r) }
    $cmbRecentRelays.SelectedIndex = 0
}
& $script:RefreshRecentRelaysUi
$savedRelays = @(Get-RecentRelays)
if ($savedRelays.Count -gt 0 -and -not $txtHostRelay.Text.Trim()) {
    $txtHostRelay.Text = $savedRelays[0]
    $txtOnlineRelay.Text = $savedRelays[0]
}

Add-FieldLabel $tabOnline "Filter Servers:" 16 74 | Out-Null
$txtOnlineSearch = New-Object System.Windows.Forms.TextBox
$txtOnlineSearch.Text = ""
$txtOnlineSearch.Location = New-Object System.Drawing.Point(116, 71)
$txtOnlineSearch.Size = New-Object System.Drawing.Size(404, 24)
$txtOnlineSearch.BackColor = $bgInput; $txtOnlineSearch.ForeColor = $fgText; $txtOnlineSearch.BorderStyle = "FixedSingle"
$tabOnline.Controls.Add($txtOnlineSearch)

$lstOnline = New-Object System.Windows.Forms.ListBox
$lstOnline.Location = New-Object System.Drawing.Point(16, 102)
$lstOnline.Size = New-Object System.Drawing.Size(504, 212)
$lstOnline.BackColor = $bgInput; $lstOnline.ForeColor = $fgText; $lstOnline.BorderStyle = "FixedSingle"
[void]$lstOnline.Items.Add("Enter a psycoop_relay server (hostname:27779) above and click Refresh.")
$lstOnline.Add_DoubleClick({
    if ($lstOnline.SelectedIndex -ge 0 -and $lstOnline.SelectedIndex -lt $script:FilteredOnlineResults.Count) {
        $btnJoinOnline.PerformClick()
    }
})
$tabOnline.Controls.Add($lstOnline)

Add-FieldLabel $tabOnline "Private Room Code:" 16 326 | Out-Null
$txtOnlineRoomCode = New-Object System.Windows.Forms.TextBox
$txtOnlineRoomCode.Text = ""
$txtOnlineRoomCode.Location = New-Object System.Drawing.Point(145, 323)
$txtOnlineRoomCode.Size = New-Object System.Drawing.Size(165, 25)
$txtOnlineRoomCode.BackColor = $bgInput; $txtOnlineRoomCode.ForeColor = $fgText; $txtOnlineRoomCode.BorderStyle = "FixedSingle"
$txtOnlineRoomCode.Add_KeyDown({
    if ($_.KeyCode -eq "Enter") { $_.SuppressKeyPress = $true; $btnJoinOnline.PerformClick() }
})
$tabOnline.Controls.Add($txtOnlineRoomCode)

Add-FieldLabel $tabOnline "Password:" 320 326 | Out-Null
$txtOnlinePass = New-Object System.Windows.Forms.TextBox
$txtOnlinePass.UseSystemPasswordChar = $true
$txtOnlinePass.Location = New-Object System.Drawing.Point(390, 323)
$txtOnlinePass.Size = New-Object System.Drawing.Size(130, 25)
$txtOnlinePass.BackColor = $bgInput; $txtOnlinePass.ForeColor = $fgText; $txtOnlinePass.BorderStyle = "FixedSingle"
$txtOnlinePass.Add_KeyDown({
    if ($_.KeyCode -eq "Enter") { $_.SuppressKeyPress = $true; $btnJoinOnline.PerformClick() }
})
$tabOnline.Controls.Add($txtOnlinePass)

$txtOnlineRelay.Add_KeyDown({
    if ($_.KeyCode -eq "Enter") { $_.SuppressKeyPress = $true; $btnRefreshOnline.PerformClick() }
})

$lblOnlineHint = New-Object System.Windows.Forms.Label
$lblOnlineHint.Text = "Select a public server above OR type a Private Room Code (e.g. CAMP-482) to join directly."
$lblOnlineHint.ForeColor = $fgMuted
$lblOnlineHint.Font = New-Object System.Drawing.Font("Segoe UI", 8.0)
$lblOnlineHint.Location = New-Object System.Drawing.Point(16, 355)
$lblOnlineHint.Size = New-Object System.Drawing.Size(504, 18)
$tabOnline.Controls.Add($lblOnlineHint)

$btnTestOnlineRelay.Add_Click({
    $btnTestOnlineRelay.Enabled = $false
    $lblOnlineStatus.Text = "Testing relay..."
    $form.Refresh()
    $res = Test-RelayServer $txtOnlineRelay.Text
    $lblOnlineStatus.Text = $res.Message
    $lblOnlineStatus.ForeColor = if ($res.Reachable) { [System.Drawing.Color]::FromArgb(110, 225, 130) } else { [System.Drawing.Color]::FromArgb(255, 135, 120) }
    if ($res.Reachable) { Save-RecentRelay $txtOnlineRelay.Text; if ($script:RefreshRecentRelaysUi) { & $script:RefreshRecentRelaysUi } }
    $btnTestOnlineRelay.Enabled = $true
})

$script:OnlineResults = @()
$script:FilteredOnlineResults = @()
$script:OnlineLastReachable = $null
function Render-FilteredOnlineLobbies {
    $lstOnline.Items.Clear()
    $q = $txtOnlineSearch.Text.Trim().ToLower()
    $matched = @()
    foreach ($r in $script:OnlineResults) {
        $hay = "$($r.ServerName) $($r.Host) $($r.RoomCode) $($r.Mode) $($r.Level)".ToLower()
        if ((-not $q) -or $hay.Contains($q)) {
            $matched += $r
        }
    }
    $script:FilteredOnlineResults = @($matched)
    if ($script:FilteredOnlineResults.Count -eq 0) {
        if ($script:OnlineLastReachable -eq $false) {
            [void]$lstOnline.Items.Add($lblOnlineStatus.Text)
        } elseif ($q -and $script:OnlineResults.Count -gt 0) {
            [void]$lstOnline.Items.Add("No public servers match '$q'. Clear the filter above to see all servers.")
        } elseif ($script:OnlineLastReachable -eq $true) {
            [void]$lstOnline.Items.Add("Connected! No public servers active right now. Enter a Private Room Code below or host one.")
        } else {
            [void]$lstOnline.Items.Add("Enter a psycoop_relay server (hostname:27779) above and click Refresh.")
        }
        return
    }
    foreach ($r in $script:FilteredOnlineResults) {
        $lockTag = if ($r.HasPassword) { "[LOCKED] " } else { "" }
        [void]$lstOnline.Items.Add("$lockTag$($r.ServerName) - Host: $($r.Host) ($($r.Players), $($r.Mode), $($r.Level)) [$($r.RoomCode)]")
    }
}
$txtOnlineSearch.Add_TextChanged({ Render-FilteredOnlineLobbies })

$btnRefreshOnline.Add_Click({
    $btnRefreshOnline.Enabled = $false
    $btnRefreshOnline.Text = "..."
    $lblOnlineStatus.Text = "Querying relay..."
    $form.Refresh()
    $res = Query-RelayLobbies $txtOnlineRelay.Text
    $lblOnlineStatus.Text = $res.Message
    $lblOnlineStatus.ForeColor = if ($res.Reachable) { [System.Drawing.Color]::FromArgb(110, 225, 130) } else { [System.Drawing.Color]::FromArgb(255, 135, 120) }
    if ($res.Reachable) { Save-RecentRelay $txtOnlineRelay.Text; if ($script:RefreshRecentRelaysUi) { & $script:RefreshRecentRelaysUi } }
    $script:OnlineResults = @($res.Lobbies)
    $script:OnlineLastReachable = $res.Reachable
    Render-FilteredOnlineLobbies
    $btnRefreshOnline.Text = "Refresh"
    $btnRefreshOnline.Enabled = $true
})

$btnJoinOnline = New-Object System.Windows.Forms.Button
$btnJoinOnline.Text = "Join Online Server / Room Code"
$btnJoinOnline.Location = New-Object System.Drawing.Point(16, 422)
$btnJoinOnline.Size = New-Object System.Drawing.Size(504, 42)
$btnJoinOnline.BackColor = $accent
$btnJoinOnline.ForeColor = [System.Drawing.Color]::White
$btnJoinOnline.Font = New-Object System.Drawing.Font("Segoe UI", 11, [System.Drawing.FontStyle]::Bold)
$btnJoinOnline.FlatStyle = "Flat"
$btnJoinOnline.Add_Click({
    $manualRoom = $txtOnlineRoomCode.Text.Trim()
    if ($manualRoom) {
        $manualRoom = [Regex]::Replace($manualRoom, '[^A-Za-z0-9_-]', '')
        if ($manualRoom.Length -gt 32) { $manualRoom = $manualRoom.Substring(0, 32) }
        if ($manualRoom.Length -lt 2 -or $manualRoom -match '^\d+$') {
            [System.Windows.Forms.MessageBox]::Show("Room Code must be 2-32 characters (letters, numbers, '-', '_') and cannot be all digits.", "Invalid Room Code", "OK", "Warning") | Out-Null
            return
        }
        $pRelay = Parse-RelayHostPort $txtOnlineRelay.Text 27779
        if (-not $pRelay) {
            [System.Windows.Forms.MessageBox]::Show((Get-RelayError $txtOnlineRelay.Text), "Invalid PsyNet Relay Server", "OK", "Warning") | Out-Null
            return
        }
        $manualPw = $txtOnlinePass.Text.Trim()
        if (-not $manualPw) {
            foreach ($ol in $script:OnlineResults) {
                if ($ol.RoomCode -and ($ol.RoomCode -ieq $manualRoom) -and $ol.HasPassword) {
                    $prompted = Show-PasswordPromptDialog $ol.ServerName
                    if (-not $prompted) { return }
                    $manualPw = $prompted
                    break
                }
            }
        }
        Launch-PsyCoop @{
            GameDir       = $txtDir.Text
            Mode          = "client"
            HostIp        = $pRelay.Host
            Port          = $pRelay.Port
            PlayerName    = $txtJoinName.Text
            Character     = if ($cmbJoinChar.SelectedIndex -ge 0 -and $cmbJoinChar.SelectedIndex -lt $script:FilteredCharacters.Count) { $script:FilteredCharacters[$cmbJoinChar.SelectedIndex].Id } else { "raz" }
            Gamemode      = "coop"
            StartLevel    = ""
            SkipIntro     = $chkSkipIntro.Checked
            KeepCutscenes = $false
            RelayHost     = $pRelay.Host
            RelayPort     = $pRelay.Port
            RoomCode      = $manualRoom
            Password      = $manualPw
        }
        return
    }
    if ($lstOnline.SelectedIndex -lt 0 -or $lstOnline.SelectedIndex -ge $script:FilteredOnlineResults.Count) {
        [System.Windows.Forms.MessageBox]::Show("Select a public server from the list or enter a Private Room Code above.", "PsyCoopDX", "OK", "Information") | Out-Null
        return
    }
    $sel = $script:FilteredOnlineResults[$lstOnline.SelectedIndex]
    $onlinePw = $txtOnlinePass.Text.Trim()
    if ($sel.HasPassword -and -not $onlinePw) {
        $prompted = Show-PasswordPromptDialog $sel.ServerName
        if (-not $prompted) { return }
        $onlinePw = $prompted
    }
    Launch-PsyCoop @{
        GameDir       = $txtDir.Text
        Mode          = "client"
        HostIp        = $sel.Ip
        Port          = $sel.Port
        PlayerName    = $txtJoinName.Text
        Character     = if ($cmbJoinChar.SelectedIndex -ge 0 -and $cmbJoinChar.SelectedIndex -lt $script:FilteredCharacters.Count) { $script:FilteredCharacters[$cmbJoinChar.SelectedIndex].Id } else { "raz" }
        Gamemode      = "coop"
        StartLevel    = ""
        SkipIntro     = $chkSkipIntro.Checked
        KeepCutscenes = $false
        RelayHost     = $sel.RelayHost
        RelayPort     = $sel.RelayPort
        RoomCode      = $sel.RoomCode
        Password      = $onlinePw
    }
})
$tabOnline.Controls.Add($btnJoinOnline)

# Footer Controls (Open Logs, Check Updates, Uninstall Mod)
$btnLogs = New-Object System.Windows.Forms.Button
$btnLogs.Text = "Open Game / Logs Folder"
$btnLogs.Location = New-Object System.Drawing.Point(20, 680)
$btnLogs.Size = New-Object System.Drawing.Size(175, 30)
$btnLogs.BackColor = $bgCard; $btnLogs.ForeColor = $fgText
Style-FlatButton $btnLogs $false
$btnLogs.Add_Click({
    $d = $txtDir.Text.Trim()
    $dir = if ($d -and (Test-Path -LiteralPath $d)) { $d } else { $ScriptDir }
    Start-Process explorer.exe -ArgumentList "`"$dir`""
})
$form.Controls.Add($btnLogs)

$btnUpdate = New-Object System.Windows.Forms.Button
$btnUpdate.Text = "Check for Updates"
$btnUpdate.Location = New-Object System.Drawing.Point(205, 680)
$btnUpdate.Size = New-Object System.Drawing.Size(155, 30)
$btnUpdate.BackColor = $bgCard; $btnUpdate.ForeColor = $fgText
Style-FlatButton $btnUpdate $false
$btnUpdate.Add_Click({
    try {
        [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
        $rel = Invoke-RestMethod -Uri "https://api.github.com/repos/coreydwillis/psycoopdx/releases/latest" -Headers @{ "User-Agent" = "PsyCoopDX-WinLauncher/$AppVersion" } -TimeoutSec 8
        $tag = "$($rel.tag_name)".Trim() -replace '^[vV]', ''
        $url = "$($rel.html_url)"
        $isNewer = $false
        if ($tag -match '^(\d+)\.(\d+)\.(\d+)' -and $AppVersion -match '^(\d+)\.(\d+)\.(\d+)') {
            $vLatest = New-Object System.Version($tag.Split('-')[0])
            $vCur = New-Object System.Version($AppVersion.Split('-')[0])
            $isNewer = ($vLatest -gt $vCur)
        }
        if ($isNewer) {
            $res = [System.Windows.Forms.MessageBox]::Show(
                "PsyCoopDX v$tag is available (current: v$AppVersion). Open GitHub releases page?",
                "Update Available", "YesNo", "Information")
            if ($res -eq "Yes" -and $url.StartsWith("https://github.com/coreydwillis/psycoopdx/releases/") -and $url -notmatch '[\x00-\x1F\x7F\s]') {
                Start-Process $url
            }
        } else {
            [System.Windows.Forms.MessageBox]::Show("You are up to date (v$AppVersion).", "PsyCoopDX", "OK", "Information") | Out-Null
        }
    } catch {
        [System.Windows.Forms.MessageBox]::Show("Update check failed: $($_.Exception.Message)", "PsyCoopDX", "OK", "Warning") | Out-Null
    }
})
$form.Controls.Add($btnUpdate)

$btnRemove = New-Object System.Windows.Forms.Button
$btnRemove.Text = "Remove Mod from Game"
$btnRemove.Location = New-Object System.Drawing.Point(370, 680)
$btnRemove.Size = New-Object System.Drawing.Size(194, 30)
$btnRemove.BackColor = $bgCard; $btnRemove.ForeColor = $fgText
Style-FlatButton $btnRemove $false
$btnRemove.Add_Click({
    $d = $txtDir.Text.Trim()
    if (-not $d) {
        [System.Windows.Forms.MessageBox]::Show("Please select your Psychonauts folder first.", "PsyCoopDX", "OK", "Information") | Out-Null
        return
    }
    $dll = Join-Path $d "dinput8.dll"
    if (Test-Path -LiteralPath $dll) {
        try {
            Remove-Item -LiteralPath $dll -Force -ErrorAction Stop
            [System.Windows.Forms.MessageBox]::Show("Removed dinput8.dll from $d. Psychonauts is back to stock singleplayer.", "PsyCoopDX", "OK", "Information") | Out-Null
        } catch {
            [System.Windows.Forms.MessageBox]::Show("Could not remove dinput8.dll (close Psychonauts first if it is running): $($_.Exception.Message)", "PsyCoopDX", "OK", "Warning") | Out-Null
        }
    } else {
        [System.Windows.Forms.MessageBox]::Show("dinput8.dll is not currently installed in $d.", "PsyCoopDX", "OK", "Information") | Out-Null
    }
})
$form.Controls.Add($btnRemove)

$lblHotkeys = New-Object System.Windows.Forms.Label
$lblHotkeys.Text = "In-Game: F2 Menu | F3 Chat | B Emotes | F5 Ping | F6 Char | F7 Warp | TAB Roster | F11 Mode | F12 Leave"
$lblHotkeys.Font = New-Object System.Drawing.Font("Segoe UI", 8.0)
$lblHotkeys.ForeColor = $fgMuted
$lblHotkeys.Location = New-Object System.Drawing.Point(20, 718)
$lblHotkeys.Size = New-Object System.Drawing.Size(552, 22)
$form.Controls.Add($lblHotkeys)

Style-FlatButton $btnHostLaunch $true
Style-FlatButton $btnJoinLaunch $true
Style-FlatButton $btnJoinOnline $true
foreach ($b in @($btnRandChar, $btnCopyInvite, $btnScan, $btnGenRoom, $btnTestHostRelay, $btnTestOnlineRelay, $btnRefreshOnline)) {
    if ($b) { Style-FlatButton $b $false }
}

if ($JoinInvite -and $JoinInvite.Trim()) {
    $invClean = $JoinInvite.Trim()
    if ($invClean -eq "--join" -and $args.Count -gt 0) { $invClean = "$($args[0])".Trim() }
    $invClean = Sanitize-IniValue $invClean 160
    if ($invClean) {
        $bundledStart = Parse-OnlineInvite $invClean
        if ($bundledStart) {
            $spec = "$($bundledStart.Host):$($bundledStart.Port)"
            $txtHostRelay.Text = $spec
            $txtOnlineRelay.Text = $spec
            Save-RecentRelay $spec
            if ($script:RefreshRecentRelaysUi) { & $script:RefreshRecentRelaysUi }
        }
        $tabs.SelectedTab = $tabJoin
        $txtJoinTarget.Text = $invClean
    }
}

[void]$form.ShowDialog()
