using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Windows.Forms;

namespace BrainTumblerMultiplayer
{
    // Which copy of Psychonauts should multiplayer use? Opens when the game isn't found, when there are
    // several copies and none was chosen yet, and with --choose-game. The Linux and macOS windows
    // (setup_window.py and GameSetup.swift) have the same layout and words.
    class GameSetupForm : Form
    {
        const string SteamStore = "https://store.steampowered.com/app/3830/Psychonauts/";
        const string GogStore = "https://www.gog.com/en/game/psychonauts";
        const int W = 620, M = 20;

        readonly DoubleBufferedPanel banner = new DoubleBufferedPanel();
        readonly InfoBar status = new InfoBar();
        readonly List<CopyRow> rows = new List<CopyRow>();
        readonly SetupRow other = new SetupRow(), stores = new SetupRow();
        readonly Surface bottom = new Surface();
        readonly FluentButton choose = Theme.Button("Choose Folder...", false, Theme.GlyphFolder);
        readonly FluentButton play = Theme.Button("Play", true, Theme.GlyphPlay), quit = Theme.Button("Quit");
        List<GameCopy> copies;
        GameCopy picked;
        string selected;

        // The folder to play from, or null when the player closed the window
        public static string Choose(string current)
        {
            using (var form = new GameSetupForm(current))
                return form.ShowDialog() == DialogResult.OK ? form.selected : null;
        }

        GameSetupForm(string current)
        {
            Text = ProductInfo.Name;
            try { Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath); } catch (Exception) { }
            FormBorderStyle = FormBorderStyle.FixedSingle;
            MaximizeBox = false;
            StartPosition = FormStartPosition.CenterScreen;
            BackColor = Theme.Window;
            ForeColor = Theme.Text;
            Font = Theme.Body;
            AutoScaleMode = AutoScaleMode.None;
            DoubleBuffered = true;

            banner.Bounds = new Rectangle(Theme.S(M), Theme.S(M), Theme.S(W - 2 * M), Theme.S(96));
            banner.Paint += (o, e) => Banner.Paint(e.Graphics, banner.ClientRectangle, Theme.Window, ProductInfo.Kicker,
                "Choose Your Game", "Brain Tumbler plays from your own copy of Psychonauts.");
            status.Bounds = new Rectangle(Theme.S(M), 0, Theme.S(W - 2 * M), Theme.S(48));

            choose.Click += (o, e) => Browse();
            other.Add(choose);
            stores.Title = "Don't have it yet?";
            stores.Detail = "This window finds it once it's installed";
            var gog = Theme.Button("GOG");
            gog.AccessibleName = "Psychonauts on GOG's website";
            gog.Click += (o, e) => Open(GogStore);
            var steam = Theme.Button("Steam");
            steam.AccessibleName = "Psychonauts on Steam's website";
            steam.Click += (o, e) => Open(SteamStore);
            stores.Add(steam, gog);

            play.Click += (o, e) => { if (selected != null) DialogResult = DialogResult.OK; };
            quit.Click += (o, e) => DialogResult = DialogResult.Cancel;
            int right = Theme.S(W - M);
            foreach (var b in new[] { quit, play })
            {
                b.Size = new Size(Theme.S(120), Theme.S(32));
                b.Location = new Point(right - b.Width, Theme.S(16));
                right = b.Left - Theme.S(8);
            }
            bottom.Paint += (o, e) => { using (var p = new Pen(Theme.Divider)) e.Graphics.DrawLine(p, 0, 0, bottom.Width, 0); };
            bottom.Controls.AddRange(new Control[] { play, quit });
            Controls.AddRange(new Control[] { banner, status, other, stores, bottom });

            picked = GameFinder.At(current ?? "");
            selected = picked == null ? null : picked.Dir;
            LookForGame();
            Theme.Changed += OnThemeChanged;
        }

        // Keeps the player's choice while that copy is still there
        void LookForGame()
        {
            var found = GameFinder.FindAll();
            if (picked != null)
            {
                found.RemoveAll(c => SameDir(c.Dir, picked.Dir));
                if (GameFinder.At(picked.Dir) != null) found.Insert(0, picked);
            }
            if (copies != null && copies.Select(c => c.Dir).SequenceEqual(found.Select(c => c.Dir), StringComparer.OrdinalIgnoreCase))
                return;
            copies = found;
            if (!copies.Any(c => SameDir(c.Dir, selected)))
                selected = copies.Count > 0 ? copies[0].Dir : null;

            SuspendLayout();
            foreach (var row in rows) row.Dispose();
            rows.Clear();
            foreach (var copy in copies)
            {
                var row = new CopyRow(copy) { Checked = SameDir(copy.Dir, selected), TabIndex = rows.Count };
                row.Click += (o, e) => Select((CopyRow)o);
                row.DoubleClick += (o, e) => { Select((CopyRow)o); play.PerformClick(); };
                rows.Add(row);
                Controls.Add(row);
            }
            other.TabIndex = rows.Count;
            stores.TabIndex = rows.Count + 1;
            bottom.TabIndex = rows.Count + 2;
            other.Title = copies.Count > 0 ? "Somewhere else" : "Already installed?";
            other.Detail = "Choose the folder that has Psychonauts.exe in it";
            stores.Visible = copies.Count == 0;
            play.Enabled = selected != null;
            if (copies.Count > 1) Say("Choose the copy to use for multiplayer. You're only asked once.", Severity.Info);
            else if (copies.Count == 1) Say("Psychonauts is ready to play.", Severity.Success);
            else Say("Psychonauts wasn't found. If it's installed, choose its folder. If not, install it and come back here.", Severity.Warning);
            ResumeLayout();
            ActiveControl = selected != null ? play : choose;
        }

        static bool SameDir(string a, string b) { return string.Equals(a, b, StringComparison.OrdinalIgnoreCase); }

        void Say(string text, Severity severity)
        {
            status.Text = text;
            status.AccessibleName = text;
            status.Severity = severity;
            status.Fit();
            Arrange();
        }

        void Arrange()
        {
            int x = Theme.S(M), width = Theme.S(W - 2 * M), gap = Theme.S(16);
            status.Top = banner.Bottom + gap;
            int y = status.Bottom + gap;
            foreach (var row in rows)
            {
                row.Bounds = new Rectangle(x, y, width, Theme.S(64));
                y = row.Bottom + Theme.S(4);
            }
            other.Bounds = new Rectangle(x, y, width, Theme.S(64));
            y = other.Bottom;
            if (copies.Count == 0)
            {
                stores.Bounds = new Rectangle(x, y + Theme.S(4), width, Theme.S(64));
                y = stores.Bottom;
            }
            bottom.Bounds = new Rectangle(0, y + gap, Theme.S(W), Theme.S(64));
            ClientSize = new Size(Theme.S(W), bottom.Bottom);
        }

        void Select(CopyRow chosen)
        {
            foreach (var row in rows) row.Checked = row == chosen;
            selected = chosen.Copy.Dir;
        }

        void Browse()
        {
            var dir = FolderPicker.Select(this, "Choose your Psychonauts folder", selected);
            if (string.IsNullOrEmpty(dir)) return;
            var copy = GameFinder.Near(dir);
            if (copy == null)
            {
                Say("Psychonauts isn't in " + dir + ". Choose the folder that has the game in it.", Severity.Error);
                return;
            }
            picked = copy;
            selected = copy.Dir;
            copies = null;
            LookForGame();
        }

        void Open(string url)
        {
            try { using (Process.Start(new ProcessStartInfo(url) { UseShellExecute = true })) { } }
            catch (Exception ex) { MessageDialog.Show(this, Text, "Couldn't open " + url + ": " + ex.Message, Severity.Error); }
        }

        // Coming back from Steam, GOG or File Explorer is when a new install shows up
        protected override void OnActivated(EventArgs e)
        {
            base.OnActivated(e);
            LookForGame();
        }

        protected override void OnHandleCreated(EventArgs e)
        {
            base.OnHandleCreated(e);
            Theme.StyleFrame(this);
        }

        protected override bool ProcessCmdKey(ref Message msg, Keys keyData)
        {
            if (keyData == Keys.Escape)
            {
                DialogResult = DialogResult.Cancel;
                return true;
            }
            return base.ProcessCmdKey(ref msg, keyData);
        }

        protected override void WndProc(ref Message m)
        {
            base.WndProc(ref m);
            if ((m.Msg == 0x001A || m.Msg == 0x0015 || m.Msg == 0x031A || m.Msg == 0x0320) && IsHandleCreated)
                BeginInvoke(new Action(() => Theme.Reload()));
        }

        void OnThemeChanged()
        {
            BackColor = Theme.Window;
            ForeColor = Theme.Text;
            Theme.StyleFrame(this);
            Invalidate(true);
        }

        protected override void Dispose(bool disposing)
        {
            Theme.Changed -= OnThemeChanged;
            base.Dispose(disposing);
        }
    }

    // A card with a title, a line under it, and buttons on the right
    class SetupRow : Surface
    {
        public string Title = "", Detail = "";
        int right;

        public SetupRow() { IsCard = true; }

        public void Add(params FluentButton[] buttons)
        {
            foreach (var b in buttons)
            {
                b.Fit(88);
                b.Size = new Size(Theme.S(b.Width), Theme.S(b.Height));
                Controls.Add(b);
            }
        }

        protected override void OnLayout(LayoutEventArgs e)
        {
            base.OnLayout(e);
            right = Width - Theme.S(16);
            foreach (var b in Controls.Cast<Control>().Reverse())
            {
                b.Location = new Point(right - b.Width, (Height - b.Height) / 2);
                right = b.Left - Theme.S(8);
            }
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            base.OnPaint(e);
            Words(e.Graphics, Title, Detail, new Rectangle(Theme.S(16), 0, right - Theme.S(16), Height), TextFormatFlags.EndEllipsis);
        }

        public static void Words(Graphics g, string title, string detail, Rectangle r, TextFormatFlags trim)
        {
            var flags = TextFormatFlags.NoPrefix | TextFormatFlags.SingleLine | trim;
            int titleH = TextRenderer.MeasureText("Ag", Theme.Body).Height, detailH = TextRenderer.MeasureText("Ag", Theme.Caption).Height;
            int y = r.Y + (r.Height - titleH - detailH) / 2;
            TextRenderer.DrawText(g, title, Theme.Body, new Rectangle(r.X, y, r.Width, titleH), Theme.Text, flags);
            TextRenderer.DrawText(g, detail, Theme.Caption, new Rectangle(r.X, y + titleH, r.Width, detailH), Theme.TextSecondary, flags);
        }
    }

    // One copy of the game, chosen like a radio button
    class CopyRow : FluentControl
    {
        public readonly GameCopy Copy;
        bool isChecked;

        public CopyRow(GameCopy copy)
        {
            Copy = copy;
            Text = copy.Store.StartsWith("PC CD", StringComparison.Ordinal) ? "Psychonauts · " + copy.Store :
                copy.Store.Length > 0 ? "Psychonauts on " + copy.Store : "Psychonauts";
            AccessibleRole = AccessibleRole.RadioButton;
            AccessibleName = Text + ", " + copy.Dir;
        }

        public bool Checked
        {
            get { return isChecked; }
            set
            {
                if (isChecked == value) return;
                isChecked = value;
                Invalidate();
                if (IsHandleCreated) AccessibilityNotifyClients(AccessibleEvents.StateChange, -1);
            }
        }

        protected override AccessibleObject CreateAccessibilityInstance() { return new Radio(this); }

        sealed class Radio : ControlAccessibleObject
        {
            readonly CopyRow row;
            public Radio(CopyRow owner) : base(owner) { row = owner; }
            public override AccessibleStates State { get { return base.State | (row.Checked ? AccessibleStates.Checked : AccessibleStates.None); } }
            public override string DefaultAction { get { return "Choose"; } }
            public override void DoDefaultAction() { row.OnClick(EventArgs.Empty); }
        }

        protected override void OnKeyDown(KeyEventArgs e)
        {
            if (e.KeyCode == Keys.Space || e.KeyCode == Keys.Enter) OnClick(EventArgs.Empty);
            base.OnKeyDown(e);
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            var g = e.Graphics;
            Theme.Surface(g, ClientRectangle, Theme.ControlRadius, Hover ? Theme.CardLit : Theme.Card, Checked ? Theme.Accent : Theme.CardStroke);
            int size = Theme.S(20);
            var ring = new RectangleF(Theme.S(16), (Height - size) / 2f, size, size);
            Theme.Surface(g, ring, size / 2f, Checked ? Theme.Accent : Theme.SwitchOff, Checked ? Theme.Accent : Theme.StrongStroke);
            if (Checked)
            {
                float dot = size * 0.4f, inset = (size - dot) / 2f;
                Theme.Surface(g, new RectangleF(ring.X + inset, ring.Y + inset, dot, dot), dot / 2f, Theme.OnAccent, null);
            }
            int x = Theme.S(52);
            string detail = Copy.Dir;
            if (Copy.Store == "PC CD (unpatched)")
                detail += " (patch 1.04 missing, Disc 1 required)";
            else if (Copy.Store == "PC CD (1.04)")
                detail += " (Disc 1 required)";
            SetupRow.Words(g, Text, detail, new Rectangle(x, 0, Width - x - Theme.S(16), Height), TextFormatFlags.PathEllipsis);
            if (ShowFocus) Theme.FocusRing(g, ClientRectangle);
        }
    }
}
