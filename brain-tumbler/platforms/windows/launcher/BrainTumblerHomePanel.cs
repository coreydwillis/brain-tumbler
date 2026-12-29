using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Windows.Forms;

namespace BrainTumbler
{
    /// <summary>
    /// The front page. It's built from the same banner, cards and controls as the settings pages, with
    /// Theme.S() for every dimension so nothing clips at 100% to 200% display scaling.
    /// </summary>
    class BrainTumblerHomePanel : Panel
    {
        static readonly Color StatusGreen = Color.FromArgb(0x22, 0xc5, 0x5e);
        static readonly Color StatusAmber = Color.FromArgb(0xf5, 0x9e, 0x0b);

        public event Action MultiplayerClicked;
        public event Action SettingsClicked;
        public event Action HostClicked;
        public event Action JoinClicked;
        public event Action ChangeGameCopyClicked;
        public event Action UpdateClicked;
        public event Action WhatsNewClicked;
        public event Action<Control> MenuClicked;

        const string MultiplayerBadge = "Online & LAN";
        string statusTitle = "Ready to play";
        string statusSubtitle = "Checking your Psychonauts copy...";
        bool statusReady = false;
        string gameStatus; // while the game starts or runs
        readonly Timer spinner = new Timer { Interval = 50 };

        // Computed DPI-scaled layout rectangles
        Rectangle rectBanner;
        Rectangle rectStatus;

        readonly FluentButton btnMenu = Theme.Button("Menu", false, Theme.GlyphChevronDown).Fit(90);
        readonly HomeRow btnJoin = new HomeRow("Join a Game", "Find a room online or on your network", Theme.GlyphGlobe, false);
        readonly HomeRow btnHost = new HomeRow("Host a Game", "Set up your room, then start it", Theme.GlyphPeople, true);
        readonly HomeRow btnSettings = new HomeRow("Settings", "Display, controls, gameplay and fixes", Theme.GlyphSettings, true);
        readonly LaunchButton btnMulti;
        readonly FluentButton btnChangeCopy;
        readonly InfoBar updateBar = new InfoBar { Severity = Severity.Info, Visible = false };
        readonly FluentButton btnUpdate = Theme.Button("Update Now", true, Theme.GlyphDownload);
        readonly FluentButton btnWhatsNew = Theme.Button("What's New");
        bool updateShown, updateInstalls;

        public BrainTumblerHomePanel()
        {
            DoubleBuffered = true;
            SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.UserPaint | ControlStyles.ResizeRedraw | ControlStyles.OptimizedDoubleBuffer, true);
            BackColor = Theme.Window;

            btnMulti = new LaunchButton("Launch", "Play single player, multiplayer or the museum")
            {
                AccessibleName = "Launch Psychonauts",
                TabIndex = 0,
            };
            btnMulti.Click += (o, e) => { if (MultiplayerClicked != null) MultiplayerClicked(); };

            btnJoin.TabIndex = 1;
            btnJoin.Badge = MultiplayerBadge;
            btnJoin.Click += (o, e) => { if (JoinClicked != null) JoinClicked(); };
            btnHost.TabIndex = 2;
            btnHost.Click += (o, e) => { if (HostClicked != null) HostClicked(); };
            btnSettings.TabIndex = 3;
            btnSettings.Click += (o, e) => { if (SettingsClicked != null) SettingsClicked(); };

            btnChangeCopy = Theme.Button("Choose Game", false).Fit(132);
            btnChangeCopy.AccessibleName = "Choose Game";
            btnChangeCopy.TabIndex = 4;
            btnChangeCopy.Click += (o, e) => { if (ChangeGameCopyClicked != null) ChangeGameCopyClicked(); };

            btnUpdate.TabIndex = 1;
            btnUpdate.Click += (o, e) => { if (UpdateClicked != null) UpdateClicked(); };
            btnWhatsNew.TabIndex = 0;
            btnWhatsNew.AccessibleName = "What's New";
            btnWhatsNew.Click += (o, e) => { if (WhatsNewClicked != null) WhatsNewClicked(); };
            updateBar.Controls.Add(btnWhatsNew);
            updateBar.Controls.Add(btnUpdate);
            updateBar.TabIndex = 5;

            btnMenu.AccessibleName = "Launcher menu";
            btnMenu.TabIndex = 6;
            btnMenu.Click += (o, e) => { if (MenuClicked != null) MenuClicked(btnMenu); };

            Controls.Add(btnMenu);
            Controls.Add(updateBar);
            Controls.Add(btnMulti);
            Controls.Add(btnJoin);
            Controls.Add(btnHost);
            Controls.Add(btnSettings);
            Controls.Add(btnChangeCopy);
            spinner.Tick += (o, e) => { btnMulti.Spin(); };
            LayoutChildren();
        }

        public void SetStatus(string title, string subtitle, bool ready = true)
        {
            statusTitle = title ?? "";
            statusSubtitle = subtitle ?? "";
            statusReady = ready;
            Invalidate();
        }

        // How many people are playing online, or null when that isn't known
        public void SetOnlinePlayers(int? players)
        {
            btnJoin.Badge = players == null ? MultiplayerBadge : OnlinePlayers.Label(players.Value);
            btnJoin.AccessibleDescription = btnJoin.Badge;
        }

        // The notice above the Launch button. `installs` is false when the button opens the release page instead.
        public void SetUpdate(string message, string button, bool enabled, bool installs)
        {
            updateShown = true;
            updateBar.Text = message;
            btnUpdate.Text = button;
            btnUpdate.AccessibleName = button;
            btnUpdate.Enabled = enabled;
            btnWhatsNew.Visible = updateInstalls = installs;
            updateBar.Visible = true;
            updateBar.Invalidate();
            btnUpdate.Invalidate();
            LayoutChildren();
        }

        // Shows on Launch that the game is starting or running, and locks it and the multiplayer rows
        public void SetGameState(bool multiplayer, string badge, string status, bool spin)
        {
            gameStatus = status;
            btnMulti.Busy = badge;
            btnMulti.Spinning = spin;
            btnMulti.Enabled = false;
            btnJoin.Enabled = false;
            btnHost.Enabled = false;
            spinner.Enabled = spin;
            Refresh(); // now, because starting the game keeps this window busy for a moment
        }

        public void ClearGameState()
        {
            gameStatus = null;
            btnMulti.Busy = null;
            btnMulti.Spinning = false;
            btnMulti.Enabled = true;
            btnJoin.Enabled = true;
            btnHost.Enabled = true;
            spinner.Stop();
            Refresh();
        }

        public void HideUpdate()
        {
            updateShown = false;
            updateBar.Visible = false;
            LayoutChildren();
        }

        protected override void Dispose(bool disposing)
        {
            if (disposing) spinner.Dispose();
            base.Dispose(disposing);
        }

        protected override void ScaleControl(SizeF factor, BoundsSpecified specified)
        {
            // Do not let WinForms scale our child buttons independently of our DPI layout pass.
            LayoutChildren();
        }

        protected override void OnLayout(LayoutEventArgs levent)
        {
            base.OnLayout(levent);
            LayoutChildren();
        }

        protected override void OnResize(EventArgs e)
        {
            base.OnResize(e);
            LayoutChildren();
        }

        void LayoutChildren()
        {
            if (Width <= 0 || Height <= 0 || btnMulti == null) return;

            // The banner sits where it does on the settings pages
            int side = Theme.S(16);
            rectBanner = new Rectangle(side, Theme.S(14), Math.Max(10, Width - side * 2), Theme.S(84));
            btnMenu.Bounds = new Rectangle(rectBanner.Right - Theme.S(btnMenu.Fit(90).Width) - Theme.S(12),
                rectBanner.Y + Theme.S(24), Theme.S(btnMenu.Fit(90).Width), Theme.S(32));

            int columnW = Math.Min(Theme.S(640), Math.Max(Theme.S(360), Width - Theme.S(64)));
            int x = (Width - columnW) / 2;
            int top = rectBanner.Bottom + Theme.S(12);
            if (updateShown)
            {
                updateBar.SetBounds(x, top, columnW, updateBar.Height);
                int buttonH = Theme.S(32);
                int updateW = Theme.S(btnUpdate.Fit(126).Width);
                btnUpdate.Bounds = new Rectangle(updateBar.Width - updateW - Theme.S(10), btnUpdate.Top, updateW, buttonH);
                int newsW = Theme.S(btnWhatsNew.Fit(104).Width);
                // Hidden, it takes no room from the text
                int newsLeft = updateInstalls ? btnUpdate.Left - newsW - Theme.S(8) : btnUpdate.Left;
                btnWhatsNew.Bounds = new Rectangle(newsLeft, btnWhatsNew.Top, newsW, buttonH);
                updateBar.Fit();
                top = updateBar.Bottom + Theme.S(12);
            }

            // A short window gets lower rows, so that everything still fits
            int room = Height - top - Theme.S(12);
            bool compact = room < Theme.S(390);
            int launchH = Theme.S(compact ? 72 : 88), rowH = Theme.S(compact ? 54 : 60), statusH = Theme.S(compact ? 64 : 72);
            int gap = Theme.S(compact ? 10 : 16), rowGap = Theme.S(4);
            int blockH = launchH + rowH * 3 + rowGap * 2 + statusH + gap * 2;
            int y = top + Math.Max(0, (room - blockH) / 2);

            btnMulti.Bounds = new Rectangle(x, y, columnW, launchH);
            y += launchH + gap;
            foreach (var row in new[] { btnJoin, btnHost, btnSettings })
            {
                row.Bounds = new Rectangle(x, y, columnW, rowH);
                y += rowH + rowGap;
            }
            rectStatus = new Rectangle(x, y - rowGap + gap, columnW, statusH);

            int changeW = Theme.S(136);
            int changeH = Theme.S(32);
            btnChangeCopy.Bounds = new Rectangle(
                rectStatus.Right - changeW - Theme.S(16),
                rectStatus.Y + (rectStatus.Height - changeH) / 2,
                changeW,
                changeH
            );
            Invalidate();
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            base.OnPaint(e);
            if (ClientRectangle.Width <= 0 || ClientRectangle.Height <= 0) return;

            var g = e.Graphics;
            // This also clears the page
            Banner.Paint(g, rectBanner, Theme.Window, ProductInfo.Kicker, ProductInfo.Name,
                "Launcher and multiplayer for Psychonauts - v" + ProductInfo.Version);
            g.SmoothingMode = SmoothingMode.AntiAlias;

            Theme.Surface(g, rectStatus, Theme.ControlRadius, Theme.Card, Theme.CardStroke);

            int dotSize = Theme.S(10);
            int dotX = rectStatus.X + Theme.S(19);
            int dotY = rectStatus.Y + (rectStatus.Height - dotSize) / 2;
            using (var dot = new SolidBrush(statusReady ? StatusGreen : StatusAmber))
                g.FillEllipse(dot, dotX, dotY, dotSize, dotSize);

            var flags = TextFormatFlags.Left | TextFormatFlags.EndEllipsis | TextFormatFlags.NoPrefix | TextFormatFlags.SingleLine;
            int textX = rectStatus.X + Theme.S(44);
            int textW = Math.Max(Theme.S(100), btnChangeCopy.Left - textX - Theme.S(16));
            int titleH = TextRenderer.MeasureText("Ag", Theme.BodyStrong).Height;
            int subH = TextRenderer.MeasureText("Ag", Theme.Caption).Height;
            int y = rectStatus.Y + (rectStatus.Height - titleH - subH - Theme.S(2)) / 2;
            TextRenderer.DrawText(g, gameStatus ?? statusTitle, Theme.BodyStrong, new Rectangle(textX, y, textW, titleH), Theme.Text, flags);
            TextRenderer.DrawText(g, statusSubtitle, Theme.Caption, new Rectangle(textX, y + titleH + Theme.S(2), textW, subH), Theme.TextSecondary, flags);
        }

        // A card that does something or opens a page, laid out like a row on the settings pages
        class HomeRow : FluentControl
        {
            readonly string subtitle, glyph;
            readonly bool chevron;
            string badge;

            public HomeRow(string title, string subtitle, string glyph, bool chevron)
            {
                this.subtitle = subtitle;
                this.glyph = glyph;
                this.chevron = chevron;
                Text = title;
                AccessibleName = title;
                AccessibleRole = AccessibleRole.PushButton;
                Cursor = Cursors.Hand;
            }

            public string Badge
            {
                get { return badge; }
                set { if (badge != value) { badge = value; Invalidate(); } }
            }

            protected override void OnKeyDown(KeyEventArgs e)
            {
                if (e.KeyCode == Keys.Enter || e.KeyCode == Keys.Space)
                    OnClick(EventArgs.Empty);
                base.OnKeyDown(e);
            }

            protected override void OnPaint(PaintEventArgs e)
            {
                var g = e.Graphics;
                var fill = Enabled && (Hover || Down) ? Theme.CardLit : Theme.Card;
                Theme.Surface(g, ClientRectangle, Theme.ControlRadius, fill, Theme.CardStroke);
                var ink = Enabled ? Theme.Text : Theme.TextDisabled;
                var soft = Enabled ? Theme.TextSecondary : Theme.TextDisabled;
                Theme.Glyph(g, glyph, Theme.Icon16, new Rectangle(Theme.S(12), 0, Theme.S(24), Height), ink);

                var flags = TextFormatFlags.Left | TextFormatFlags.EndEllipsis | TextFormatFlags.NoPrefix | TextFormatFlags.SingleLine;
                int right = Width - Theme.S(16);
                if (chevron)
                {
                    // ChevronRight
                    Theme.Glyph(g, "\uE76C", Theme.Icon12, new Rectangle(right - Theme.S(16), 0, Theme.S(16), Height), soft);
                    right -= Theme.S(24);
                }
                if (badge != null)
                {
                    var size = TextRenderer.MeasureText(g, badge, Theme.Caption, Size.Empty, TextFormatFlags.NoPrefix | TextFormatFlags.SingleLine);
                    var pill = new Rectangle(right - size.Width - Theme.S(16), (Height - size.Height - Theme.S(6)) / 2,
                        size.Width + Theme.S(16), size.Height + Theme.S(6));
                    Theme.Surface(g, pill, Theme.ControlRadius > 0 ? pill.Height / 2 : 0, Theme.Control, Theme.ControlStroke);
                    TextRenderer.DrawText(g, badge, Theme.Caption, pill, soft,
                        TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter | TextFormatFlags.NoPrefix | TextFormatFlags.SingleLine);
                    right = pill.Left - Theme.S(8);
                }

                int textX = Theme.S(48), textW = Math.Max(10, right - textX);
                int titleH = TextRenderer.MeasureText("Ag", Theme.Body).Height;
                int subH = TextRenderer.MeasureText("Ag", Theme.Caption).Height;
                int y = (Height - titleH - subH - Theme.S(2)) / 2;
                TextRenderer.DrawText(g, Text, Theme.Body, new Rectangle(textX, y, textW, titleH), ink, flags);
                TextRenderer.DrawText(g, subtitle, Theme.Caption, new Rectangle(textX, y + titleH + Theme.S(2), textW, subH), soft, flags);
                if (ShowFocus)
                    Theme.FocusRing(g, ClientRectangle);
            }
        }

        // The one main action. It's a real button, so Enter, Space and screen readers work.
        class LaunchButton : Button
        {
            static readonly Font PlayIcon = Theme.Icons(18f);
            readonly string heading, subtitle;
            bool isHovered, isPressed;
            float angle;

            public string Busy { get; set; } // replaces the heading while the game starts or runs
            public bool Spinning { get; set; }

            public LaunchButton(string heading, string subtitle)
            {
                this.heading = heading;
                this.subtitle = subtitle;
                Text = heading;
                FlatStyle = FlatStyle.Flat;
                FlatAppearance.BorderSize = 0;
                Cursor = Cursors.Hand;
                SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.UserPaint | ControlStyles.OptimizedDoubleBuffer, true);
                Theme.Changed += Invalidate;
            }

            protected override void Dispose(bool disposing)
            {
                Theme.Changed -= Invalidate;
                base.Dispose(disposing);
            }

            protected override void OnMouseEnter(EventArgs e) { base.OnMouseEnter(e); isHovered = true; Invalidate(); }
            protected override void OnMouseLeave(EventArgs e) { base.OnMouseLeave(e); isHovered = false; Invalidate(); }
            protected override void OnMouseDown(MouseEventArgs e) { isPressed = true; Invalidate(); base.OnMouseDown(e); }
            protected override void OnMouseUp(MouseEventArgs e) { isPressed = false; Invalidate(); base.OnMouseUp(e); }

            public void Spin()
            {
                if (!Spinning) return;
                angle = (angle + 18) % 360;
                Invalidate();
            }

            protected override void OnPaint(PaintEventArgs e)
            {
                if (Width <= 4 || Height <= 4) return;
                var g = e.Graphics;
                g.Clear(Theme.Window);

                bool off = !Enabled && Busy == null;
                var fill = off ? Theme.AccentDisabled : Busy != null ? Theme.Accent
                    : isPressed ? Theme.AccentPressed : isHovered ? Theme.AccentHover : Theme.Accent;
                var ink = off ? Theme.OnAccentDisabled : Theme.OnAccent;
                Theme.Surface(g, ClientRectangle, Theme.ControlRadius > 0 ? Theme.S(8) : 0, fill, null);

                var flags = TextFormatFlags.NoPrefix | TextFormatFlags.NoPadding | TextFormatFlags.SingleLine;
                string title = Busy ?? heading;
                var titleSize = TextRenderer.MeasureText(g, title, Theme.Title, Size.Empty, flags);
                var subSize = TextRenderer.MeasureText(g, subtitle, Theme.Body, Size.Empty, flags);
                int icon = Theme.S(28), space = Theme.S(16);
                int textW = Math.Min(Width - icon - space - Theme.S(32), Math.Max(titleSize.Width, subSize.Width));
                int x = (Width - icon - space - textW) / 2;
                int y = (Height - titleSize.Height - subSize.Height) / 2;

                if (Spinning)
                {
                    int ring = Theme.S(22);
                    var mode = g.SmoothingMode;
                    g.SmoothingMode = SmoothingMode.AntiAlias;
                    using (var pen = new Pen(ink, Theme.S(3)))
                        g.DrawArc(pen, x + (icon - ring) / 2, (Height - ring) / 2, ring, ring, angle, 270);
                    g.SmoothingMode = mode;
                }
                else
                    Theme.Glyph(g, Theme.GlyphPlay, PlayIcon, new Rectangle(x, 0, icon, Height), ink);

                int textX = x + icon + space;
                TextRenderer.DrawText(g, title, Theme.Title, new Rectangle(textX, y, textW, titleSize.Height), ink, flags);
                TextRenderer.DrawText(g, subtitle, Theme.Body, new Rectangle(textX, y + titleSize.Height, textW, subSize.Height), ink,
                    flags | TextFormatFlags.EndEllipsis);

                if (Focused && ShowFocusCues)
                    Theme.FocusRing(g, ClientRectangle);
            }
        }
    }
}
