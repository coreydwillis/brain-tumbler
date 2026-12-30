using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Text;

namespace BrainTumbler
{
    class CutLevel
    {
        public string Name, Title, About;
    }

    // Leftover levels from the player's own disc image, through the cut-levels program (native/levels).
    // The Linux launcher's core/cut_content.py does the same.
    static class CutContent
    {
        // The levels that are ready to play
        // What to start for the museum. Its door to ActionLand is open when that level is ready
        public static string Museum(List<CutLevel> ready)
        {
            return ready.Any(l => l.Name == "actionland") ? "museum_doors" : "museum";
        }

        public static List<CutLevel> Levels(string gameDir)
        {
            return Run(null, "list", gameDir).Where(w => w[0] == "level" && w.Length > 3)
                .Select(w => new CutLevel { Name = w[1], Title = w[2], About = w[3] }).ToList();
        }

        // Converts every level on the disc image and puts them in the game folder. `progress` gets what's
        // happening and how much is done, or null while that isn't known.
        public static void Add(string image, string gameDir, Action<string, float?> progress)
        {
            Run(w =>
            {
                int at, all;
                if (w[0] == "step" && w.Length > 1) progress(w[1] + "...", null);
                else if (w[0] == "converting" && w.Length > 3 && int.TryParse(w[1], out at) && int.TryParse(w[2], out all) && all > 0)
                    progress("Converting " + w[1] + " of " + w[2] + ": " + w[3], (at - 0.5f) / all);
            }, "add", image, gameDir);
        }

        public static void Remove(string gameDir)
        {
            Run(null, "remove", gameDir);
        }

        public static List<CutLevel> ScanPrototype(string folder)
        {
            return Run(null, "prototype-scan", folder).Where(w => w[0] == "prototype" && w.Length > 3)
                .Select(w => new CutLevel { Name = w[1], Title = w[2], About = w[3] }).ToList();
        }

        public static void AddPrototype(string folder, string gameDir, string level)
        {
            Run(null, "prototype-add", folder, gameDir, level);
        }

        // Backslashes at the end are doubled, or the last one would escape the closing quote
        internal static string Quote(string text)
        {
            return "\"" + text + new string('\\', text.Length - text.TrimEnd('\\').Length) + "\"";
        }

        static List<string[]> Run(Action<string[]> onLine, params string[] args)
        {
            var tool = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "native", "cut-levels.exe");
            if (!File.Exists(tool))
                throw new InvalidOperationException("The converter is missing. Install " + ProductInfo.Name + " again to put it back.");
            var start = new ProcessStartInfo
            {
                FileName = tool,
                Arguments = string.Join(" ", args.Select(Quote)),
                UseShellExecute = false,
                CreateNoWindow = true,
                RedirectStandardOutput = true,
                StandardOutputEncoding = new UTF8Encoding(false),
            };
            var lines = new List<string[]>();
            using (var program = Process.Start(start))
            {
                string line;
                while ((line = program.StandardOutput.ReadLine()) != null)
                {
                    var words = line.Split('\t');
                    lines.Add(words);
                    if (onLine != null) onLine(words);
                }
                program.WaitForExit();
                if (program.ExitCode != 0)
                {
                    var error = lines.FirstOrDefault(w => w[0] == "error" && w.Length > 1);
                    throw new InvalidOperationException(error == null ? "The converter stopped early." : error[1]);
                }
            }
            return lines;
        }
    }
}
