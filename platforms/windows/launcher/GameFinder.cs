using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using Microsoft.Win32;

namespace BrainTumblerMultiplayer
{
    // A Psychonauts install on this computer
    sealed class GameCopy
    {
        public string Dir = "";
        public string Store = ""; // "Steam", "GOG" or "" when it can't be told
    }

    // Finds the copies of Psychonauts on this computer and decides which one to start
    static class GameFinder
    {
        // The copy in exactly this folder, or null when the game isn't there
        public static GameCopy At(string dir)
        {
            try
            {
                if (!MultiplayerCore.IsValidGameDir(dir)) return null;
                dir = Path.GetFullPath(dir);
                if (dir.Length > Path.GetPathRoot(dir).Length) dir = dir.TrimEnd('\\', '/');
                return new GameCopy { Dir = dir, Store = StoreOf(dir) };
            }
            // A saved folder can hold anything, and a drive can be gone
            catch (ArgumentException) { return null; }
            catch (NotSupportedException) { return null; }
            catch (IOException) { return null; }
            catch (UnauthorizedAccessException) { return null; }
        }

        // Verified SHA-256 digests from docs/pc-cd-comparison.md (metadata only).
        const string PcCdUnpatchedSha256 = "4226fa1cb2011dcecea77cf6f37238743d64b67e47aa577fe4f1caf0833de39a";
        const string PcCd104Sha256 = "8909288f52714bc5aac19ac5a190c64dcbd2b159cff4db8d83a5e20680cfd3a5";

        static string StoreOf(string dir)
        {
            if (dir.IndexOf("steamapps", StringComparison.OrdinalIgnoreCase) >= 0 ||
                File.Exists(Path.Combine(dir, "steam_api.dll")) || File.Exists(Path.Combine(dir, "steam_appid.txt")))
                return "Steam";
            if (dir.IndexOf("gog", StringComparison.OrdinalIgnoreCase) >= 0 || Directory.GetFiles(dir, "goggame-*").Length > 0)
                return "GOG";
            string exeHash = Sha256Of(Path.Combine(dir, "Psychonauts.exe"));
            if (exeHash == PcCdUnpatchedSha256)
                return "PC CD (unpatched)";
            if (exeHash == PcCd104Sha256)
                return "PC CD (1.04)";
            return "";
        }

        static string Sha256Of(string path)
        {
            try
            {
                if (!File.Exists(path)) return "";
                using (var sha = System.Security.Cryptography.SHA256.Create())
                using (var fs = File.OpenRead(path))
                    return BitConverter.ToString(sha.ComputeHash(fs)).Replace("-", "").ToLowerInvariant();
            }
            catch (Exception) { return ""; }
        }

        // The copy a player means when they pick `dir`: there, or one step off, such as the Steam
        // library or a folder inside the game
        public static GameCopy Near(string dir)
        {
            if (string.IsNullOrWhiteSpace(dir)) return null;
            foreach (var sub in new[] { "", "Psychonauts", @"common\Psychonauts", @"steamapps\common\Psychonauts", ".." })
            {
                var copy = At(Path.Combine(dir, sub));
                if (copy != null) return copy;
            }
            return null;
        }

        // Each copy once, in order
        public static List<GameCopy> CopiesIn(IEnumerable<string> dirs)
        {
            return dirs.Select(At).Where(c => c != null)
                .GroupBy(c => c.Dir, StringComparer.OrdinalIgnoreCase).Select(g => g.First()).ToList();
        }

        public static List<GameCopy> FindAll()
        {
            var dirs = new List<string> { MultiplayerCore.AppDir, LauncherDir() };
            AddGogGames(dirs);
            var steam = new List<string>();
            try
            {
                using (var k = Registry.CurrentUser.OpenSubKey(@"Software\Valve\Steam"))
                {
                    var path = k == null ? null : k.GetValue("SteamPath") as string;
                    if (!string.IsNullOrWhiteSpace(path)) steam.Add(path.Replace('/', '\\'));
                }
            }
            catch (Exception) { }
            foreach (var drive in FixedDrives())
            {
                steam.Add(drive + @"Program Files (x86)\Steam");
                steam.Add(drive + @"Program Files\Steam");
                steam.Add(drive + "Steam");
                steam.Add(drive + "SteamLibrary");
                dirs.Add(drive + @"GOG Games\Psychonauts");
                dirs.Add(drive + @"Program Files (x86)\GOG Galaxy\Games\Psychonauts");
                dirs.Add(drive + @"Program Files (x86)\Double Fine Productions\Psychonauts");
                dirs.Add(drive + @"Program Files\Double Fine Productions\Psychonauts");
                dirs.Add(drive + @"Games\Psychonauts");
            }
            foreach (var root in steam.ToArray())
                steam.AddRange(SteamLibraries(Path.Combine(root, @"steamapps\libraryfolders.vdf")));
            dirs.AddRange(steam.Select(root => Path.Combine(root, @"steamapps\common\Psychonauts")));
            return CopiesIn(dirs);
        }

        // The folder to start from without asking: the one given, the one chosen before, the one
        // Multiplayer is in, the one in Brain Tumbler, or the only copy on this computer.
        // Null when the player has to choose.
        public static string Known(string given, string saved)
        {
            foreach (var dir in new[] { given, saved, MultiplayerCore.AppDir, LauncherDir() })
            {
                var copy = At((dir ?? "").Trim());
                if (copy != null) return copy.Dir;
            }
            var all = FindAll();
            return all.Count == 1 ? all[0].Dir : null;
        }

        static string LauncherDir()
        {
            var cfg = MultiplayerCore.GetBrainTumblerConfig();
            return cfg == null ? "" : MiniJson.Str(cfg, "game_dir") ?? "";
        }

        static IEnumerable<string> FixedDrives()
        {
            try { return DriveInfo.GetDrives().Where(d => d.DriveType == DriveType.Fixed).Select(d => d.Name).ToList(); }
            catch (Exception) { return new[] { @"C:\" }; }
        }

        // GOG's installers and GOG Galaxy list every game here
        static void AddGogGames(List<string> dirs)
        {
            foreach (var root in new[] { @"SOFTWARE\WOW6432Node\GOG.com\Games", @"SOFTWARE\GOG.com\Games" })
            {
                try
                {
                    using (var games = Registry.LocalMachine.OpenSubKey(root))
                    {
                        if (games == null) continue;
                        foreach (var id in games.GetSubKeyNames())
                            using (var game = games.OpenSubKey(id))
                            {
                                // Psychonauts 2 has no Psychonauts.exe, so At() leaves it out
                                var path = game == null ? null : game.GetValue("path") as string;
                                if (!string.IsNullOrWhiteSpace(path)) dirs.Add(path);
                            }
                    }
                }
                catch (Exception) { }
            }
        }

        public static List<string> SteamLibraries(string vdf)
        {
            var libraries = new List<string>();
            try
            {
                if (!File.Exists(vdf)) return libraries;
                foreach (Match m in Regex.Matches(File.ReadAllText(vdf, Encoding.UTF8), "\"path\"\\s+\"([^\"]+)\""))
                {
                    var path = m.Groups[1].Value.Replace(@"\\", @"\").Trim();
                    if (path.Length > 0 && path.IndexOfAny(Path.GetInvalidPathChars()) < 0) libraries.Add(path);
                }
            }
            catch (IOException) { }
            catch (UnauthorizedAccessException) { }
            return libraries;
        }
    }
}
