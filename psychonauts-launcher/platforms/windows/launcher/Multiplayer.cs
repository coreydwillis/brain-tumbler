using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Net;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using Microsoft.Win32;

namespace PsychonautsLauncher
{
    // Finds, installs, updates and starts PsyCoopDX, the multiplayer mod. The launcher saves its settings
    // first and PsyCoopDX reads them from the same config file, so the display, camera and controller
    // settings are the same with multiplayer on or off.
    static class Multiplayer
    {
        public const string ModName = "PsyCoopDX";
        public const string RepoSlug = "coreydwillis/brain-tumbler";
        const string ExeName = "PsyCoopDX.exe";
        const string UninstallKey = @"Software\Microsoft\Windows\CurrentVersion\Uninstall\PsyCoopDX";
        const long MaxSetupBytes = 256L * 1024 * 1024;

        // The installed PsyCoopDX.exe, or null
        public static string FindExe()
        {
            var dirs = new List<string>();
            try
            {
                using (var k = Registry.CurrentUser.OpenSubKey(UninstallKey))
                    dirs.Add(k == null ? null : k.GetValue("InstallLocation") as string);
            }
            catch (Exception) { }
            dirs.Add(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Programs", ModName));
            foreach (var dir in dirs)
            {
                try
                {
                    if (string.IsNullOrWhiteSpace(dir)) continue;
                    var exe = Path.Combine(dir, ExeName);
                    if (File.Exists(exe)) return exe;
                }
                catch (ArgumentException) { }
            }
            return null;
        }

        // The version of an installed PsyCoopDX.exe, such as 1.8.0, or "" when it doesn't say
        public static string InstalledVersion(string exe)
        {
            if (string.IsNullOrEmpty(exe)) return "";
            try
            {
                var v = (FileVersionInfo.GetVersionInfo(exe).ProductVersion ?? "").Trim();
                return Regex.IsMatch(v, @"^\d+\.\d+\.\d+") ? v : "";
            }
            catch (Exception) { return ""; }
        }

        public static bool IsNewer(string tag, string installedVersion)
        {
            if (string.IsNullOrEmpty(tag) || string.IsNullOrEmpty(installedVersion)) return false;
            return LauncherCore.CompareVersions(tag, installedVersion) > 0;
        }

        // The newest PsyCoopDX release with its Windows installer, or null
        public static ReleaseUpdateInfo LatestRelease()
        {
            return LauncherCore.FindRelease(RepoSlug, "", false, "PsyCoopDX_");
        }

        // Downloads the installer, checks it against the SHA-256 GitHub published for it and runs it.
        // Returns once PsyCoopDX is installed.
        public static void Install(ReleaseUpdateInfo release)
        {
            if (release == null || !release.HasInstaller || !LauncherCore.IsTrustedUrl(release.AssetUrl))
                throw new InvalidOperationException("No " + ModName + " installer was found for Windows.");
            if (!Regex.IsMatch(release.Sha256 ?? "", "^[0-9a-f]{64}$"))
                throw new InvalidOperationException("GitHub didn't list a checksum for the " + ModName + " installer, so it wasn't downloaded.");
            if (release.Size > MaxSetupBytes)
                throw new InvalidOperationException("The " + ModName + " installer is larger than expected, so it wasn't downloaded.");
            if (Process.GetProcessesByName(Path.GetFileNameWithoutExtension(ExeName)).Any() || Process.GetProcessesByName("Psychonauts").Any())
                throw new InvalidOperationException("Close Psychonauts first, then try again.");

            var tmpDir = Path.Combine(Path.GetTempPath(), "PsychonautsLauncher-psycoopdx-" + Guid.NewGuid().ToString("N"));
            Directory.CreateDirectory(tmpDir);
            try
            {
                var setup = Path.Combine(tmpDir, Regex.Replace(Path.GetFileName(release.AssetName), @"[^A-Za-z0-9._-]", "_"));
                LauncherCore.DownloadVerified(release, setup);
                // An existing copy is updated where it is, and keeps the shortcuts the player chose
                var args = "/install /silent" + (FindExe() != null ? " /keepshortcuts" : "");
                using (var p = Process.Start(new ProcessStartInfo(setup, args) { UseShellExecute = false, WorkingDirectory = tmpDir }))
                {
                    if (p == null) throw new InvalidOperationException("The " + ModName + " installer didn't start.");
                    if (!p.WaitForExit(5 * 60 * 1000))
                        throw new InvalidOperationException("The " + ModName + " installer is taking too long. Check whether it finished, then try again.");
                    if (p.ExitCode != 0 || FindExe() == null)
                        throw new InvalidOperationException("The " + ModName + " installer couldn't finish. Its log is PsyCoopDX_Setup.log in your Temp folder.");
                }
            }
            finally
            {
                try { Directory.Delete(tmpDir, true); } catch (Exception) { }
            }
        }

        // PsyCoopDX takes the game folder after --game-dir. Trailing backslashes are doubled, or the last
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

        // Starts Psychonauts on PsyCoopDX's multiplayer menu
        public static void Launch(string exe, string gameDir)
        {
            using (var p = Process.Start(StartInfo(exe, gameDir)))
            {
                if (p == null) throw new InvalidOperationException("Could not start " + ModName + ".");
            }
        }
    }
}
