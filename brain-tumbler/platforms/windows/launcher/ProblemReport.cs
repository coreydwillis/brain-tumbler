using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text;
using System.Text.RegularExpressions;

namespace BrainTumbler
{
    // A problem report without private details, for the player to attach to an issue. Nothing is sent.
    // problem-report.json lists what is left out. Linux (core/problem_report.py) and macOS (ProblemReport.swift)
    // read the same file and do the same steps. tests/test_problem_report.py runs all three on the same logs.
    static class ProblemReport
    {
        const string Intro =
            "Brain Tumbler problem report\n" +
            "\n" +
            "Names, chat, addresses, room codes, invites and passwords were taken out. Read it through before you post it.\n" +
            "Brain Tumbler hasn't sent it to anyone.\n";
        const int LogLines = 1500;
        const int MaxBytes = 2 * 1024 * 1024;

        static readonly IDictionary<string, object> Rules = ReadRules();
        static readonly List<KeyValuePair<Regex, string>> Remove = MiniJson.List(Rules, "remove")
            .Cast<IDictionary<string, object>>()
            .Select(r => new KeyValuePair<Regex, string>(
                new Regex(MiniJson.Str(r, "find"), RegexOptions.IgnoreCase | RegexOptions.CultureInvariant), MiniJson.Str(r, "put")))
            .ToList();

        static IDictionary<string, object> ReadRules()
        {
            using (var stream = Assembly.GetExecutingAssembly().GetManifestResourceStream("problem-report.json"))
            using (var reader = new StreamReader(stream, Encoding.UTF8))
                return (IDictionary<string, object>)MiniJson.Parse(reader.ReadToEnd());
        }

        public static string Clean(string text, string home)
        {
            var own = home != null && home.Length > 3
                ? new Regex(Regex.Escape(home) + "(?=[\\\\/\\s'\":;,)]|$)", RegexOptions.IgnoreCase | RegexOptions.CultureInvariant) : null;
            var lines = text.Replace("\r", "").Split('\n');
            for (int i = 0; i < lines.Length; i++)
            {
                if (own != null) lines[i] = own.Replace(lines[i], "(home)");
                foreach (var rule in Remove)
                {
                    var put = rule.Value;
                    lines[i] = rule.Key.Replace(lines[i], m => m.Groups[1].Value + put);
                }
            }
            return string.Join("\n", lines);
        }

        // The sessions of a multiplayer log that the game kept names out of
        public static string WithoutNames(string log)
        {
            var kept = new List<string>();
            int leftOut = 0;
            bool keep = false;
            foreach (var line in log.Replace("\r", "").Split('\n'))
            {
                if (line.StartsWith(MiniJson.Str(Rules, "session"), StringComparison.Ordinal))
                {
                    keep = line.EndsWith(MiniJson.Str(Rules, "session_without_names"), StringComparison.Ordinal);
                    if (!keep) leftOut++;
                }
                if (keep) kept.Add(line);
            }
            if (leftOut > 0) kept.Insert(0, "(" + leftOut + " from an older version left out, because names are in them)");
            return string.Join("\n", kept);
        }

        public static string LastLines(string text, int count)
        {
            var lines = text.Replace("\r", "").Trim('\n').Split('\n');
            if (lines.Length <= count) return string.Join("\n", lines);
            return "(" + (lines.Length - count) + " earlier lines left out)\n" + string.Join("\n", lines.Skip(lines.Length - count));
        }

        // A setting as text. Null for anything that could be more than a choice from a list.
        static string Shown(object value)
        {
            if (value is bool) return (bool)value ? "on" : "off";
            if (value is double) return ((double)value).ToString("0.##", CultureInfo.InvariantCulture);
            var text = value as string;
            return text != null && Regex.IsMatch(text, "\\A[a-z0-9_]{1,20}\\z") ? text : null;
        }

        public static string ChangedSettings(IDictionary<string, object> config)
        {
            var lines = new List<string>();
            foreach (var part in MiniJson.Dict(Rules, "settings"))
            {
                var normal = (IDictionary<string, object>)part.Value;
                var saved = MiniJson.Dict(config, part.Key);
                foreach (var name in normal.Keys.OrderBy(k => k, StringComparer.Ordinal))
                {
                    object found;
                    var value = saved != null && saved.TryGetValue(name, out found) ? Shown(found) : null;
                    if (value != null && value != Shown(normal[name])) lines.Add(part.Key + "." + name + ": " + value);
                }
            }
            return lines.Count > 0 ? string.Join("\n", lines) : "None";
        }

        public static string Compose(IEnumerable<KeyValuePair<string, string>> facts, IEnumerable<KeyValuePair<string, string>> sections, string home)
        {
            var text = new StringBuilder(Intro).Append('\n');
            foreach (var fact in facts) text.Append(fact.Key).Append(": ").Append(fact.Value).Append('\n');
            foreach (var section in sections)
            {
                var body = section.Value.Trim('\n');
                text.Append("\n== ").Append(section.Key).Append(" ==\n").Append(body.Length > 0 ? body : "Empty").Append('\n');
            }
            return Clean(text.ToString(), home);
        }

        static KeyValuePair<string, string> Pair(string name, string value) { return new KeyValuePair<string, string>(name, value); }

        // Null when there's no such file. The game may still have it open.
        static string EndOf(string path)
        {
            try
            {
                using (var file = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))
                {
                    file.Seek(Math.Max(0, file.Length - MaxBytes), SeekOrigin.Begin);
                    using (var reader = new StreamReader(file, new UTF8Encoding(false))) return reader.ReadToEnd();
                }
            }
            catch (IOException) { return null; }
            catch (UnauthorizedAccessException) { return null; }
        }

        const string PcCdUnpatchedExeSha256 = "4226fa1cb2011dcecea77cf6f37238743d64b67e47aa577fe4f1caf0833de39a";
        const string PcCd104ExeSha256 = "8909288f52714bc5aac19ac5a190c64dcbd2b159cff4db8d83a5e20680cfd3a5";

        static string Sha256File(string path)
        {
            try
            {
                using (var stream = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))
                using (var sha = System.Security.Cryptography.SHA256.Create())
                {
                    var hash = sha.ComputeHash(stream);
                    var sb = new StringBuilder(hash.Length * 2);
                    foreach (var b in hash) sb.Append(b.ToString("x2", CultureInfo.InvariantCulture));
                    return sb.ToString();
                }
            }
            catch (Exception) { return null; }
        }

        static string Store(string gameDir)
        {
            if (string.IsNullOrEmpty(gameDir) || !Directory.Exists(gameDir)) return "Not found";
            if (gameDir.IndexOf("steamapps", StringComparison.OrdinalIgnoreCase) >= 0) return "Steam";
            if (gameDir.IndexOf("gog", StringComparison.OrdinalIgnoreCase) >= 0) return "GOG";
            try { if (Directory.GetFiles(gameDir, "goggame-*").Length > 0) return "GOG"; }
            catch (Exception) { }
            var exe = Path.Combine(gameDir, "Psychonauts.exe");
            if (File.Exists(exe))
            {
                var digest = Sha256File(exe);
                if (digest == PcCdUnpatchedExeSha256) return "PC CD (unpatched)";
                if (digest == PcCd104ExeSha256) return "PC CD (1.04)";
            }
            return "Unknown store";
        }

        static string WindowsVersion()
        {
            // Environment.OSVersion says Windows 8 to a program that doesn't name newer ones in its manifest
            using (var key = Microsoft.Win32.Registry.LocalMachine.OpenSubKey("SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion"))
            {
                var build = key == null ? null : key.GetValue("CurrentBuildNumber") as string;
                int number;
                if (!int.TryParse(build, out number)) return "Windows";
                return "Windows " + (number >= 22000 ? "11" : "10 or older") + ", build " + number + (Environment.Is64BitOperatingSystem ? ", 64-bit" : ", 32-bit");
            }
        }

        public static string Make(string gameDir)
        {
            IDictionary<string, object> config = null;
            try { config = MiniJson.Parse(File.ReadAllText(LauncherCore.ConfigPath)) as IDictionary<string, object>; }
            catch (Exception) { }
            var facts = new List<KeyValuePair<string, string>>
            {
                Pair("Brain Tumbler", ProductInfo.Version),
                Pair("System", WindowsVersion()),
                Pair("Game", Store(gameDir)),
            };
            var sections = new List<KeyValuePair<string, string>>
            {
                Pair("Settings that aren't on their default", ChangedSettings(config ?? new Dictionary<string, object>())),
                Pair("What Windows recorded for Psychonauts.exe", WindowsErrors.Read("Psychonauts.exe")),
            };
            var display = EndOf(LauncherCore.DisplaySettingsPath(gameDir));
            if (display != null) sections.Add(Pair("DisplaySettings.ini", LastLines(display, 40)));
            if (LauncherCore.IsValidGameDir(gameDir))
            {
                var multiplayer = EndOf(Path.Combine(gameDir, "brain-tumbler.log"));
                if (multiplayer != null) sections.Add(Pair("brain-tumbler.log", LastLines(WithoutNames(multiplayer), LogLines)));
                var graphics = EndOf(Path.Combine(gameDir, "psygraphics.log"));
                if (graphics != null) sections.Add(Pair("psygraphics.log", LastLines(graphics, LogLines)));
            }
            return Compose(facts, sections, Environment.GetFolderPath(Environment.SpecialFolder.UserProfile));
        }
    }
}
