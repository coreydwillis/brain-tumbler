using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Windows.Forms;

namespace BrainTumbler
{
    /// <summary>
    /// DPI-aware, properly proportioned Brain Tumbler home screen for Windows.
    /// Harmonized with the navy/gold/cyan Brain Tumbler icon, using Theme.S() for every
    /// dimension and TextRenderer.MeasureText(..., NoPrefix) so text and controls never
    /// clip or collide at 100%, 125%, 150%, or 200% Windows display scaling.
    /// </summary>
    class BrainTumblerHomePanel : Panel
    {
        // Native Fluent palette following Windows Light & Dark Theme seamlessly
        static readonly Color GoldTop = Color.FromArgb(0xf7, 0xc8, 0x4c);
        static readonly Color GoldBottom = Color.FromArgb(0xe0, 0x99, 0x1d);
        static readonly Color GoldInk = Color.FromArgb(0x1a, 0x12, 0x04);
        static readonly Color CyanTop = Color.FromArgb(0x62, 0xd6, 0xe8);
        static readonly Color CyanBottom = Color.FromArgb(0x2b, 0x9f, 0xb8);
        static readonly Color CyanInk = Color.FromArgb(0x05, 0x19, 0x1e);
        static readonly Color StatusGreen = Color.FromArgb(0x22, 0xc5, 0x5e);
        static readonly Color StatusAmber = Color.FromArgb(0xf5, 0x9e, 0x0b);

        public event Action SinglePlayerClicked;
        public event Action MultiplayerClicked;
        public event Action SettingsClicked;
        public event Action HostClicked;
        public event Action ChangeGameCopyClicked;
        public event Action UpdateClicked;
        public event Action WhatsNewClicked;

        const string MultiplayerBadge = "Online & LAN";
        string statusTitle = "Ready to play";
        string statusSubtitle = "Checking your Psychonauts copy...";
        bool statusReady = false;
        string gameStatus; // while the game starts or runs
        readonly Timer spinner = new Timer { Interval = 50 };
        Bitmap appIconBmp;

        // Computed DPI-scaled layout rectangles
        Rectangle rectHeader;
        Rectangle rectStatus;

        readonly FluentButton btnSettings;
        readonly FluentButton btnHost;
        readonly HeroCardButton btnSingle;
        readonly HeroCardButton btnMulti;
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
            try
            {
                var ic = Icon.ExtractAssociatedIcon(Application.ExecutablePath);
                if (ic != null) appIconBmp = ic.ToBitmap();
            }
            catch (Exception) { }

            btnSettings = Theme.Button("Settings", false, Theme.GlyphSettings).Fit(116);
            btnSettings.AccessibleName = "Settings";
            btnSettings.TabIndex = 0;
            btnSettings.Click += (o, e) => { if (SettingsClicked != null) SettingsClicked(); };

            btnHost = Theme.Button("Host a Game", false).Fit(116);
            btnHost.AccessibleName = "Host a Game";
            btnHost.TabIndex = 0;
            btnHost.Click += (o, e) => { if (HostClicked != null) HostClicked(); };

            btnSingle = new HeroCardButton(
                "Single Player",
                "Play the original story with your graphics, controls, and fixes",
                "Original Windows Version",
                GoldTop, GoldBottom, GoldInk, false)
            {
                AccessibleName = "Single Player - Play the original story",
                TabIndex = 1,
            };
            btnSingle.Click += (o, e) => { if (SinglePlayerClicked != null) SinglePlayerClicked(); };

            btnMulti = new HeroCardButton(
                "Multiplayer",
                "Host or join an online co-op or party game with friends",
                MultiplayerBadge,
                CyanTop, CyanBottom, CyanInk, true)
            {
                AccessibleName = "Multiplayer - Host or join a game with friends",
                TabIndex = 2,
            };
            btnMulti.Click += (o, e) => { if (MultiplayerClicked != null) MultiplayerClicked(); };

            btnChangeCopy = Theme.Button("Choose Game", false).Fit(132);
            btnChangeCopy.AccessibleName = "Choose Game";
            btnChangeCopy.TabIndex = 3;
            btnChangeCopy.Click += (o, e) => { if (ChangeGameCopyClicked != null) ChangeGameCopyClicked(); };

            btnUpdate.TabIndex = 1;
            btnUpdate.Click += (o, e) => { if (UpdateClicked != null) UpdateClicked(); };
            btnWhatsNew.TabIndex = 0;
            btnWhatsNew.AccessibleName = "What's New";
            btnWhatsNew.Click += (o, e) => { if (WhatsNewClicked != null) WhatsNewClicked(); };
            updateBar.Controls.Add(btnWhatsNew);
            updateBar.Controls.Add(btnUpdate);
            updateBar.TabIndex = 4;

            Controls.Add(btnHost);
            Controls.Add(btnSettings);
            Controls.Add(updateBar);
            Controls.Add(btnSingle);
            Controls.Add(btnMulti);
            Controls.Add(btnChangeCopy);
            spinner.Tick += (o, e) => { btnSingle.Spin(); btnMulti.Spin(); };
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
            btnMulti.Badge = players == null ? MultiplayerBadge : OnlinePlayers.Label(players.Value);
            btnMulti.AccessibleDescription = btnMulti.Badge;
        }

        // The notice above the big buttons. `installs` is false when the button opens the release page instead.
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

        // Shows on the pressed button that the game is starting or running, and locks both buttons
        public void SetGameState(bool multiplayer, string badge, string status, bool spin)
        {
            gameStatus = status;
            btnSingle.Busy = multiplayer ? null : badge;
            btnMulti.Busy = multiplayer ? badge : null;
            btnSingle.Spinning = spin && !multiplayer;
            btnMulti.Spinning = spin && multiplayer;
            btnSingle.Enabled = btnMulti.Enabled = false;
            spinner.Enabled = spin;
            Refresh(); // now, because starting the game keeps this window busy for a moment
        }

        public void ClearGameState()
        {
            gameStatus = null;
            btnSingle.Busy = btnMulti.Busy = null;
            btnSingle.Spinning = btnMulti.Spinning = false;
            btnSingle.Enabled = btnMulti.Enabled = true;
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
            if (disposing && appIconBmp != null) { appIconBmp.Dispose(); appIconBmp = null; }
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
            if (Width <= 0 || Height <= 0) return;
            int minMargin = Theme.S(32);
            int maxContentW = Theme.S(980);
            int innerW = Math.Max(Theme.S(360), Math.Min(maxContentW, Width - minMargin * 2));
            int padX = (Width - innerW) / 2;

            // Header band
            int headerTop = Theme.S(24);
            int headerH = Theme.S(52);
            rectHeader = new Rectangle(padX, headerTop, innerW, headerH);

            int settingsW = Theme.S(112);
            int settingsH = Theme.S(38);
            btnSettings.Bounds = new Rectangle(
                rectHeader.Right - settingsW,
                rectHeader.Y + (rectHeader.Height - settingsH) / 2,
                settingsW,
                settingsH
            );

            int hostW = Theme.S(124);
            btnHost.Bounds = new Rectangle(btnSettings.Left - hostW - Theme.S(8), btnSettings.Top, hostW, settingsH);

            // Vertical budget for hero cards + status bar, centered cleanly below header
            int gapBetweenCardAndStatus = Theme.S(22);
            int statusH = Theme.S(74);
            int bottomMargin = Theme.S(28);
            int availableTop = rectHeader.Bottom + Theme.S(24);
            if (updateShown)
            {
                updateBar.SetBounds(padX, rectHeader.Bottom + Theme.S(16), innerW, updateBar.Height);
                int buttonH = Theme.S(32);
                int updateW = Theme.S(btnUpdate.Fit(126).Width);
                btnUpdate.Bounds = new Rectangle(updateBar.Width - updateW - Theme.S(10), btnUpdate.Top, updateW, buttonH);
                int newsW = Theme.S(btnWhatsNew.Fit(104).Width);
                // Hidden, it takes no room from the text
                int newsLeft = updateInstalls ? btnUpdate.Left - newsW - Theme.S(8) : btnUpdate.Left;
                btnWhatsNew.Bounds = new Rectangle(newsLeft, btnWhatsNew.Top, newsW, buttonH);
                updateBar.Fit();
                availableTop = updateBar.Bottom + Theme.S(16);
            }
            int availableH = Math.Max(Theme.S(260), Height - availableTop - bottomMargin);

            int idealCardH = Theme.S(290);
            int maxCardH = Math.Max(Theme.S(190), availableH - gapBetweenCardAndStatus - statusH);
            int cardH = Math.Min(idealCardH, maxCardH);
            int blockH = cardH + gapBetweenCardAndStatus + statusH;
            int cardsTop = availableTop + Math.Max(0, (availableH - blockH) / 2);

            int cardGap = Theme.S(22);
            int cardW = (innerW - cardGap) / 2;
            btnSingle.Bounds = new Rectangle(padX, cardsTop, cardW, cardH);
            btnMulti.Bounds = new Rectangle(padX + cardW + cardGap, cardsTop, innerW - cardW - cardGap, cardH);

            int statusTop = btnSingle.Bottom + gapBetweenCardAndStatus;
            rectStatus = new Rectangle(padX, statusTop, innerW, statusH);

            int changeW = Theme.S(136);
            int changeH = Theme.S(38);
            btnChangeCopy.Bounds = new Rectangle(
                rectStatus.Right - changeW - Theme.S(16),
                rectStatus.Y + (rectStatus.Height - changeH) / 2,
                changeW,
                changeH
            );
            Invalidate();
        }

        internal static GraphicsPath RoundedRect(Rectangle r, int radius)
        {
            int d = Math.Max(2, radius * 2);
            if (d > r.Width) d = r.Width;
            if (d > r.Height) d = r.Height;
            var path = new GraphicsPath();
            path.AddArc(r.X, r.Y, d, d, 180, 90);
            path.AddArc(r.Right - d, r.Y, d, d, 270, 90);
            path.AddArc(r.Right - d, r.Bottom - d, d, d, 0, 90);
            path.AddArc(r.X, r.Bottom - d, d, d, 90, 90);
            path.CloseFigure();
            return path;
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            base.OnPaint(e);
            if (ClientRectangle.Width <= 0 || ClientRectangle.Height <= 0) return;

            var g = e.Graphics;
            g.SmoothingMode = SmoothingMode.AntiAlias;
            g.TextRenderingHint = System.Drawing.Text.TextRenderingHint.ClearTypeGridFit;
            g.Clear(Theme.Window);

            int textX = rectHeader.X;
            int iconSize = Theme.S(42);
            if (appIconBmp != null)
            {
                g.InterpolationMode = InterpolationMode.HighQualityBicubic;
                g.DrawImage(appIconBmp, new Rectangle(rectHeader.X, rectHeader.Y + (rectHeader.Height - iconSize) / 2, iconSize, iconSize));
                textX = rectHeader.X + iconSize + Theme.S(14);
            }

            var noPrefix = TextFormatFlags.NoPrefix | TextFormatFlags.NoPadding;
            using (var fTitle = new Font("Segoe UI", 17f, FontStyle.Bold))
            using (var fSub = new Font("Segoe UI", 9.5f, FontStyle.Regular))
            using (var fVer = new Font("Consolas", 8.5f, FontStyle.Bold))
            using (var fStatusTitle = new Font("Segoe UI", 10f, FontStyle.Bold))
            {
                string titleStr = "Brain Tumbler";
                string verStr = "v" + ProductInfo.Version;
                var titleSz = TextRenderer.MeasureText(g, titleStr, fTitle, Size.Empty, noPrefix);
                var subSz = TextRenderer.MeasureText(g, "Launcher and multiplayer for Psychonauts", fSub, Size.Empty, noPrefix);
                int totalTextH = titleSz.Height + Theme.S(2) + subSz.Height;
                int titleY = rectHeader.Y + Math.Max(0, (rectHeader.Height - totalTextH) / 2);

                TextRenderer.DrawText(g, titleStr, fTitle, new Point(textX, titleY), Theme.Text, noPrefix);

                var verSz = TextRenderer.MeasureText(g, verStr, fVer, Size.Empty, noPrefix);
                int pillW = verSz.Width + Theme.S(16);
                int pillH = verSz.Height + Theme.S(6);
                var pillRect = new Rectangle(
                    textX + titleSz.Width + Theme.S(10),
                    titleY + (titleSz.Height - pillH) / 2,
                    pillW,
                    pillH
                );
                using (var pp = RoundedRect(pillRect, pillH / 2))
                using (var pb = new SolidBrush(Theme.Card))
                using (var ppen = new Pen(Theme.CardStroke, 1f))
                {
                    g.FillPath(pb, pp);
                    g.DrawPath(ppen, pp);
                }
                TextRenderer.DrawText(g, verStr, fVer, pillRect, Theme.TextSecondary,
                    TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter | TextFormatFlags.NoPrefix);

                TextRenderer.DrawText(g, "Launcher and multiplayer for Psychonauts", fSub,
                    new Point(textX, titleY + titleSz.Height + Theme.S(2)), Theme.TextSecondary, noPrefix);

                // Status bar card using native Fluent Theme.Card + Theme.CardStroke
                using (var p = RoundedRect(rectStatus, Theme.S(8)))
                using (var b = new SolidBrush(Theme.Card))
                using (var pen = new Pen(Theme.CardStroke, 1f))
                {
                    g.FillPath(b, p);
                    g.DrawPath(pen, p);
                }

                int dotSize = Theme.S(10);
                int dotX = rectStatus.X + Theme.S(20);
                int dotY = rectStatus.Y + (rectStatus.Height - dotSize) / 2;
                using (var dot = new SolidBrush(statusReady ? StatusGreen : StatusAmber))
                    g.FillEllipse(dot, dotX, dotY, dotSize, dotSize);

                int statusTextX = dotX + dotSize + Theme.S(14);
                int statusTextW = Math.Max(Theme.S(100), btnChangeCopy.Left - statusTextX - Theme.S(16));
                var stTitleSz = TextRenderer.MeasureText(g, gameStatus ?? statusTitle, fStatusTitle, Size.Empty, noPrefix);
                var stSubSz = TextRenderer.MeasureText(g, statusSubtitle, fSub, Size.Empty, noPrefix);
                int stTotalH = stTitleSz.Height + Theme.S(3) + stSubSz.Height;
                int stY = rectStatus.Y + Math.Max(Theme.S(8), (rectStatus.Height - stTotalH) / 2);

                TextRenderer.DrawText(g, gameStatus ?? statusTitle, fStatusTitle,
                    new Rectangle(statusTextX, stY, statusTextW, stTitleSz.Height + Theme.S(2)),
                    Theme.Text, TextFormatFlags.Left | TextFormatFlags.EndEllipsis | TextFormatFlags.NoPrefix);
                TextRenderer.DrawText(g, statusSubtitle, fSub,
                    new Rectangle(statusTextX, stY + stTitleSz.Height + Theme.S(3), statusTextW, stSubSz.Height + Theme.S(2)),
                    Theme.TextSecondary, TextFormatFlags.Left | TextFormatFlags.EndEllipsis | TextFormatFlags.NoPrefix);
            }
        }

        class HeroCardButton : Button
        {
            readonly string heading, subtitle;
            string badge;
            readonly Color topColor, bottomColor, ink;
            readonly bool multi;
            bool isHovered, isPressed;
            float angle;

            public string Busy { get; set; } // replaces the badge while the game starts or runs
            public bool Spinning { get; set; }

            public HeroCardButton(string heading, string subtitle, string badge, Color topColor, Color bottomColor, Color ink, bool multi)
            {
                this.heading = heading;
                this.subtitle = subtitle;
                this.badge = badge;
                this.topColor = topColor;
                this.bottomColor = bottomColor;
                this.ink = ink;
                this.multi = multi;
                Text = heading;
                FlatStyle = FlatStyle.Flat;
                FlatAppearance.BorderSize = 0;
                Cursor = Cursors.Hand;
                SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.UserPaint | ControlStyles.OptimizedDoubleBuffer, true);
            }

            public string Badge
            {
                get { return badge; }
                set { if (badge != value) { badge = value; Invalidate(); } }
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
                g.SmoothingMode = SmoothingMode.AntiAlias;
                g.TextRenderingHint = System.Drawing.Text.TextRenderingHint.ClearTypeGridFit;
                g.Clear(Theme.Window);

                var r = new Rectangle(2, 2, Width - 4, Height - 4);
                bool hover = isHovered && Enabled;
                var c1 = hover ? ControlPaint.Light(topColor, 0.08f) : topColor;
                var c2 = hover ? ControlPaint.Light(bottomColor, 0.08f) : bottomColor;
                if (Busy != null || (isPressed && Enabled))
                {
                    c1 = Color.FromArgb(c1.R * 9 / 10, c1.G * 9 / 10, c1.B * 9 / 10);
                    c2 = Color.FromArgb(c2.R * 9 / 10, c2.G * 9 / 10, c2.B * 9 / 10);
                }
                bool showFocus = Focused && ShowFocusCues;
                using (var p = RoundedRect(r, Theme.S(14)))
                using (var b = new LinearGradientBrush(r, c1, c2, 135f))
                {
                    g.FillPath(b, p);
                    using (var pen = new Pen(showFocus ? Theme.Text : Color.FromArgb(65, 255, 255, 255), showFocus ? 3f : 1.25f))
                        g.DrawPath(pen, p);
                }

                int pad = Theme.S(24);
                var noPrefix = TextFormatFlags.NoPrefix | TextFormatFlags.NoPadding;

                // Mode badge pill in top-right (auto-measured)
                int badgeBottom = pad;
                using (var fBadge = new Font("Segoe UI", 8.5f, FontStyle.Bold))
                {
                    var label = Busy ?? badge;
                    var bsz = TextRenderer.MeasureText(g, label, fBadge, Size.Empty, noPrefix);
                    int ring = Spinning ? Theme.S(12) : 0;
                    int ringSpace = Spinning ? ring + Theme.S(6) : 0;
                    int bw = bsz.Width + Theme.S(18) + ringSpace;
                    int bh = bsz.Height + Theme.S(8);
                    var br = new Rectangle(Width - pad - bw, pad, bw, bh);
                    badgeBottom = br.Bottom;
                    using (var bp = RoundedRect(br, bh / 2))
                    using (var bb = new SolidBrush(Color.FromArgb(30, ink)))
                        g.FillPath(bb, bp);
                    if (Spinning)
                        using (var pen = new Pen(ink, Theme.S(2)))
                            g.DrawArc(pen, br.X + Theme.S(9), br.Y + (bh - ring) / 2, ring, ring, angle, 270);
                    TextRenderer.DrawText(g, label, fBadge, new Rectangle(br.X + ringSpace, br.Y, br.Width - ringSpace, br.Height), ink,
                        TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter | TextFormatFlags.NoPrefix);
                }

                // Title and wrapped subtitle anchored from bottom using measured heights (zero overlap!)
                int textW = Math.Max(Theme.S(120), Width - pad * 2);
                int titleY = Height - pad - Theme.S(60);
                using (var fTitle = new Font("Segoe UI", 22f, FontStyle.Bold))
                using (var fSub = new Font("Segoe UI", 10f, FontStyle.Regular))
                {
                    var subFlags = TextFormatFlags.Left | TextFormatFlags.WordBreak | TextFormatFlags.NoPrefix | TextFormatFlags.NoPadding;
                    var subSz = TextRenderer.MeasureText(g, subtitle, fSub, new Size(textW, 0), subFlags);
                    var titleSz = TextRenderer.MeasureText(g, heading, fTitle, new Size(textW, 0), noPrefix);

                    int subY = Height - pad - subSz.Height;
                    titleY = subY - Theme.S(6) - titleSz.Height;

                    TextRenderer.DrawText(g, heading, fTitle, new Rectangle(pad, titleY, textW, titleSz.Height + Theme.S(2)), ink, noPrefix);
                    TextRenderer.DrawText(g, subtitle, fSub, new Rectangle(pad, subY, textW, subSz.Height + Theme.S(4)), ink, subFlags);
                }

                // Goggles vector artwork centered horizontally and vertically in the open tile space
                int artTop = badgeBottom + Theme.S(8);
                int artAvailH = Math.Max(Theme.S(40), titleY - Theme.S(12) - artTop);
                int artAvailW = Math.Max(Theme.S(80), Width - pad * 2);
                if (multi)
                {
                    // Bounds in logical coords: x in [4..308] (w=304), y in [16..112] (h=96)
                    float s = Math.Min(0.76f * Theme.Scale, Math.Min(artAvailW / 316f, artAvailH / 104f));
                    float ox = (Width - 304f * s) / 2f - 4f * s;
                    float oy = artTop + (artAvailH - 96f * s) / 2f - 16f * s;
                    using (var pen = new Pen(ink, 7.5f * s) { StartCap = LineCap.Flat, EndCap = LineCap.Flat })
                    {
                        Action<float, float, float, float, float> pair = (cx1, cx2, cy, ls, rs) =>
                        {
                            g.DrawLine(pen, ox + ls * s, oy + cy * s, ox + (ls + 18) * s, oy + cy * s);
                            g.DrawLine(pen, ox + rs * s, oy + cy * s, ox + (rs + 18) * s, oy + cy * s);
                            g.DrawEllipse(pen, ox + (cx1 - 22) * s, oy + (cy - 22) * s, 44 * s, 44 * s);
                            g.DrawEllipse(pen, ox + (cx2 - 22) * s, oy + (cy - 22) * s, 44 * s, 44 * s);
                        };
                        pair(46, 94, 38, 4, 118);
                        pair(218, 266, 38, 176, 290);
                        pair(132, 180, 90, 90, 204);
                    }
                }
                else
                {
                    // Bounds in logical coords: x in [4..152] (w=148), y in [27..77] (h=50)
                    float s = Math.Min(0.95f * Theme.Scale, Math.Min(artAvailW / 160f, artAvailH / 60f));
                    float ox = (Width - 148f * s) / 2f - 4f * s;
                    float oy = artTop + (artAvailH - 50f * s) / 2f - 27f * s;
                    using (var pen = new Pen(ink, 7.5f * s) { StartCap = LineCap.Flat, EndCap = LineCap.Flat })
                    {
                        g.DrawLine(pen, ox + 4 * s, oy + 52 * s, ox + 26 * s, oy + 52 * s);
                        g.DrawLine(pen, ox + 130 * s, oy + 52 * s, ox + 152 * s, oy + 52 * s);
                        g.DrawEllipse(pen, ox + 25 * s, oy + 27 * s, 50 * s, 50 * s);
                        g.DrawEllipse(pen, ox + 81 * s, oy + 27 * s, 50 * s, 50 * s);
                    }
                }

                // The other button fades while the game starts or runs
                if (!Enabled && Busy == null)
                    using (var fade = new SolidBrush(Color.FromArgb(150, Theme.Window)))
                        g.FillRectangle(fade, ClientRectangle);
            }
        }
    }
}
