using System;
using System.Collections.Generic;
using System.IO;
using System.Text;
using System.Threading.Tasks;

namespace PsyCoopDX
{
    // What PsyCoopDX.exe does when it's started without --launcher: install a verified update if the
    // player wants it, then start the game on its own multiplayer menu. Multiplayer settings live in
    // the game (docs/in-game-menu.md). The launcher window is only for --launcher and for problems.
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

        // Checks for an update and installs it when the player has automatic updates on, or asked
        // for this version in the game. True when the installer is running: it starts PsyCoopDX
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
            string auto, asked;
            bool automatic = !choices.TryGetValue("auto_update", out auto) || auto != "0";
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
            if ((automatic || asked == upd.Tag) && upd.CanSelfInstall)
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
            WriteStatus(current, upd.Tag, "available", "");
            return false;
        }
    }
}
