using System;
using System.Linq;
using System.Windows.Forms;

namespace PsyCoopDX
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

            var theme = Arg(args, "/theme=");
            if (theme != null)
            {
                Theme.Forced = theme.ToLowerInvariant();
                Theme.Reload();
            }

            string gameDir = Arg(args, "--game-dir=");
            string joinInvite = Arg(args, "--join=");
            for (int i = 0; i < args.Length; i++)
            {
                if (string.Equals(args[i], "--game-dir", StringComparison.OrdinalIgnoreCase) && i + 1 < args.Length)
                    gameDir = args[++i];
                else if (string.Equals(args[i], "--join", StringComparison.OrdinalIgnoreCase) && i + 1 < args.Length)
                    joinInvite = args[++i];
                else if (DiscordJoin.IsDiscordLaunchArg(args[i]))
                    continue; // Discord started us for a Join; the invite arrives on Discord's pipe
                else if (joinInvite == null && !args[i].StartsWith("/") && !args[i].StartsWith("-"))
                    joinInvite = args[i];
            }

            LauncherForm.AutomaticChecks = !args.Any(a => a.StartsWith("/snapshot=", StringComparison.OrdinalIgnoreCase)
                || string.Equals(a, "--navigation-test", StringComparison.OrdinalIgnoreCase));

            // Without --launcher, PsyCoopDX starts the game on its own multiplayer menu, after any
            // update the player wants. A psycoop:// link or --join goes to the game too, which joins it
            // from the menu. A join from Discord still opens the window, because its invite arrives later
            // on Discord's pipe.
            bool window = !LauncherForm.AutomaticChecks
                || args.Any(a => string.Equals(a, "--launcher", StringComparison.OrdinalIgnoreCase) || DiscordJoin.IsDiscordLaunchArg(a));
            string startError = null;
            if (!window)
            {
                if (Starter.UpdateIfWanted()) return 0;
                using (var hidden = new LauncherForm(null, gameDir))
                    startError = hidden.StartInGameMenu(joinInvite);
                if (startError == null) return 0;
            }

            var form = new LauncherForm(joinInvite, gameDir);
            if (startError != null)
                form.Shown += (o, e) => MessageDialog.Show(form, ProductInfo.Name,
                    "Couldn't start Psychonauts: " + startError + "\n\nCheck the game folder here, then choose In-Game Menu.", Severity.Warning);
            int exitCode = 0;
            if (args.Any(a => string.Equals(a, "--navigation-test", StringComparison.OrdinalIgnoreCase)))
            {
                form.Shown += (o, e) =>
                {
                    try { form.VerifyNavigation(); }
                    catch (Exception ex) { Console.Error.WriteLine(ex); exitCode = 1; }
                    form.Close();
                };
                Application.Run(form);
                return exitCode;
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
