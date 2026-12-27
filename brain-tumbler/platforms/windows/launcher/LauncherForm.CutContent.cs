using System;
using System.Collections.Generic;
using System.Drawing;
using System.Linq;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace BrainTumbler
{
    // The Cut Content tab: convert leftover levels from the player's own disc image, and play them
    partial class LauncherForm
    {
        const int CutContentPageIndex = 7;
        const string DiscHelp = "An .iso file of your own US copy. It's only read, never changed";

        readonly List<Control> cutLevelCards = new List<Control>();
        List<CutLevel> cutLevels = new List<CutLevel>();
        InkLabel lblDisc, lblCutLevel;
        FluentCombo cbCutLevel;
        FluentButton btnMuseum, btnDisc, btnPlayCut, btnRemoveCut;
        bool cutContentBusy, changingCutLevels;
        string cutLevelGameDir;

        Surface BuildCutContentPage()
        {
            var page = NewPage();
            btnMuseum = HostingButton("Visit", false, () => PlayCutLevel(CutContent.Museum(cutLevels)));
            btnDisc = HostingButton("Choose...", false, ChooseDisc);
            btnPlayCut = HostingButton("Play Level", true, PlayPickedLevel);
            btnRemoveCut = HostingButton("Remove", false, RemoveCutLevels);
            MatchWidths(btnMuseum, btnDisc, btnPlayCut, btnRemoveCut);

            int y = AddHeading(page, "Museum", 4);
            y = AddNote(page, y, "Walk around the Main Lodge and read how Psychonauts changed between versions. Nothing is saved there.");
            AddRow(page, y, "Visit the Museum", "Starts single player in the museum. With the PS2 levels, its door to ActionLand is open", btnMuseum);
            y = AddHeading(page, "Levels From the PS2 Disc", y + 72);
            y = AddNote(page, y, "11 unfinished levels that only the PS2 disc has. Nothing is saved while you play one.");
            lblDisc = AddRow(page, y, "PS2 Disc Image", DiscHelp, btnDisc).Help;

            cbCutLevel = new FluentCombo { Width = 250 };
            cbCutLevel.SelectedIndexChanged += (o, e) => ShowCutLevel();
            var level = AddRow(page, y + 64, "Level", "", cbCutLevel);
            lblCutLevel = level.Help;
            cutLevelCards.Add(level);
            cutLevelCards.Add(AddRow(page, y + 128, "Play Level", "Starts single player in this level, with your gameplay options", btnPlayCut));
            cutLevelCards.Add(AddRow(page, y + 192, "Remove Levels", "Takes the converted levels out of the game folder", btnRemoveCut));
            ShowCutLevels(cutLevels);
            return page;
        }

        void ShowCutLevels(List<CutLevel> levels)
        {
            if (!levels.Select(l => l.Name).SequenceEqual(cutLevels.Select(l => l.Name)))
            {
                cutLevels = levels;
                cbCutLevel.Items.Clear();
                foreach (var level in levels) cbCutLevel.Items.Add(level.Title);
                if (levels.Count > 0) cbCutLevel.SelectedIndex = 0;
            }
            foreach (var card in cutLevelCards) ShowRow(card, cutLevels.Count > 0);
            ShowCutLevel();
        }

        void ShowCutLevel()
        {
            int i = cbCutLevel.SelectedIndex;
            lblCutLevel.Text = i >= 0 && i < cutLevels.Count ? cutLevels[i].About.TrimEnd('.') : "";
        }

        // Stand-ins for tests and pictures, which have no disc image to convert
        static readonly List<CutLevel> SampleCutLevels = new List<CutLevel>
        {
            new CutLevel { Name = "actionland", Title = "ActionLand", About = "A gym for testing Raz's moves. The teleport pads use a new script." },
            new CutLevel { Name = "nila", Title = "Early Nightmares", About = "The largest one. Scenery only, because most of its scripts are gone." },
        };

        void WaitForCutLevels()
        {
            var wait = System.Diagnostics.Stopwatch.StartNew();
            while (cutContentBusy && wait.ElapsedMilliseconds < 10000) { Application.DoEvents(); System.Threading.Thread.Sleep(10); }
        }

        // Shows the levels that are in the game folder now
        void ReloadCutLevels()
        {
            if (!cutContentBusy) WorkOnCutLevels(gameDir => { }, null);
        }

        void ChooseDisc()
        {
            using (var dialog = new OpenFileDialog { Title = "Choose Your PS2 Disc Image", Filter = "Disc image (*.iso)|*.iso" })
            {
                if (dialog.ShowDialog(this) != DialogResult.OK) return;
                var image = dialog.FileName;
                lblDisc.Text = "Reading the disc image...";
                WorkOnCutLevels(gameDir => CutContent.Add(image, gameDir, text => OnUi(() => lblDisc.Text = text)), "The levels are ready to play.");
            }
        }

        void RemoveCutLevels()
        {
            WorkOnCutLevels(CutContent.Remove, "The levels are out of the game folder.");
        }

        // Runs a task beside the window, then shows the levels that are there. Without a `done` text it's silent.
        void WorkOnCutLevels(Action<string> task, string done)
        {
            var gameDir = tbGameDir.Text.Trim();
            if (cutContentBusy) return;
            if (done != null && (gameWatch.Enabled || GameRunning()))
            {
                lblDisc.Text = DiscHelp;
                MessageDialog.Show(this, "Cut Content", "Close Psychonauts first.", Severity.Info);
                return;
            }
            changingCutLevels = done != null;
            SetCutContentBusy(true);
            Task.Factory.StartNew(() =>
            {
                string error = null;
                var levels = new List<CutLevel>();
                try { task(gameDir); }
                catch (Exception ex) { error = ex.Message; }
                try { levels = CutContent.Levels(gameDir); }
                catch (Exception ex) { error = error ?? ex.Message; }
                OnUi(() =>
                {
                    changingCutLevels = false;
                    SetCutContentBusy(false);
                    lblDisc.Text = DiscHelp;
                    ShowCutLevels(levels);
                    if (done == null) return;
                    if (error != null) MessageDialog.Show(this, "Cut Content", error, Severity.Error);
                    else statusLabel.Text = done;
                });
            });
        }

        void SetCutContentBusy(bool busy)
        {
            cutContentBusy = busy;
            btnMuseum.Enabled = btnDisc.Enabled = btnPlayCut.Enabled = btnRemoveCut.Enabled = !busy;
        }

        void PlayPickedLevel()
        {
            int i = cbCutLevel.SelectedIndex;
            if (i >= 0 && i < cutLevels.Count) PlayCutLevel(cutLevels[i].Name);
        }

        void PlayCutLevel(string name)
        {
            if (gameWatch.Enabled || GameRunning())
            {
                MessageDialog.Show(this, "Cut Content", "Close Psychonauts first.", Severity.Info);
                return;
            }
            StartGame(false, () =>
            {
                cutLevelGameDir = tbGameDir.Text.Trim();
                if (LaunchGame(name)) return true;
                ForgetCutLevel();
                return false;
            });
        }

        // The game reads its settings file when it starts. The level is taken out again after that, so that
        // starting the game from Steam later opens the story.
        void ForgetCutLevel(bool reportFailure = true)
        {
            if (string.IsNullOrEmpty(cutLevelGameDir)) return;
            // Settings may now point to a different installation.
            try
            {
                LauncherCore.ForgetCutLevel(cutLevelGameDir);
                cutLevelGameDir = null;
            }
            catch (Exception ex)
            {
                // The watcher retries on each tick. Report a persistent error when it stops.
                if (reportFailure)
                    MessageDialog.Show(this, "Cut Content",
                        "Could not clear the selected level. Start Single Player from Brain Tumbler before opening the game from Steam or GOG.\n\n" + ex.Message,
                        Severity.Error);
            }
        }
    }
}
