#Requires -Version 5.1
<#
.SYNOPSIS
    PsyCoopDX Native Windows GUI Launcher (Zero Dependencies)
    Host & Join cross-platform Psychonauts co-op sessions with Linux, macOS, and Windows.
#>

Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
[System.Windows.Forms.Application]::EnableVisualStyles()

$AppVersion = "0.9.35"
$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$DiscoveryPort = 27778

$Characters = @(
    @{ Id = "raz";          Name = "Razputin Aquato (All Levels)" },
    @{ Id = "lili";         Name = "Lili Zanotto (All Levels)" },
    @{ Id = "dogen";        Name = "Dogen Boole (All Levels)" },
    @{ Id = "sasha";        Name = "Sasha Nein (All Levels)" },
    @{ Id = "milla";        Name = "Milla Vodello (All Levels)" },
    @{ Id = "ford";         Name = "Ford Cruller (All Levels)" },
    @{ Id = "oleander";     Name = "Coach Oleander (All Levels)" },
    @{ Id = "boyd";         Name = "Boyd Cooper (All Levels)" },
    @{ Id = "straitjacket"; Name = "Straitjacket Raz (All Levels)" },
    @{ Id = "bobby";        Name = "Bobby Zilch (All Levels)" },
    @{ Id = "censor";       Name = "Censor (All Levels)" }
)

$Worlds = @(
    @{ Code = "CAMA"; Name = "Whispering Rock Campgrounds (CAMA)" },
    @{ Code = "CAGP"; Name = "Campgrounds Main / GPC (CAGP)" },
    @{ Code = "CAKC"; Name = "Kids' Cabins (CAKC)" },
    @{ Code = "CABH"; Name = "Bunkhouse / Reception (CABH)" },
    @{ Code = "MMI1"; Name = "The Milkman Conspiracy (MMI1)" },
    @{ Code = "BVES"; Name = "Black Velvetopia (BVES)" },
    @{ Code = "THMS"; Name = "Gloria's Theater (THMS)" },
    @{ Code = "WWMA"; Name = "Waterloo World (WWMA)" },
    @{ Code = "LOMA"; Name = "Lungfishopolis (LOMA)" },
    @{ Code = "ASGR"; Name = "Thorney Towers Asylum (ASGR)" },
    @{ Code = "MCTC"; Name = "Meat Circus (MCTC)" }
)

$Modes = @(
    @{ Id = "coop";             Name = "Co-op Campaign (Shared World & Progression)";       Summary = "CO-OP: Shared PSI powers, collectibles, breakables, F4 Psychic Rally (+2 health), and team Discovery Feed." },
    @{ Id = "hide_and_seek";    Name = "Hide & Seek (Seeker Freeze, Tags & Scores)";        Summary = "HIDE & SEEK: 20s Seeker freeze countdown, hidden radar opponents, +100/tag, +250 hider survival win." },
    @{ Id = "tag";              Name = "Psychic Tag (Timed Hot-Potato & Survival Points)";  Summary = "PSYCHIC TAG: 120s chase with 3s shield, +10 pts/2s survival, +25 pts to transfer IT." },
    @{ Id = "figment_hunt";     Name = "Figment Hunt (Collectible Race to 200 Pts)";        Summary = "FIGMENT HUNT: First to 200 pts wins (Figments +10, First Find +15, Cards/Vaults/Baggage +25)." },
    @{ Id = "king_of_the_mind"; Name = "King of the Mind (Hold Rotating Psychic Beacon)";   Summary = "KING OF THE MIND: Hold rotating golden 3D beacon (+10/s solo, +5/s contested). First to 150 pts wins." },
    @{ Id = "mental_race";      Name = "Mental Race (5-Checkpoint Circuit Race)";           Summary = "MENTAL RACE: Follow personal cyan 3D & radar beacons through 5 checkpoints (+25 each, +100 finish)." },
    @{ Id = "infection";        Name = "Censor Infection (Survive the Growing Censor Swarm)"; Summary = "CENSOR INFECTION: Alpha Censor morphs & hunts Survivors (+15/3s). Survive 90s (+250) or infect all." }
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

function Apply-InheritedProfileFixes([string]$gameDir, $plCfg) {
    if (-not $plCfg -or -not $plCfg.fixes) { return }
    $f = $plCfg.fixes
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
    $clean = ($code.Trim().ToUpper() -replace '^PSY-', '' -replace '-', '')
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
                        $found[$key] = @{
                            Ip = $chosenIp
                            Port = $parsedPort
                            Players = "$($parts[2])/$($parts[3])"
                            Mode = $parts[4]
                            Level = $parts[5]
                            Host = $parts[6]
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

function Query-RelayLobbies([string]$relaySpec) {
    $spec = $relaySpec.Trim()
    if (-not $spec) { return @() }
    $rHost = $spec; $rPort = 27779
    if ($spec -match '^([^:]+):(\d+)$') {
        $rHost = $Matches[1].Trim()
        $rPort = [int]$Matches[2]
    }
    $found = @{}
    $udp = $null
    try {
        $udp = New-Object System.Net.Sockets.UdpClient
        $udp.Client.ReceiveTimeout = 350
        $req = [System.Text.Encoding]::UTF8.GetBytes("PSYRELAY1|LIST")
        [void]$udp.Send($req, $req.Length, $rHost, $rPort)
        $sw = [System.Diagnostics.Stopwatch]::StartNew()
        while ($sw.ElapsedMilliseconds -lt 1200) {
            try {
                $ep = New-Object System.Net.IPEndPoint([System.Net.IPAddress]::Any, 0)
                $bytes = $udp.Receive([ref]$ep)
                $line = [System.Text.Encoding]::UTF8.GetString($bytes).Trim()
                $parts = $line.Split('|')
                if ($parts.Length -ge 10 -and $parts[0] -eq "PSYRELAY1" -and $parts[1] -eq "LOBBY") {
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
    } catch {} finally {
        if ($udp) { $udp.Close() }
    }
    return ,@($found.Values)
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
    $portVal = [Math]::Max(1, [Math]::Min(65535, [int]$opts.Port))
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
    )
    $utf8NoBom = New-Object System.Text.UTF8Encoding($false)
    [System.IO.File]::WriteAllText($iniPath, ($iniLines -join "`r`n") + "`r`n", $utf8NoBom)

    $psi = New-Object System.Diagnostics.ProcessStartInfo
    $psi.FileName = Join-Path $gameDir "Psychonauts.exe"
    $psi.WorkingDirectory = $gameDir
    $psi.UseShellExecute = $false
    # Inherit Psychonauts Launcher modernization fixes & extra args if installed on this PC
    $plCfg = Get-PsychonautsLauncherConfig
    if ($plCfg) {
        Apply-InheritedProfileFixes $gameDir $plCfg
        if ($plCfg.extra_args) { $psi.Arguments = "$($plCfg.extra_args)".Trim() }
        if ($plCfg.fixes) {
            $uninv = ($null -eq $plCfg.fixes.uninvert_camera -or $plCfg.fixes.uninvert_camera)
            $psi.EnvironmentVariables["PSYCOOP_UNINVERT_CAMERA"] = if ($uninv) { "1" } else { "0" }
            $psi.EnvironmentVariables["PSYCOOP_DISABLE_SMART_CAMERA"] = if ($plCfg.fixes.disable_smart_camera) { "1" } else { "0" }
            $layers = New-Object 'System.Collections.Generic.List[string]'
            $existingLayer = $psi.EnvironmentVariables["__COMPAT_LAYER"]
            if ($existingLayer) { foreach ($tok in ($existingLayer -split '\s+')) { if ($tok) { [void]$layers.Add($tok) } } }
            if (($null -eq $plCfg.fixes.windows_high_dpi_fix -or $plCfg.fixes.windows_high_dpi_fix) -and -not $layers.Contains("HIGHDPIAWARE")) {
                [void]$layers.Add("HIGHDPIAWARE")
            }
            if ($plCfg.fixes.windows_compat_mode -and -not $layers.Contains("WINXPSP3")) {
                [void]$layers.Add("WINXPSP3")
            }
            if ($layers.Count -gt 0) { $psi.EnvironmentVariables["__COMPAT_LAYER"] = ($layers -join " ") }
        }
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
$accent   = [System.Drawing.Color]::FromArgb(53, 132, 228)
$fgText   = [System.Drawing.Color]::FromArgb(240, 242, 248)
$fgMuted  = [System.Drawing.Color]::FromArgb(165, 170, 185)

$form = New-Object System.Windows.Forms.Form
$form.Text = "PsyCoopDX v$AppVersion - Psychonauts Multiplayer"
$form.Size = New-Object System.Drawing.Size(600, 714)
$form.StartPosition = "CenterScreen"
$form.BackColor = $bgMain
$form.ForeColor = $fgText
$form.Font = New-Object System.Drawing.Font("Segoe UI", 9.5)
$form.FormBorderStyle = "FixedDialog"
$form.MaximizeBox = $false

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

$txtDir = New-Object System.Windows.Forms.TextBox
$txtDir.Location = New-Object System.Drawing.Point(22, 102)
$txtDir.Size = New-Object System.Drawing.Size(445, 26)
$txtDir.BackColor = $bgInput
$txtDir.ForeColor = $fgText
$txtDir.BorderStyle = "FixedSingle"
$txtDir.Text = Find-PsychonautsDir
$form.Controls.Add($txtDir)

$btnBrowse = New-Object System.Windows.Forms.Button
$btnBrowse.Text = "Browse..."
$btnBrowse.Location = New-Object System.Drawing.Point(475, 101)
$btnBrowse.Size = New-Object System.Drawing.Size(88, 28)
$btnBrowse.BackColor = $bgCard
$btnBrowse.ForeColor = $fgText
$btnBrowse.FlatStyle = "Flat"
$btnBrowse.Add_Click({
    $dlg = New-Object System.Windows.Forms.FolderBrowserDialog
    $dlg.Description = "Select your Psychonauts install folder (containing Psychonauts.exe)"
    if ($dlg.ShowDialog() -eq "OK") { $txtDir.Text = $dlg.SelectedPath }
})
$form.Controls.Add($btnBrowse)

# Tabs
$tabs = New-Object System.Windows.Forms.TabControl
$tabs.Location = New-Object System.Drawing.Point(20, 142)
$tabs.Size = New-Object System.Drawing.Size(544, 455)
$form.Controls.Add($tabs)

$tabHost = New-Object System.Windows.Forms.TabPage
$tabHost.Text = "  Host Game  "
$tabHost.BackColor = $bgCard
$tabHost.ForeColor = $fgText
$tabs.TabPages.Add($tabHost)

$tabJoin = New-Object System.Windows.Forms.TabPage
$tabJoin.Text = "  Join LAN / IP  "
$tabJoin.BackColor = $bgCard
$tabJoin.ForeColor = $fgText
$tabs.TabPages.Add($tabJoin)

$tabOnline = New-Object System.Windows.Forms.TabPage
$tabOnline.Text = "  Online Browser  "
$tabOnline.BackColor = $bgCard
$tabOnline.ForeColor = $fgText
$tabs.TabPages.Add($tabOnline)

# --- HOST TAB ---
$lanIp = Get-LocalLanIp
$lblInvite = New-Object System.Windows.Forms.Label
$lblInvite.Text = "Shareable Invite Code:  $(Encode-InviteCode $lanIp 27777)   (LAN: ${lanIp}:27777)"
$lblInvite.ForeColor = [System.Drawing.Color]::FromArgb(130, 195, 255)
$lblInvite.Location = New-Object System.Drawing.Point(16, 16)
$lblInvite.Size = New-Object System.Drawing.Size(400, 22)
$tabHost.Controls.Add($lblInvite)

$btnCopyInvite = New-Object System.Windows.Forms.Button
$btnCopyInvite.Text = "Copy Code"
$btnCopyInvite.Location = New-Object System.Drawing.Point(424, 12)
$btnCopyInvite.Size = New-Object System.Drawing.Size(96, 26)
$btnCopyInvite.BackColor = $bgInput
$btnCopyInvite.ForeColor = $fgText
$btnCopyInvite.FlatStyle = "Flat"
$tabHost.Controls.Add($btnCopyInvite)

function Add-FieldLabel($parent, [string]$text, [int]$x, [int]$y) {
    $l = New-Object System.Windows.Forms.Label
    $l.Text = $text
    $l.Location = New-Object System.Drawing.Point($x, $y)
    $l.AutoSize = $true
    $parent.Controls.Add($l)
    return $l
}

Add-FieldLabel $tabHost "Player Name:" 16 54 | Out-Null
$txtHostName = New-Object System.Windows.Forms.TextBox
$txtHostName.Text = "Raz"
$txtHostName.Location = New-Object System.Drawing.Point(150, 51)
$txtHostName.Size = New-Object System.Drawing.Size(170, 25)
$txtHostName.BackColor = $bgInput; $txtHostName.ForeColor = $fgText; $txtHostName.BorderStyle = "FixedSingle"
$tabHost.Controls.Add($txtHostName)

Add-FieldLabel $tabHost "UDP Port:" 336 54 | Out-Null
$txtHostPort = New-Object System.Windows.Forms.TextBox
$txtHostPort.Text = "27777"
$txtHostPort.Location = New-Object System.Drawing.Point(412, 51)
$txtHostPort.Size = New-Object System.Drawing.Size(108, 25)
$txtHostPort.BackColor = $bgInput; $txtHostPort.ForeColor = $fgText; $txtHostPort.BorderStyle = "FixedSingle"
$txtHostPort.Add_TextChanged({
    $hp = 27777
    if ([int]::TryParse($txtHostPort.Text.Trim(), [ref]$hp) -and $hp -ge 1 -and $hp -le 65535) {
        $lblInvite.Text = "Shareable Invite Code:  $(Encode-InviteCode $lanIp $hp)   (LAN: ${lanIp}:$hp)"
    }
})
$tabHost.Controls.Add($txtHostPort)

$btnCopyInvite.Add_Click({
    $p = 27777; [void][int]::TryParse($txtHostPort.Text, [ref]$p)
    $code = Encode-InviteCode $lanIp $p
    [System.Windows.Forms.Clipboard]::SetText($code)
    $lblInvite.Text = "Copied Invite Code:  $code   (LAN: ${lanIp}:${p})"
})

Add-FieldLabel $tabHost "Playable Character:" 16 92 | Out-Null
$cmbHostChar = New-Object System.Windows.Forms.ComboBox
$cmbHostChar.DropDownStyle = "DropDownList"
$cmbHostChar.Location = New-Object System.Drawing.Point(150, 89)
$cmbHostChar.Size = New-Object System.Drawing.Size(370, 25)
$cmbHostChar.BackColor = $bgInput; $cmbHostChar.ForeColor = $fgText
foreach ($c in $Characters) { [void]$cmbHostChar.Items.Add($c.Name) }
$cmbHostChar.SelectedIndex = 0
$tabHost.Controls.Add($cmbHostChar)

Add-FieldLabel $tabHost "Gamemode:" 16 130 | Out-Null
$cmbHostMode = New-Object System.Windows.Forms.ComboBox
$cmbHostMode.DropDownStyle = "DropDownList"
$cmbHostMode.Location = New-Object System.Drawing.Point(150, 127)
$cmbHostMode.Size = New-Object System.Drawing.Size(370, 25)
$cmbHostMode.BackColor = $bgInput; $cmbHostMode.ForeColor = $fgText
foreach ($m in $Modes) { [void]$cmbHostMode.Items.Add($m.Name) }
$cmbHostMode.SelectedIndex = 0
$tabHost.Controls.Add($cmbHostMode)

Add-FieldLabel $tabHost "Starting World:" 16 168 | Out-Null
$cmbHostWorld = New-Object System.Windows.Forms.ComboBox
$cmbHostWorld.DropDownStyle = "DropDownList"
$cmbHostWorld.Location = New-Object System.Drawing.Point(150, 165)
$cmbHostWorld.Size = New-Object System.Drawing.Size(370, 25)
$cmbHostWorld.BackColor = $bgInput; $cmbHostWorld.ForeColor = $fgText
foreach ($w in $Worlds) { [void]$cmbHostWorld.Items.Add($w.Name) }
$cmbHostWorld.SelectedIndex = 0
$tabHost.Controls.Add($cmbHostWorld)

$chkSkipIntro = New-Object System.Windows.Forms.CheckBox
$chkSkipIntro.Text = "Start Directly in World (skip opening logos & title menus)"
$chkSkipIntro.Checked = $true
$chkSkipIntro.Location = New-Object System.Drawing.Point(16, 208)
$chkSkipIntro.AutoSize = $true
$tabHost.Controls.Add($chkSkipIntro)

$chkKeepCutscenes = New-Object System.Windows.Forms.CheckBox
$chkKeepCutscenes.Text = "Story Co-op (keep story cutscenes; leave unchecked for Open-World)"
$chkKeepCutscenes.Checked = $false
$chkKeepCutscenes.Location = New-Object System.Drawing.Point(16, 232)
$chkKeepCutscenes.AutoSize = $true
$tabHost.Controls.Add($chkKeepCutscenes)

Add-FieldLabel $tabHost "Server Name (Opt):" 16 264 | Out-Null
$txtServerName = New-Object System.Windows.Forms.TextBox
$txtServerName.Text = ""
$txtServerName.Location = New-Object System.Drawing.Point(150, 261)
$txtServerName.Size = New-Object System.Drawing.Size(170, 25)
$txtServerName.BackColor = $bgInput; $txtServerName.ForeColor = $fgText; $txtServerName.BorderStyle = "FixedSingle"
$tabHost.Controls.Add($txtServerName)

Add-FieldLabel $tabHost "Password:" 332 264 | Out-Null
$txtHostPass = New-Object System.Windows.Forms.TextBox
$txtHostPass.UseSystemPasswordChar = $true
$txtHostPass.Location = New-Object System.Drawing.Point(404, 261)
$txtHostPass.Size = New-Object System.Drawing.Size(116, 25)
$txtHostPass.BackColor = $bgInput; $txtHostPass.ForeColor = $fgText; $txtHostPass.BorderStyle = "FixedSingle"
$tabHost.Controls.Add($txtHostPass)

Add-FieldLabel $tabHost "PsyNet Relay (Opt):" 16 298 | Out-Null
$txtHostRelay = New-Object System.Windows.Forms.TextBox
$txtHostRelay.Text = ""
$txtHostRelay.Location = New-Object System.Drawing.Point(150, 295)
$txtHostRelay.Size = New-Object System.Drawing.Size(170, 25)
$txtHostRelay.BackColor = $bgInput; $txtHostRelay.ForeColor = $fgText; $txtHostRelay.BorderStyle = "FixedSingle"
$tabHost.Controls.Add($txtHostRelay)

Add-FieldLabel $tabHost "Room Code:" 326 298 | Out-Null
$txtHostRoom = New-Object System.Windows.Forms.TextBox
$txtHostRoom.Text = ""
$txtHostRoom.Location = New-Object System.Drawing.Point(404, 295)
$txtHostRoom.Size = New-Object System.Drawing.Size(116, 25)
$txtHostRoom.BackColor = $bgInput; $txtHostRoom.ForeColor = $fgText; $txtHostRoom.BorderStyle = "FixedSingle"
$tabHost.Controls.Add($txtHostRoom)

$chkPublicListing = New-Object System.Windows.Forms.CheckBox
$chkPublicListing.Text = "List Publicly in Online Server Browser (uncheck for unlisted Room Code)"
$chkPublicListing.Checked = $true
$chkPublicListing.Location = New-Object System.Drawing.Point(16, 330)
$chkPublicListing.AutoSize = $true
$tabHost.Controls.Add($chkPublicListing)

$btnHostLaunch = New-Object System.Windows.Forms.Button
$btnHostLaunch.Text = "Host && Launch Psychonauts"
$btnHostLaunch.Location = New-Object System.Drawing.Point(16, 366)
$btnHostLaunch.Size = New-Object System.Drawing.Size(504, 42)
$btnHostLaunch.BackColor = $accent
$btnHostLaunch.ForeColor = [System.Drawing.Color]::White
$btnHostLaunch.Font = New-Object System.Drawing.Font("Segoe UI", 11, [System.Drawing.FontStyle]::Bold)
$btnHostLaunch.FlatStyle = "Flat"
$btnHostLaunch.Add_Click({
    $p = 27777; [void][int]::TryParse($txtHostPort.Text, [ref]$p)
    $rHost = ""; $rPort = 27779
    $rawRelay = $txtHostRelay.Text.Trim()
    if ($rawRelay) {
        if ($rawRelay -match '^([^:]+):(\d+)$') { $rHost = $Matches[1].Trim(); $rPort = [int]$Matches[2] }
        else { $rHost = $rawRelay }
    }
    $rCode = $txtHostRoom.Text.Trim()
    if ($rHost -and -not $rCode) { $rCode = "PSY-$p" }
    Launch-PsyCoop @{
        GameDir       = $txtDir.Text
        Mode          = "host"
        HostIp        = "127.0.0.1"
        Port          = $p
        PlayerName    = $txtHostName.Text
        Character     = $Characters[$cmbHostChar.SelectedIndex].Id
        Gamemode      = $Modes[$cmbHostMode.SelectedIndex].Id
        StartLevel    = $Worlds[$cmbHostWorld.SelectedIndex].Code
        SkipIntro     = $chkSkipIntro.Checked
        KeepCutscenes = $chkKeepCutscenes.Checked
        RelayHost     = $rHost
        RelayPort     = $rPort
        RoomCode      = $rCode
        ServerName    = $txtServerName.Text
        Password      = $txtHostPass.Text
        PublicListing = $chkPublicListing.Checked
    }
})
$tabHost.Controls.Add($btnHostLaunch)

$pnlModePreview = New-Object System.Windows.Forms.Panel
$pnlModePreview.Location = New-Object System.Drawing.Point(16, 416)
$pnlModePreview.Size = New-Object System.Drawing.Size(504, 52)
$pnlModePreview.BackColor = $bgInput
$pnlModePreview.BorderStyle = "FixedSingle"
$lblModePreview = New-Object System.Windows.Forms.Label
$lblModePreview.Location = New-Object System.Drawing.Point(10, 6)
$lblModePreview.Size = New-Object System.Drawing.Size(484, 40)
$lblModePreview.ForeColor = [System.Drawing.Color]::FromArgb(200, 224, 255)
$lblModePreview.Font = New-Object System.Drawing.Font("Segoe UI", 8.5)
$lblModePreview.Text = $Modes[0].Summary + "  [F10 Start | F11 Switch Live]"
$pnlModePreview.Controls.Add($lblModePreview)
$tabHost.Controls.Add($pnlModePreview)
$cmbHostMode.Add_SelectedIndexChanged({
    if ($cmbHostMode.SelectedIndex -ge 0 -and $cmbHostMode.SelectedIndex -lt $Modes.Count) {
        $lblModePreview.Text = $Modes[$cmbHostMode.SelectedIndex].Summary + "  [F10 Start | F11 Switch Live]"
    }
})

# --- JOIN TAB ---
Add-FieldLabel $tabJoin "Invite Code or Host IP:" 16 18 | Out-Null
$txtJoinTarget = New-Object System.Windows.Forms.TextBox
$txtJoinTarget.Text = "127.0.0.1"
$txtJoinTarget.Location = New-Object System.Drawing.Point(170, 15)
$txtJoinTarget.Size = New-Object System.Drawing.Size(220, 25)
$txtJoinTarget.BackColor = $bgInput; $txtJoinTarget.ForeColor = $fgText; $txtJoinTarget.BorderStyle = "FixedSingle"
$tabJoin.Controls.Add($txtJoinTarget)

Add-FieldLabel $tabJoin "Port:" 400 18 | Out-Null
$txtJoinPort = New-Object System.Windows.Forms.TextBox
$txtJoinPort.Text = "27777"
$txtJoinPort.Location = New-Object System.Drawing.Point(440, 15)
$txtJoinPort.Size = New-Object System.Drawing.Size(80, 25)
$txtJoinPort.BackColor = $bgInput; $txtJoinPort.ForeColor = $fgText; $txtJoinPort.BorderStyle = "FixedSingle"
$tabJoin.Controls.Add($txtJoinPort)

Add-FieldLabel $tabJoin "Player Name:" 16 54 | Out-Null
$txtJoinName = New-Object System.Windows.Forms.TextBox
$txtJoinName.Text = "Lili"
$txtJoinName.Location = New-Object System.Drawing.Point(170, 51)
$txtJoinName.Size = New-Object System.Drawing.Size(150, 25)
$txtJoinName.BackColor = $bgInput; $txtJoinName.ForeColor = $fgText; $txtJoinName.BorderStyle = "FixedSingle"
$tabJoin.Controls.Add($txtJoinName)

Add-FieldLabel $tabJoin "Password:" 332 54 | Out-Null
$txtJoinPass = New-Object System.Windows.Forms.TextBox
$txtJoinPass.UseSystemPasswordChar = $true
$txtJoinPass.Location = New-Object System.Drawing.Point(404, 51)
$txtJoinPass.Size = New-Object System.Drawing.Size(116, 25)
$txtJoinPass.BackColor = $bgInput; $txtJoinPass.ForeColor = $fgText; $txtJoinPass.BorderStyle = "FixedSingle"
$tabJoin.Controls.Add($txtJoinPass)

Add-FieldLabel $tabJoin "Character:" 16 90 | Out-Null
$cmbJoinChar = New-Object System.Windows.Forms.ComboBox
$cmbJoinChar.DropDownStyle = "DropDownList"
$cmbJoinChar.Location = New-Object System.Drawing.Point(170, 87)
$cmbJoinChar.Size = New-Object System.Drawing.Size(350, 25)
$cmbJoinChar.BackColor = $bgInput; $cmbJoinChar.ForeColor = $fgText
foreach ($c in $Characters) { [void]$cmbJoinChar.Items.Add($c.Name) }
$cmbJoinChar.SelectedIndex = 1
$tabJoin.Controls.Add($cmbJoinChar)

Add-FieldLabel $tabJoin "Local Network Lobbies:" 16 128 | Out-Null
$btnScan = New-Object System.Windows.Forms.Button
$btnScan.Text = "Scan LAN"
$btnScan.Location = New-Object System.Drawing.Point(424, 123)
$btnScan.Size = New-Object System.Drawing.Size(96, 26)
$btnScan.BackColor = $bgInput; $btnScan.ForeColor = $fgText; $btnScan.FlatStyle = "Flat"
$tabJoin.Controls.Add($btnScan)

$lstLan = New-Object System.Windows.Forms.ListBox
$lstLan.Location = New-Object System.Drawing.Point(16, 156)
$lstLan.Size = New-Object System.Drawing.Size(504, 118)
$lstLan.BackColor = $bgInput; $lstLan.ForeColor = $fgText; $lstLan.BorderStyle = "FixedSingle"
$tabJoin.Controls.Add($lstLan)

$script:LanResults = @()
$btnScan.Add_Click({
    $btnScan.Enabled = $false
    $btnScan.Text = "Scanning..."
    $form.Refresh()
    $lstLan.Items.Clear()
    $script:LanResults = @(Scan-LanLobbies 1800)
    if ($script:LanResults.Count -eq 0) {
        [void]$lstLan.Items.Add("No LAN lobbies found. Click Scan LAN again or enter Host IP / Invite Code above.")
    } else {
        foreach ($l in $script:LanResults) {
            [void]$lstLan.Items.Add("$($l.Host)  -  $($l.Ip):$($l.Port)  ($($l.Players), $($l.Mode), $($l.Level))")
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
$btnJoinLaunch.Location = New-Object System.Drawing.Point(16, 366)
$btnJoinLaunch.Size = New-Object System.Drawing.Size(504, 42)
$btnJoinLaunch.BackColor = $accent
$btnJoinLaunch.ForeColor = [System.Drawing.Color]::White
$btnJoinLaunch.Font = New-Object System.Drawing.Font("Segoe UI", 11, [System.Drawing.FontStyle]::Bold)
$btnJoinLaunch.FlatStyle = "Flat"
$btnJoinLaunch.Add_Click({
    $target = $txtJoinTarget.Text.Trim()
    $p = 27777; [void][int]::TryParse($txtJoinPort.Text, [ref]$p)
    if ($target.ToUpper().StartsWith("PSY-")) {
        $decoded = Decode-InviteCode $target
        if (-not $decoded) {
            [System.Windows.Forms.MessageBox]::Show("Invalid invite code format. Expected PSY-XXXX-XXXX-XXXX.", "PsyCoopDX", "OK", "Warning") | Out-Null
            return
        }
        $target = $decoded.Ip
        $p = $decoded.Port
    } elseif ($target -match '^([^:]+):(\d+)$') {
        $parsedP = 0
        if ([int]::TryParse($Matches[2], [ref]$parsedP) -and $parsedP -ge 1 -and $parsedP -le 65535) {
            $target = $Matches[1].Trim()
            $p = $parsedP
        }
    }
    if (-not $target) {
        [System.Windows.Forms.MessageBox]::Show("Enter a Host IP, IP:Port, or Shareable Invite Code to join.", "PsyCoopDX", "OK", "Warning") | Out-Null
        return
    }
    Launch-PsyCoop @{
        GameDir       = $txtDir.Text
        Mode          = "client"
        HostIp        = $target
        Port          = $p
        PlayerName    = $txtJoinName.Text
        Character     = $Characters[$cmbJoinChar.SelectedIndex].Id
        Gamemode      = "coop"
        StartLevel    = ""
        SkipIntro     = $chkSkipIntro.Checked
        KeepCutscenes = $chkKeepCutscenes.Checked
        Password      = $txtJoinPass.Text
    }
})
$tabJoin.Controls.Add($btnJoinLaunch)

# --- ONLINE SERVER BROWSER TAB ---
Add-FieldLabel $tabOnline "PsyNet Relay Server:" 16 18 | Out-Null
$txtOnlineRelay = New-Object System.Windows.Forms.TextBox
$txtOnlineRelay.Text = ""
$txtOnlineRelay.Location = New-Object System.Drawing.Point(155, 15)
$txtOnlineRelay.Size = New-Object System.Drawing.Size(260, 25)
$txtOnlineRelay.BackColor = $bgInput; $txtOnlineRelay.ForeColor = $fgText; $txtOnlineRelay.BorderStyle = "FixedSingle"
$tabOnline.Controls.Add($txtOnlineRelay)

$btnRefreshOnline = New-Object System.Windows.Forms.Button
$btnRefreshOnline.Text = "Refresh"
$btnRefreshOnline.Location = New-Object System.Drawing.Point(424, 14)
$btnRefreshOnline.Size = New-Object System.Drawing.Size(96, 26)
$btnRefreshOnline.BackColor = $bgInput; $btnRefreshOnline.ForeColor = $fgText; $btnRefreshOnline.FlatStyle = "Flat"
$tabOnline.Controls.Add($btnRefreshOnline)

$lstOnline = New-Object System.Windows.Forms.ListBox
$lstOnline.Location = New-Object System.Drawing.Point(16, 52)
$lstOnline.Size = New-Object System.Drawing.Size(504, 255)
$lstOnline.BackColor = $bgInput; $lstOnline.ForeColor = $fgText; $lstOnline.BorderStyle = "FixedSingle"
[void]$lstOnline.Items.Add("Enter a psycoop_relay server (host:27779) above and click Refresh.")
$tabOnline.Controls.Add($lstOnline)

Add-FieldLabel $tabOnline "Password (if locked):" 16 322 | Out-Null
$txtOnlinePass = New-Object System.Windows.Forms.TextBox
$txtOnlinePass.UseSystemPasswordChar = $true
$txtOnlinePass.Location = New-Object System.Drawing.Point(155, 319)
$txtOnlinePass.Size = New-Object System.Drawing.Size(365, 25)
$txtOnlinePass.BackColor = $bgInput; $txtOnlinePass.ForeColor = $fgText; $txtOnlinePass.BorderStyle = "FixedSingle"
$tabOnline.Controls.Add($txtOnlinePass)

$script:OnlineResults = @()
$btnRefreshOnline.Add_Click({
    $btnRefreshOnline.Enabled = $false
    $btnRefreshOnline.Text = "Scanning..."
    $form.Refresh()
    $lstOnline.Items.Clear()
    $script:OnlineResults = @(Query-RelayLobbies $txtOnlineRelay.Text)
    if ($script:OnlineResults.Count -eq 0) {
        [void]$lstOnline.Items.Add("No public online servers found on $($txtOnlineRelay.Text.Trim()).")
    } else {
        foreach ($r in $script:OnlineResults) {
            $lockTag = if ($r.HasPassword) { "[LOCKED] " } else { "" }
            [void]$lstOnline.Items.Add("$lockTag$($r.ServerName) - Host: $($r.Host) ($($r.Players), $($r.Mode), $($r.Level)) [$($r.RoomCode)]")
        }
    }
    $btnRefreshOnline.Text = "Refresh"
    $btnRefreshOnline.Enabled = $true
})

$btnJoinOnline = New-Object System.Windows.Forms.Button
$btnJoinOnline.Text = "Join Selected Online Server"
$btnJoinOnline.Location = New-Object System.Drawing.Point(16, 366)
$btnJoinOnline.Size = New-Object System.Drawing.Size(504, 42)
$btnJoinOnline.BackColor = $accent
$btnJoinOnline.ForeColor = [System.Drawing.Color]::White
$btnJoinOnline.Font = New-Object System.Drawing.Font("Segoe UI", 11, [System.Drawing.FontStyle]::Bold)
$btnJoinOnline.FlatStyle = "Flat"
$btnJoinOnline.Add_Click({
    if ($lstOnline.SelectedIndex -lt 0 -or $lstOnline.SelectedIndex -ge $script:OnlineResults.Count) {
        [System.Windows.Forms.MessageBox]::Show("Select a public server from the list first.", "PsyCoopDX", "OK", "Information") | Out-Null
        return
    }
    $sel = $script:OnlineResults[$lstOnline.SelectedIndex]
    if ($sel.HasPassword -and -not $txtOnlinePass.Text.Trim()) {
        [System.Windows.Forms.MessageBox]::Show("This server is password-protected. Enter the password above and try again.", "Password Required", "OK", "Warning") | Out-Null
        return
    }
    Launch-PsyCoop @{
        GameDir       = $txtDir.Text
        Mode          = "client"
        HostIp        = $sel.Ip
        Port          = $sel.Port
        PlayerName    = $txtJoinName.Text
        Character     = $Characters[$cmbJoinChar.SelectedIndex].Id
        Gamemode      = "coop"
        StartLevel    = ""
        SkipIntro     = $chkSkipIntro.Checked
        KeepCutscenes = $chkKeepCutscenes.Checked
        RelayHost     = $sel.RelayHost
        RelayPort     = $sel.RelayPort
        RoomCode      = $sel.RoomCode
        Password      = $txtOnlinePass.Text.Trim()
    }
})
$tabOnline.Controls.Add($btnJoinOnline)

# Footer Controls (Open Logs, Check Updates, Uninstall Mod)
$btnLogs = New-Object System.Windows.Forms.Button
$btnLogs.Text = "Open Game / Logs Folder"
$btnLogs.Location = New-Object System.Drawing.Point(20, 608)
$btnLogs.Size = New-Object System.Drawing.Size(175, 30)
$btnLogs.BackColor = $bgCard; $btnLogs.ForeColor = $fgText; $btnLogs.FlatStyle = "Flat"
$btnLogs.Add_Click({
    $d = $txtDir.Text.Trim()
    $dir = if ($d -and (Test-Path -LiteralPath $d)) { $d } else { $ScriptDir }
    Start-Process explorer.exe -ArgumentList "`"$dir`""
})
$form.Controls.Add($btnLogs)

$btnUpdate = New-Object System.Windows.Forms.Button
$btnUpdate.Text = "Check for Updates"
$btnUpdate.Location = New-Object System.Drawing.Point(205, 608)
$btnUpdate.Size = New-Object System.Drawing.Size(155, 30)
$btnUpdate.BackColor = $bgCard; $btnUpdate.ForeColor = $fgText; $btnUpdate.FlatStyle = "Flat"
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
            if ($res -eq "Yes" -and $url.StartsWith("https://github.com/")) {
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
$btnRemove.Location = New-Object System.Drawing.Point(370, 608)
$btnRemove.Size = New-Object System.Drawing.Size(194, 30)
$btnRemove.BackColor = $bgCard; $btnRemove.ForeColor = $fgText; $btnRemove.FlatStyle = "Flat"
$btnRemove.Add_Click({
    $d = $txtDir.Text.Trim()
    if (-not $d) {
        [System.Windows.Forms.MessageBox]::Show("Please select your Psychonauts folder first.", "PsyCoopDX", "OK", "Information") | Out-Null
        return
    }
    $dll = Join-Path $d "dinput8.dll"
    if (Test-Path -LiteralPath $dll) {
        Remove-Item -LiteralPath $dll -Force -ErrorAction SilentlyContinue
        [System.Windows.Forms.MessageBox]::Show("Removed dinput8.dll from $d. Psychonauts is back to stock singleplayer.", "PsyCoopDX", "OK", "Information") | Out-Null
    } else {
        [System.Windows.Forms.MessageBox]::Show("dinput8.dll is not currently installed in $d.", "PsyCoopDX", "OK", "Information") | Out-Null
    }
})
$form.Controls.Add($btnRemove)

$lblHotkeys = New-Object System.Windows.Forms.Label
$lblHotkeys.Text = "In-Game: F2 Menu  |  F3 or / Chat  |  F4 Rally  |  F5 Ping  |  F6 Char  |  F7 Warp  |  TAB Roster  |  F11 Mode  |  F12 Leave"
$lblHotkeys.Font = New-Object System.Drawing.Font("Segoe UI", 8.0)
$lblHotkeys.ForeColor = $fgMuted
$lblHotkeys.Location = New-Object System.Drawing.Point(20, 646)
$lblHotkeys.Size = New-Object System.Drawing.Size(552, 22)
$form.Controls.Add($lblHotkeys)

[void]$form.ShowDialog()
