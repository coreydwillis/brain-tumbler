using System;
using System.Linq;
using System.Windows.Forms;

namespace PsychonautsLauncher
{
    static class LauncherProgram
    {
        [STAThread]
        static int Main(string[] args)
        {
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);

            var theme = Arg(args, "/theme=");
            if (theme != null)
            {
                Theme.Forced = theme.ToLowerInvariant();
                Theme.Reload();
            }

            string gameDir = Arg(args, "--game-dir=");
            if (gameDir == null)
            {
                for (int i = 0; i < args.Length - 1; i++)
                {
                    if (string.Equals(args[i], "--game-dir", StringComparison.OrdinalIgnoreCase))
                    {
                        gameDir = args[i + 1];
                        break;
                    }
                }
            }

            var form = new LauncherForm(gameDir);
            var snapshot = Arg(args, "/snapshot=");
            if (snapshot != null)
            {
                form.TopMost = true;
                form.Shown += (o, e) =>
                {
                    form.SaveSnapshots(snapshot);
                    form.Close();
                };
            }

            Application.Run(form);
            return 0;
        }

        static string Arg(string[] args, string prefix)
        {
            var a = args.FirstOrDefault(x => x.StartsWith(prefix, StringComparison.OrdinalIgnoreCase));
            return a == null ? null : a.Substring(prefix.Length).Trim('"');
        }
    }
}
