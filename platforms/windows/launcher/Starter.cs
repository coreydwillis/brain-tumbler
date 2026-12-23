using Microsoft.Win32;
using System;
using System.Collections.Generic;
using System.IO;
using System.Text;
using System.Threading;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace PsyCoopDX
{
    // What PsyCoopDX.exe does: install a verified update if the player wants it, then start the game
    // on its own multiplayer menu. Multiplayer settings live in the game (docs/in-game-menu.md). There
    // is no launcher window; docs/launcher-to-game.md lists where each of its options went.
    static class Starter
    {
        public static string SettingsDir
        {
            get { return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "PsyCoopDX"); }
        }

        // in-game-menu.ini and update-status.ini are plain key = value lines
        public static Dictionary<string, string> ReadIni(string path)
        {
            var map = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            try
            {
                if (!File.Exists(path)) return map;
                foreach (var raw in File.ReadAllLines(path))
                {
                    var line = raw.Trim();
                    int eq = line.IndexOf('=');
                    if (line.Length == 0 || line.StartsWith("#") || eq < 0) continue;
                    map[line.Substring(0, eq).Trim()] = line.Substring(eq + 1).Trim();
                }
            }
            catch (Exception) { }
            return map;
        }

        static string Clean(string s)
        {
            var sb = new StringBuilder();
            foreach (var c in s ?? "")
            {
                if (c < ' ' || c == '=' || c == '#') continue;
                if (sb.Length >= 120) break;
                sb.Append(c);
            }
            return sb.ToString().Trim();
        }

        // The game reads this to show what happened with updates (src/core/menu_settings.h)
        static void WriteStatus(string current, string latest, string state, string message)
        {
            try
            {
                Directory.CreateDirectory(SettingsDir);
                var path = Path.Combine(SettingsDir, "update-status.ini");
                File.WriteAllText(path,
                    "# Written by PsyCoopDX when it starts the game\n" +
                    "current = " + Clean(current) + "\n" +
                    "latest = " + Clean(latest) + "\n" +
                    "state = " + Clean(state) + "\n" +
                    "message = " + Clean(message) + "\n", new UTF8Encoding(false));
            }
            catch (Exception) { }
        }

        public static bool IsPartOfBrainTumbler()
        {
            return File.Exists(Path.Combine(PsyCoopCore.AppDir, "..", "BrainTumbler.exe"));
        }

        // The in-game menu would otherwise offer an update that an older, separate PsyCoopDX found
        public static void ForgetUpdateStatus()
        {
            try { File.Delete(Path.Combine(SettingsDir, "update-status.ini")); } catch (Exception) { }
        }

        // Checks for an update, and installs it only when the player asked for that version in the
        // game. True when the installer is running: it starts PsyCoopDX
        // again once it's done, so this copy should exit.
        public static bool UpdateIfWanted()
        {
            var current = "v" + ProductInfo.Version;
            var before = ReadIni(Path.Combine(SettingsDir, "update-status.ini"));
            string previous;
            bool justUpdated = before.TryGetValue("current", out previous) && previous.Length > 0 && previous != current
                && Comparer<Tuple<int, int, int, int, int>>.Default.Compare(
                    PsyCoopCore.ParseSemver(previous), PsyCoopCore.ParseSemver(current)) < 0;

            var choices = ReadIni(Path.Combine(SettingsDir, "in-game-menu.ini"));
            string asked;
            choices.TryGetValue("install_update", out asked);

            ReleaseUpdateInfo upd = null;
            try
            {
                var check = Task.Run(() => PsyCoopCore.CheckForUpdate());
                if (check.Wait(TimeSpan.FromSeconds(8))) upd = check.Result;
                else
                {
                    WriteStatus(current, "", "failed", "Couldn't reach GitHub to check for updates.");
                    return false;
                }
            }
            catch (Exception)
            {
                WriteStatus(current, "", justUpdated ? "installed" : "failed",
                    justUpdated ? "" : "Couldn't check for updates.");
                return false;
            }

            if (upd == null)
            {
                WriteStatus(current, "", justUpdated ? "installed" : "up_to_date", "");
                return false;
            }
            if (asked == upd.Tag && upd.CanSelfInstall)
            {
                try
                {
                    WriteStatus(current, upd.Tag, "installing", "");
                    PsyCoopCore.DownloadAndRunUpdate(upd);
                    return true;
                }
                catch (Exception ex)
                {
                    WriteStatus(current, upd.Tag, "failed", "Couldn't install " + upd.Tag + ": " + ex.Message);
                    return false;
                }
            }
            WriteStatus(current, upd.Tag, "available", upd.CanSelfInstall ? "" : "Get it from the Releases page.");
            return false;
        }

        // psycoop://menu just opens the multiplayer menu
        public static bool IsMenuLink(string link)
        {
            return string.Equals((link ?? "").Trim().TrimEnd('/'), "psycoop://menu", StringComparison.OrdinalIgnoreCase);
        }

        // Gives an invite to the game when it's already running, instead of starting a second copy. The
        // game takes the file and deletes it (src/core/menu_settings.h). Null when no game is running,
        // empty once it took the invite, otherwise why it didn't.
        public static string GiveToRunningGame(string invite)
        {
            return GiveToRunningGame(invite, SettingsDir, IsGameRunning(), TimeSpan.FromSeconds(20));
        }

        public static bool IsGameRunning()
        {
            var found = System.Diagnostics.Process.GetProcessesByName("Psychonauts");
            foreach (var p in found) p.Dispose();
            return found.Length > 0;
        }

        public static string GiveToRunningGame(string invite, string dir, bool running, TimeSpan timeout)
        {
            if (!running) return null;
            var path = Path.Combine(dir, "join-request.txt");
            var temp = path + ".tmp";
            try
            {
                Directory.CreateDirectory(dir);
                File.WriteAllText(temp, invite.Trim() + "\n", new UTF8Encoding(false));
                File.Delete(path);
                File.Move(temp, path);
                // A level that's loading takes it once it's done
                var clock = System.Diagnostics.Stopwatch.StartNew();
                while (clock.Elapsed < timeout)
                {
                    if (!File.Exists(path)) return "";
                    Thread.Sleep(100);
                }
                File.Delete(path);
            }
            catch (Exception) { }
            return "Psychonauts is already running, but it didn't take the invite. Close the game, then open the invite again.";
        }

        // The invite Discord hands over when a friend pressed Join and Discord started PsyCoopDX.
        // Null if none arrives in time.
        public static string WaitForDiscordInvite(TimeSpan timeout)
        {
            string invite = null;
            using (var got = new ManualResetEvent(false))
            {
                var listener = DiscordJoin.Start(i => { invite = i; try { got.Set(); } catch (ObjectDisposedException) { } });
                if (listener == null) return null;
                got.WaitOne(timeout);
                listener.Stop();
            }
            return invite;
        }

        public static void RegisterInviteLinks()
        {
            // psycoop:// links open PsyCoopDX for this Windows user, as the desktop file does on Linux
            // and the app's URL type on macOS. The link only ever becomes a --join invite.
            try
            {
                var exe = Application.ExecutablePath;
                using (var k = Registry.CurrentUser.CreateSubKey(@"Software\Classes\psycoop"))
                {
                    k.SetValue("", "URL:Brain Tumbler invite");
                    k.SetValue("URL Protocol", "");
                    using (var icon = k.CreateSubKey("DefaultIcon")) icon.SetValue("", "\"" + exe + "\",0");
                    using (var cmd = k.CreateSubKey(@"shell\open\command"))
                        cmd.SetValue("", "\"" + exe + "\" --join \"%1\"");
                }
            }
            catch (Exception) { }
        }

        // The folder to play from. Asks when it isn't known, or when `ask` is set. Null when the player
        // closed the setup window without choosing.
        public static string GameDir(string given, bool ask)
        {
            var prefs = PsyCoopCore.LoadLauncherPrefs();
            string saved;
            prefs.TryGetValue("game_dir", out saved);
            var dir = GameFinder.Known(given, saved);
            if (dir == null || ask) dir = GameSetupForm.Choose(dir);
            if (dir != null && !string.Equals(saved, dir, StringComparison.OrdinalIgnoreCase))
            {
                prefs["game_dir"] = dir;
                PsyCoopCore.SaveLauncherPrefs(prefs);
            }
            return dir;
        }

        // Starts the game on its own multiplayer menu with the settings the launcher saved, so a
        // player who used the old launcher keeps their name and character. `joinInvite`
        // is a psycoop:// link or invite the game joins once the menu loads. Returns why it couldn't
        // start, or null.
        public static string StartGame(string gameDir, string joinInvite)
        {
            var prefs = PsyCoopCore.LoadLauncherPrefs();
            Func<string, string> get = key => { string v; return prefs.TryGetValue(key, out v) ? (v ?? "").Trim() : ""; };

            // The old launcher's own server isn't used: a forgotten one hides everyone's games. The game
            // menu has the setting, and its saved choice wins.
            var server = "";
            try
            {
                var discover = Task.Run(() => PsyCoopCore.DefaultDirectory());
                if (discover.Wait(TimeSpan.FromSeconds(6))) server = (discover.Result ?? "").Trim();
            }
            catch (Exception) { }
            var hp = PsyCoopCore.ParseRelayHostPort(server.Length > 0 ? server : PsyCoopCore.CommunityDirectoryFallback, 27779)
                ?? PsyCoopCore.ParseRelayHostPort(PsyCoopCore.CommunityDirectoryFallback, 27779);

            var name = get("player_name");
            if (name.Length == 0 || !PsyCoopCore.ValidPublicName(name, 32)) name = "Raz";
            var opts = new LaunchOptions
            {
                GameDir = gameDir,
                Mode = "menu",
                Port = PsyCoopCore.GetValidPort(get("port"), 27777),
                PlayerName = name,
                Character = get("character").Length > 0 ? get("character") : "raz",
                Gamemode = get("gamemode").Length > 0 ? get("gamemode") : "freeroam",
                StartLevel = get("start_level").Length > 0 ? get("start_level") : "CAMA",
                SeekerStartMap = get("seeker_start_map").Length > 0 ? get("seeker_start_map") : "CAMA",
                KeepCutscenes = get("keep_cutscenes") == "1",
                FreeRoamOverride = get("free_roam_override") == "1",
                PublicListing = get("public_listing") != "0",
                PlayOnline = true, // the game menu's own choice wins once it has saved one
                ShowRadar = get("show_radar") != "0",
                CompactHud = get("compact_hud") == "1",
                // Keep My IP Private: on unless the launcher's toggle was turned off (relay-only.direct).
                // The game menu's own setting wins once it has saved one.
                RelayOnly = !File.Exists(Path.Combine(
                    Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "PsyCoopDX", "relay-only.direct")),
                DedicatedHost = false,   // Always-On Host is a Rule in the game menu now
                DedicatedServer = false, // that's PsyCoopDX.exe --server (RunServer below)
                ServerName = PsyCoopCore.ValidPublicName(get("server_name"), 48) ? get("server_name") : "",
                RelayHost = hp.Item1,
                RelayPort = hp.Item2,
                JoinInvite = joinInvite ?? "",
            };
            try
            {
                PsyCoopCore.Launch(opts);
                return null;
            }
            catch (Exception ex)
            {
                return ex.Message;
            }
        }

        public static string DefaultServerFile { get { return Path.Combine(SettingsDir, "server.ini"); } }

        // The [server] settings the starter itself needs: game_dir and restart. The game reads the
        // rest, and writes the file if it's missing (apply_server_file in src/core/config.h).
        public static Dictionary<string, string> ReadServerFile(string path)
        {
            var found = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            try
            {
                var section = "";
                foreach (var raw in File.ReadAllLines(path))
                {
                    var line = raw.Trim();
                    if (line.Length == 0 || line[0] == ';' || line[0] == '#') continue;
                    if (line[0] == '[') { section = line.ToLowerInvariant(); continue; }
                    int eq = line.IndexOf('=');
                    if (eq > 0 && section == "[server]") found[line.Substring(0, eq).Trim()] = line.Substring(eq + 1).Trim();
                }
            }
            catch (IOException) { }
            catch (UnauthorizedAccessException) { }
            return found;
        }

        public static bool RestartsServer(Dictionary<string, string> settings)
        {
            string value;
            if (!settings.TryGetValue("restart", out value)) return true;
            value = value.ToLowerInvariant();
            return !(value == "no" || value == "false" || value == "off" || value == "0");
        }

        // Runs the game as a dedicated server until it's closed, and starts it again after a crash.
        // Returns why it couldn't, or null.
        public static string RunServer(string gameDir, string file, Dictionary<string, string> settings)
        {
            try
            {
                int wait = 5;
                while (true)
                {
                    var clock = System.Diagnostics.Stopwatch.StartNew();
                    using (var game = PsyCoopCore.Launch(new LaunchOptions
                    {
                        GameDir = gameDir,
                        Mode = "host",
                        PlayerName = "Server",
                        DedicatedHost = true,
                        DedicatedServer = true,
                        ServerFile = Path.GetFullPath(file),
                    }))
                    {
                        game.WaitForExit();
                        if (game.ExitCode == 0 || !RestartsServer(settings)) return null;
                    }
                    if (clock.Elapsed > TimeSpan.FromMinutes(10)) wait = 5;
                    Thread.Sleep(TimeSpan.FromSeconds(wait));
                    wait = Math.Min(wait * 2, 120);
                }
            }
            catch (Exception ex)
            {
                return ex.Message;
            }
        }
    }
}
