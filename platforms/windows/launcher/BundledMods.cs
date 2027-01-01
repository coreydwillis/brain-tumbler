using System;
using System.IO;

namespace BrainTumblerMultiplayer
{
    static class BundledMods
    {
        public static void Stage(string appDir, string gameDir, string modsOverride)
        {
            if (!string.IsNullOrEmpty(modsOverride)) return;
            string source = Path.Combine(appDir, "mods");
            string destination = Path.Combine(gameDir, "brain_tumbler_mods");
            if (!Directory.Exists(source) ||
                string.Equals(Path.GetFullPath(source), Path.GetFullPath(destination), StringComparison.OrdinalIgnoreCase))
                return;
            CopyMissing(source, destination);
        }

        static void CopyMissing(string source, string destination)
        {
            Directory.CreateDirectory(destination);
            foreach (string file in Directory.GetFiles(source))
            {
                string target = Path.Combine(destination, Path.GetFileName(file));
                if (!File.Exists(target)) File.Copy(file, target, false);
            }
            foreach (string folder in Directory.GetDirectories(source))
                CopyMissing(folder, Path.Combine(destination, Path.GetFileName(folder)));
        }
    }
}
