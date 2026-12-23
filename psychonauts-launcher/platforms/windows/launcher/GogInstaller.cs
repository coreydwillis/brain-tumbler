using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.IO;
using System.Linq;
using Microsoft.Win32;

namespace PsychonautsLauncher
{
    /// <summary>
    /// Installs the game from GOG's offline backup installer (setup_psychonauts_*.exe and its .bin
    /// files). GOG's own installer does the unpacking, without its wizard.
    /// </summary>
    static class GogInstaller
    {
        const string NotFinished = "The GOG installer didn't finish. Open it yourself to install the game, then choose the game's folder here.";
        const int UserDeclined = 1223; // ERROR_CANCELLED: No in the Windows permission prompt

        // In the user's own folder, so the launcher can change the game's settings files there
        public static string InstallDir
        {
            get { return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "BrainTumbler", "Game"); }
        }

        public static bool IsInstaller(string file)
        {
            var name = Path.GetFileName(file ?? "");
            return name.StartsWith("setup_psychonauts", StringComparison.OrdinalIgnoreCase)
                && name.EndsWith(".exe", StringComparison.OrdinalIgnoreCase);
        }

        /// <summary>The .bin files that should be beside the installer and aren't.</summary>
        public static List<string> MissingParts(string installer)
        {
            var folder = Path.GetDirectoryName(installer) ?? "";
            var name = Path.GetFileNameWithoutExtension(installer);
            return new[] { name + "-1.bin", name + "-2.bin" }
                .Where(part => !File.Exists(Path.Combine(folder, part))).ToList();
        }

        /// <summary>The first complete installer in the folders, or null.</summary>
        public static string Find(IEnumerable<string> folders)
        {
            foreach (var folder in folders)
            {
                try
                {
                    if (string.IsNullOrEmpty(folder) || !Directory.Exists(folder)) continue;
                    var found = Directory.GetFiles(folder, "setup_psychonauts*.exe")
                        .OrderByDescending(f => f, StringComparer.OrdinalIgnoreCase)
                        .FirstOrDefault(f => IsInstaller(f) && MissingParts(f).Count == 0);
                    if (found != null) return found;
                }
                catch (IOException) { }
                catch (UnauthorizedAccessException) { }
            }
            return null;
        }

        public static string Find()
        {
            return Find(new[]
            {
                DownloadsFolder(),
                Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory),
                Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments),
            });
        }

        static string DownloadsFolder()
        {
            const string downloads = "{374DE290-123F-4565-9164-39C4925E467B}";
            try
            {
                using (var k = Registry.CurrentUser.OpenSubKey(@"Software\Microsoft\Windows\CurrentVersion\Explorer\User Shell Folders"))
                {
                    var moved = k == null ? null : k.GetValue(downloads) as string; // expands %USERPROFILE%
                    if (!string.IsNullOrEmpty(moved)) return moved;
                }
            }
            catch (Exception) { }
            return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), "Downloads");
        }

        internal static ProcessStartInfo StartInfo(string installer, string folder)
        {
            // Inno Setup's switches. /NOGUI is GOG's own, and turns off its wizard.
            return new ProcessStartInfo
            {
                FileName = installer,
                Arguments = "/SILENT /NOGUI /SP- /SUPPRESSMSGBOXES /NORESTART /DIR=\"" + folder + "\"",
                WorkingDirectory = Path.GetDirectoryName(installer),
                UseShellExecute = true, // lets Windows ask for permission
            };
        }

        /// <summary>
        /// Runs the installer and waits for it. Returns the game's folder, or null when the player
        /// said no to Windows. Call it off the UI thread.
        /// </summary>
        public static string Install(string installer)
        {
            var missing = MissingParts(installer);
            if (missing.Count > 0)
                throw new InvalidOperationException("Put " + string.Join(" and ", missing) + " in the same folder as the installer, then try again.");
            try
            {
                using (var p = Process.Start(StartInfo(installer, InstallDir)))
                {
                    if (p != null)
                    {
                        p.WaitForExit();
                        if (p.ExitCode != 0) throw new InvalidOperationException(NotFinished);
                    }
                }
            }
            catch (Win32Exception ex)
            {
                if (ex.NativeErrorCode == UserDeclined) return null;
                throw;
            }
            if (LauncherCore.IsValidGameDir(InstallDir)) return InstallDir;
            // It may have kept to the folder of an earlier install
            var elsewhere = LauncherCore.FindGameDir();
            if (!string.IsNullOrEmpty(elsewhere)) return elsewhere;
            throw new InvalidOperationException(NotFinished);
        }
    }
}
