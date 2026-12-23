using System;
using System.IO;

namespace PsyCoopDX
{
    static partial class ProductInfo
    {
        public const string Name = "PsyCoopDX";
        public const string Kicker = "PSYCHONAUTS MULTIPLAYER";
        public const string Publisher = "Corey Willis";
        public const string RepoSlug = "coreydwillis/brain-tumbler";
        public const string RepoUrl = "https://github.com/" + RepoSlug;
        public const string ExeName = "PsyCoopDX.exe";
        public const string SetupFileName = "PsyCoopDX_Setup.exe";
        public const string UninstallKey = @"Software\Microsoft\Windows\CurrentVersion\Uninstall\PsyCoopDX";
        public const string ShortcutName = Name + ".lnk";
        public const string UninstallShortcutName = "Uninstall " + Name + ".lnk";
        public const string TempFolderPrefix = "PsyCoopDX-";
        public const string TempUninstallExe = "PsyCoopDX_Uninstall.exe";
        public const string ManifestFile = ".installed-files.txt";

        public static string DefaultInstallDir
        {
            get
            {
                var local = Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData);
                return Path.Combine(local, "Programs", "PsyCoopDX");
            }
        }
    }
}
