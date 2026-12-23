using System;
using System.IO;

namespace PsychonautsLauncher
{
    static partial class ProductInfo
    {
        public const string Name = "Brain Tumbler";
        public const string Kicker = "PSYCHONAUTS (2005)";
        public const string Publisher = "Corey Willis";
        public const string RepoSlug = "coreydwillis/brain-tumbler";
        public const string RepoUrl = "https://github.com/" + RepoSlug;
        public const string ExeName = "BrainTumbler.exe";
        public const string SetupFileName = "BrainTumbler_Setup.exe";
        public const string UninstallKey = @"Software\Microsoft\Windows\CurrentVersion\Uninstall\BrainTumbler";
        public const string ShortcutName = Name + ".lnk";
        public const string UninstallShortcutName = "Uninstall " + Name + ".lnk";
        public const string TempFolderPrefix = "BrainTumbler-";
        public const string TempUninstallExe = "BrainTumbler_Uninstall.exe";
        public const string ManifestFile = ".installed-files.txt";

        public static string DefaultInstallDir
        {
            get
            {
                var local = Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData);
                return Path.Combine(local, "Programs", "Brain Tumbler");
            }
        }
    }
}
