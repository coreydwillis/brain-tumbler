using System;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Windows.Forms;

namespace PsyCoopDX
{
    // PsyCoopDX.exe has no window of its own, except to ask where the game is (GameSetupForm). It
    // installs an update if the player wants one, then starts Psychonauts on its multiplayer menu,
    // where hosting, joining and every setting live (docs/in-game-menu.md). docs/launcher-to-game.md
    // lists where the old launcher's options went.
    static class LauncherProgram
    {
        [STAThread]
        static int Main(string[] args)
        {
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);

            string gameDir = Arg(args, "--game-dir=");
            string joinInvite = Arg(args, "--join=");
            string serverFile = Arg(args, "--server=");
            string hostFile = Arg(args, "--host="); // a setup exported from Brain Tumbler
            bool discordLaunch = false, chooseGame = false;
            for (int i = 0; i < args.Length; i++)
            {
                if (string.Equals(args[i], "--game-dir", StringComparison.OrdinalIgnoreCase) && i + 1 < args.Length)
                    gameDir = args[++i];
                else if (string.Equals(args[i], "--join", StringComparison.OrdinalIgnoreCase) && i + 1 < args.Length)
                    joinInvite = args[++i];
                else if (string.Equals(args[i], "--host", StringComparison.OrdinalIgnoreCase) && i + 1 < args.Length)
                    hostFile = args[++i];
                else if (string.Equals(args[i], "--server", StringComparison.OrdinalIgnoreCase))
                    serverFile = i + 1 < args.Length && !args[i + 1].StartsWith("-") ? args[++i] : Starter.DefaultServerFile;
                else if (string.Equals(args[i], "--choose-game", StringComparison.OrdinalIgnoreCase))
                    chooseGame = true;
                else if (DiscordJoin.IsDiscordLaunchArg(args[i]))
                    discordLaunch = true; // Discord started us for a Join; the invite arrives on Discord's pipe
                else if (joinInvite == null && !args[i].StartsWith("/") && !args[i].StartsWith("-"))
                    joinInvite = args[i];
            }

            if (serverFile != null) return RunServer(serverFile, gameDir);
            if (Starter.IsMenuLink(joinInvite)) joinInvite = null;
            if (hostFile != null)
            {
                if (Starter.IsGameRunning())
                {
                    MessageDialog.Show(null, ProductInfo.Name, "Psychonauts is already running. Close it first.", Severity.Warning);
                    return 1;
                }
                joinInvite = null;
                Environment.SetEnvironmentVariable("PSYCOOP_HOST_FILE", Path.GetFullPath(hostFile)); // the game reads it
            }

            // Discord starts PsyCoopDX through this link when a friend presses Join
            DiscordJoin.RegisterLaunchHandler();
            Starter.RegisterInviteLinks();
            if (discordLaunch && joinInvite == null)
                joinInvite = Starter.WaitForDiscordInvite(TimeSpan.FromSeconds(15));

            // No invite came, and a running game hears about the Join from Discord itself
            if (discordLaunch && joinInvite == null && Starter.IsGameRunning()) return 0;
            if (joinInvite != null)
            {
                var given = Starter.GiveToRunningGame(joinInvite);
                if (given != null)
                {
                    if (given.Length == 0) return 0;
                    MessageDialog.Show(null, ProductInfo.Name, given, Severity.Warning);
                    return 1;
                }
            }

            // Holding Shift while opening PsyCoopDX asks again, like --choose-game
            if (joinInvite == null && !discordLaunch && GetAsyncKeyState(0x10) < 0) chooseGame = true;
            var chosen = Starter.GameDir(gameDir, chooseGame);
            if (chosen == null) return 1;

            // An update restarts PsyCoopDX without these arguments, so a start that joins a room or names
            // a folder skips it this time. The next plain start installs it.
            // Inside Brain Tumbler, Brain Tumbler's own updates include multiplayer.
            if (Starter.IsPartOfBrainTumbler()) Starter.ForgetUpdateStatus();
            bool checkUpdates = !Starter.IsPartOfBrainTumbler() && joinInvite == null && hostFile == null && !discordLaunch && string.IsNullOrEmpty(gameDir);
            if (checkUpdates && Starter.UpdateIfWanted()) return 0;
            Environment.SetEnvironmentVariable("PSYCOOP_UPDATE_CHECKED", checkUpdates ? "1" : "0");
            var error = Starter.StartGame(chosen, joinInvite);
            if (error == null) return 0;
            MessageDialog.Show(null, ProductInfo.Name, "Couldn't start Psychonauts: " + error, Severity.Error);
            return 1;
        }

        // A dedicated server (docs/dedicated-server.md). Stays until the game closes.
        static int RunServer(string file, string gameDir)
        {
            string error;
            if (Starter.IsGameRunning())
                error = "Psychonauts is already running. Close it first.";
            else
            {
                var settings = Starter.ReadServerFile(file);
                string named;
                if (string.IsNullOrEmpty(gameDir) && settings.TryGetValue("game_dir", out named)) gameDir = named;
                var chosen = Starter.GameDir(gameDir, false);
                if (chosen == null) return 1;
                error = Starter.RunServer(chosen, file, settings);
            }
            if (error == null) return 0;
            MessageDialog.Show(null, ProductInfo.Name, "Couldn't run the dedicated server: " + error, Severity.Error);
            return 1;
        }

        [DllImport("user32.dll")]
        static extern short GetAsyncKeyState(int key);

        static string Arg(string[] args, string prefix)
        {
            var a = args.FirstOrDefault(x => x.StartsWith(prefix, StringComparison.OrdinalIgnoreCase));
            return a == null ? null : a.Substring(prefix.Length).Trim('"');
        }
    }
}
