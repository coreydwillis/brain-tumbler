// Runs ProblemReport.cs on tests/problem-report.json. tests/test_problem_report.py builds and starts it.
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;

namespace BrainTumbler
{
    // What ProblemReport.cs needs from the rest of the launcher
    static class ProductInfo { public const string Version = "test"; }
    static class WindowsErrors { public static string Read(string program) { return ""; } }
    static class LauncherCore
    {
        public const string ConfigPath = "";
        public static string DisplaySettingsPath(string gameDir) { return gameDir; }
        public static bool IsValidGameDir(string gameDir) { return false; }
    }

    static class ReadReport
    {
        static IEnumerable<KeyValuePair<string, string>> Pairs(IDictionary<string, object> example, string name)
        {
            return MiniJson.List(example, name).Cast<IList<object>>().Select(p => new KeyValuePair<string, string>((string)p[0], (string)p[1]));
        }

        static void Main(string[] args)
        {
            var example = (IDictionary<string, object>)MiniJson.Parse(File.ReadAllText(args[0], Encoding.UTF8));
            var home = MiniJson.Str(example, "home");
            var results = Pairs(example, "clean").Select(p => (object)ProblemReport.Clean(p.Key, home)).ToList();
            results.Add(ProblemReport.WithoutNames(MiniJson.Str(example, "log")));
            results.Add(ProblemReport.LastLines(MiniJson.Str(example, "long"), 3));
            results.Add(ProblemReport.ChangedSettings(MiniJson.Dict(example, "config")));
            results.Add(ProblemReport.ChangedSettings(new Dictionary<string, object>()));
            results.Add(ProblemReport.Compose(Pairs(example, "facts"), Pairs(example, "sections"), home));
            File.WriteAllText(args[1], MiniJson.Write(results), new UTF8Encoding(false));
        }
    }
}
