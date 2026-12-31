using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Linq;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace BrainTumbler
{
    // The Cut Content tab: convert leftover levels from the player's own disc image, and play them
    partial class LauncherForm
    {
        const int CutContentPageIndex = 8;
        const string DiscHelp = "An .iso file of your own US copy. It's only read, never changed";

        readonly List<Control> cutLevelCards = new List<Control>();
        List<CutLevel> cutLevels = new List<CutLevel>();
        InkLabel lblDisc, lblCutLevel;
        FluentCombo cbCutLevel, cbPrototype;
        FluentButton btnAddPrototype;
        readonly List<Control> prototypeCards = new List<Control>();
        List<CutLevel> prototypes = new List<CutLevel>();
        string prototypeFolder;
        FluentButton btnMuseum, btnDisc, btnPlayCut, btnRemoveCut, btnPrototype;
        readonly WorkBar discBar = new WorkBar();
        bool cutContentBusy, changingCutLevels;
        string cutLevelGameDir;

        Surface BuildCutContentPage()
        {
            var page = NewPage();
            btnMuseum = HostingButton("Visit", false, () => PlayCutLevel(CutContent.Museum(cutLevels)));
            btnDisc = HostingButton("Choose...", false, ChooseDisc);
            btnPlayCut = HostingButton("Play Level", true, PlayPickedLevel);
            btnRemoveCut = HostingButton("Remove", false, RemoveCutLevels);
            btnPrototype = HostingButton("Choose...", false, ChoosePrototype);
            btnAddPrototype = HostingButton("Add Level", true, AddPrototype);
            MatchWidths(btnMuseum, btnDisc, btnPlayCut, btnRemoveCut, btnPrototype, btnAddPrototype);

            int y = AddHeading(page, "Museum", 4);
            y = AddNote(page, y, "Walk around the Main Lodge and read how Psychonauts changed between versions. Nothing is saved there.");
            AddRow(page, y, "Visit the Museum", "Starts single player in the museum. With the PS2 levels, its door to ActionLand is open", btnMuseum);
            y = AddHeading(page, "Levels From the PS2 Disc", y + 72);
            y = AddNote(page, y, "11 unfinished levels that only the PS2 disc has. Nothing is saved while you play one.");
            lblDisc = AddRow(page, y, "PS2 Disc Image", DiscHelp, btnDisc).Help;

            cbCutLevel = new FluentCombo { Width = 250 };
            cbCutLevel.SelectedIndexChanged += (o, e) => ShowCutLevel();
            var level = AddRow(page, y + 64, "Installed Level", "", cbCutLevel);
            lblCutLevel = level.Help;
            cutLevelCards.Add(level);
            cutLevelCards.Add(AddRow(page, y + 128, "Play Level", "Starts single player in this level, with your gameplay options", btnPlayCut));
            cutLevelCards.Add(AddRow(page, y + 192, "Remove Levels", "Removes installed PS2 and Xbox levels that Brain Tumbler still owns", btnRemoveCut));
            y = AddHeading(page, "Xbox Prototypes", y + 260);
            AddRow(page, y, "Prototype Folder", "Choose a folder containing your Xbox prototype image (.iso or .bin).", btnPrototype);
            cbPrototype = new FluentCombo { Width = 250 };
            prototypeCards.Add(AddRow(page, y + 64, "Prototype Level", "Choose a level to add to the game.", cbPrototype));
            prototypeCards.Add(AddRow(page, y + 128, "Add Level", "Prepares the selected level automatically.", btnAddPrototype));
            foreach (var card in prototypeCards) ShowRow(card, false);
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
                if (WorkOnCutLevels(gameDir => CutContent.Add(image, gameDir, (text, done) => OnUi(() => ShowDiscWork(text, done))),
                    "The levels are ready to play."))
                    ShowDiscWork("Reading the disc image...", null);
            }
        }

        void ChoosePrototype()
        {
            string folder = FolderPicker.Select(this, "Choose a Folder With One Xbox Prototype Image (.iso or .bin)");
            if (string.IsNullOrEmpty(folder)) return;
            prototypeFolder = null;
            prototypes.Clear();
            cbPrototype.Items.Clear();
            foreach (var card in prototypeCards) ShowRow(card, false);
            SetCutContentBusy(true);
            Task.Factory.StartNew(() =>
            {
                List<CutLevel> found = null;
                string error = null;
                try { found = CutContent.ScanPrototype(folder); }
                catch (Exception ex) { error = ex.Message; }
                OnUi(() =>
                {
                    SetCutContentBusy(false);
                    if (error != null) { MessageDialog.Show(this, "Xbox Prototypes", error, Severity.Error); return; }
                    prototypeFolder = folder;
                    prototypes = found.Where(level => level.About != "Scene conversion required").ToList();
                    cbPrototype.Items.Clear();
                    foreach (var level in prototypes) cbPrototype.Items.Add(level.Title);
                    if (prototypes.Count > 0) cbPrototype.SelectedIndex = 0;
                    foreach (var card in prototypeCards) ShowRow(card, prototypes.Count > 0);
                    if (prototypes.Count == 0)
                        MessageDialog.Show(this, "Xbox Prototypes", "No levels from this prototype can be added yet. Try the February 2005 prototype.", Severity.Info);
                    else if (prototypes.Count < found.Count)
                        statusLabel.Text = "Some levels from this prototype are not available yet.";
                });
            });
        }

        void AddPrototype()
        {
            int index = cbPrototype.SelectedIndex;
            if (string.IsNullOrEmpty(prototypeFolder) || index < 0 || index >= prototypes.Count) return;
            string folder = prototypeFolder, level = prototypes[index].Name;
            WorkOnCutLevels(game => CutContent.AddPrototype(folder, game, level),
                "The level was added to the level list.");
        }

        // The bar is only in the row while it's working, so that the text has the whole width at other times
        void ShowDiscWork(string text, float? done)
        {
            if (!changingCutLevels) return;
            discBar.Done = done;
            if (discBar.Parent == null)
            {
                discBar.Size = new Size(Theme.S(120), Theme.S(6));
                discBar.Location = new Point(btnDisc.Left - Theme.S(12) - discBar.Width, btnDisc.Top + (btnDisc.Height - discBar.Height) / 2);
                btnDisc.Parent.Controls.Add(discBar);
            }
            lblDisc.Text = text;
        }

        void RemoveCutLevels()
        {
            WorkOnCutLevels(CutContent.Remove, "The levels are out of the game folder.");
        }

        // Runs a task beside the window, then shows the levels that are there. Without a `done` text it's silent.
        // False if it can't start now.
        bool WorkOnCutLevels(Action<string> task, string done)
        {
            var gameDir = tbGameDir.Text.Trim();
            if (cutContentBusy) return false;
            if (done != null && (gameWatch.Enabled || GameRunning()))
            {
                MessageDialog.Show(this, "Cut Content", "Close Psychonauts first.", Severity.Info);
                return false;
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
                    if (discBar.Parent != null) discBar.Parent.Controls.Remove(discBar);
                    lblDisc.Text = DiscHelp;
                    ShowCutLevels(levels);
                    if (done == null) return;
                    if (error != null) MessageDialog.Show(this, "Cut Content", error, Severity.Error);
                    else statusLabel.Text = done;
                });
            });
            return true;
        }

        void SetCutContentBusy(bool busy)
        {
            cutContentBusy = busy;
            btnMuseum.Enabled = btnDisc.Enabled = btnPlayCut.Enabled = btnRemoveCut.Enabled = !busy;
            btnPrototype.Enabled = btnAddPrototype.Enabled = cbPrototype.Enabled = !busy;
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

    // A thin bar that fills up, or moves from side to side while nobody knows how much is left
    class WorkBar : Control
    {
        readonly Timer frames = new Timer { Interval = 30 };
        float? done;

        public WorkBar()
        {
            SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer |
                     ControlStyles.SupportsTransparentBackColor, true);
            SetStyle(ControlStyles.Selectable, false);
            BackColor = Color.Transparent;
            Anchor = AnchorStyles.Top | AnchorStyles.Right;
            AccessibleRole = AccessibleRole.ProgressBar;
            AccessibleName = "Converting the levels";
            frames.Tick += (o, e) => Invalidate();
        }

        public float? Done
        {
            set { done = value; Invalidate(); }
        }

        protected override void OnParentChanged(EventArgs e)
        {
            frames.Enabled = Parent != null;
            base.OnParentChanged(e);
        }

        protected override void Dispose(bool disposing)
        {
            if (disposing) frames.Dispose();
            base.Dispose(disposing);
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            e.Graphics.SmoothingMode = SmoothingMode.AntiAlias;
            var track = new RectangleF(0, 0, Width - 1, Height - 1);
            Theme.Surface(e.Graphics, track, track.Height / 2, Theme.SwitchOff, Theme.StrongStroke);
            float width = track.Width * (done ?? 0.3f), left = 0;
            if (done == null)
                left = (track.Width - width) * (float)(0.5 - 0.5 * Math.Cos(Environment.TickCount % 2000 * Math.PI / 1000));
            Theme.Surface(e.Graphics, new RectangleF(left, 0, Math.Max(width, track.Height), track.Height), track.Height / 2, Theme.Accent, null);
        }
    }
}
