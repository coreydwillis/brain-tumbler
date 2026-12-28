using System;
using System.Diagnostics;
using System.IO;

namespace BrainTumbler
{
    // Starts multiplayer. Its files are installed with the launcher, in the multiplayer folder beside it.
    // The launcher saves its settings first and BrainTumblerMultiplayer.exe reads them from the same config file, so
    // the display, camera and controller settings are the same with multiplayer on or off.
    static class Multiplayer
    {
        // BrainTumblerMultiplayer.exe, or null when the installation is incomplete
        public static string FindExe()
        {
            return FindExe(AppDomain.CurrentDomain.BaseDirectory);
        }

        internal static string FindExe(string appDir)
        {
            var exe = Path.Combine(appDir, "multiplayer", "BrainTumblerMultiplayer.exe");
            return File.Exists(exe) ? exe : null;
        }

        // BrainTumblerMultiplayer.exe takes the game folder after --game-dir. Trailing backslashes are doubled, or the last
        // one would escape the closing quote. They can't be dropped: C:\ and C: are different folders.
        internal static ProcessStartInfo StartInfo(string exe, string gameDir)
        {
            var dir = gameDir ?? "";
            var trailing = dir.Length - dir.TrimEnd('\\').Length;
            return new ProcessStartInfo
            {
                FileName = exe,
                WorkingDirectory = Path.GetDirectoryName(exe),
                Arguments = "--game-dir \"" + dir + new string('\\', trailing) + "\"",
                UseShellExecute = false,
            };
        }

        // Starts Psychonauts on the multiplayer menu, or hosting with a setup when there's a `hostFile`. The
        // password goes in the environment, so it's never in a file or in the list of running programs.
        public static void Launch(string exe, string gameDir, string hostFile = null, string password = "", string shared = null)
        {
            var start = StartInfo(exe, gameDir);
            start.EnvironmentVariables.Remove("BRAIN_TUMBLER_HOST_FILE");
            start.EnvironmentVariables.Remove("BRAIN_TUMBLER_HOST_PASSWORD");
            if (shared != null && hostFile == null) start.EnvironmentVariables["BT_SHARED_BRAIN"] = shared;
            else start.EnvironmentVariables.Remove("BT_SHARED_BRAIN");
            if (hostFile != null)
            {
                start.Arguments += " --host \"" + hostFile + "\"";
                if (!string.IsNullOrEmpty(password)) start.EnvironmentVariables["BRAIN_TUMBLER_HOST_PASSWORD"] = password;
            }
            using (var p = Process.Start(start))
            {
                if (p == null) throw new InvalidOperationException("Multiplayer didn't start.");
            }
        }
    }
}
