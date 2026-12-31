using System;
using System.Linq;
using System.Windows.Forms;

namespace BrainTumbler
{
    static class LauncherProgram
    {
        [STAThread]
        static int Main(string[] args)
        {
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            Application.SetUnhandledExceptionMode(UnhandledExceptionMode.CatchException);
            Application.ThreadException += (o, e) =>
            {
                try { MessageDialog.Show(Form.ActiveForm, ProductInfo.Name, e.Exception.Message, Severity.Error); }
                catch (Exception) { }
            };

            if (args.Length > 0 && args[0] == "--pc-cd-patch-worker")
                return PcCdPatch.RunWorker(args);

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

            LauncherForm.AutomaticChecks = !args.Any(a => a.StartsWith("/snapshot=", StringComparison.OrdinalIgnoreCase)
                || string.Equals(a, "--navigation-test", StringComparison.OrdinalIgnoreCase));
            var form = new LauncherForm(gameDir);
            int exitCode = 0;
            if (args.Any(a => string.Equals(a, "--navigation-test", StringComparison.OrdinalIgnoreCase)))
            {
                form.Shown += (o, e) =>
                {
                    try { form.VerifyNavigation(); form.VerifyLayout(); }
                    catch (Exception ex) { Console.Error.WriteLine(ex); exitCode = 1; }
                    form.Close();
                };
                Application.Run(form);
                return exitCode;
            }
            var homeSnap = Arg(args, "/snapshot-home=");
            if (homeSnap != null)
            {
                form.TopMost = true;
                form.Shown += (o, e) =>
                {
                    form.SaveHomeSnapshot(homeSnap);
                    form.Close();
                };
            }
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
