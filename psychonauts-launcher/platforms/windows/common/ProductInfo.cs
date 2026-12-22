using System;
using System.IO;

namespace PsychonautsLauncher
{
    static partial class ProductInfo
    {
        public const string Name = "Psychonauts Launcher";
        public const string Kicker = "PSYCHONAUTS (2005)";
        public const string Publisher = "Corey Willis";
        public const string RepoSlug = "coreydwillis/psychonauts-launcher";
        public const string RepoUrl = "https://github.com/" + RepoSlug;
        public const string ExeName = "PsychonautsLauncher.exe";
        public const string SetupFileName = "PsychonautsLauncher_Setup.exe";
        public const string UninstallKey = @"Software\Microsoft\Windows\CurrentVersion\Uninstall\PsychonautsLauncher";
        public const string ShortcutName = Name + ".lnk";
        public const string UninstallShortcutName = "Uninstall " + Name + ".lnk";
        public const string TempFolderPrefix = "PsychonautsLauncher-";
        public const string TempUninstallExe = "PsychonautsLauncher_Uninstall.exe";
        public const string ManifestFile = ".installed-files.txt";

        public static string DefaultInstallDir
        {
            get
            {
                var local = Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData);
                return Path.Combine(local, "Programs", "Psychonauts Launcher");
            }
        }
    }
}
