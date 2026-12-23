using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Windows.Forms;

namespace PsychonautsLauncher
{
    /// <summary>
    /// DPI-aware, properly proportioned Brain Tumbler home screen for Windows.
    /// Harmonized with the navy/gold/cyan Brain Tumbler icon, using Theme.S() for every
    /// dimension and TextRenderer.MeasureText(..., NoPrefix) so text and controls never
    /// clip or collide at 100%, 125%, 150%, or 200% Windows display scaling.
    /// </summary>
    class BrainTumblerHomePanel : Panel
    {
        static readonly Color BgTop = Color.FromArgb(0x0f, 0x17, 0x2a);
        static readonly Color BgBottom = Color.FromArgb(0x13, 0x24, 0x38);
        static readonly Color SurfaceCard = Color.FromArgb(0x1a, 0x26, 0x3b);
        static readonly Color SurfaceBtn = Color.FromArgb(0x24, 0x33, 0x4d);
        static readonly Color SurfaceHover = Color.FromArgb(0x2d, 0x3f, 0x5e);
        static readonly Color Hairline = Color.FromArgb(40, 255, 255, 255);
        static readonly Color GoldTop = Color.FromArgb(0xf7, 0xc8, 0x4c);
        static readonly Color GoldBottom = Color.FromArgb(0xe0, 0x99, 0x1d);
        static readonly Color GoldInk = Color.FromArgb(0x1a, 0x12, 0x04);
        static readonly Color CyanTop = Color.FromArgb(0x62, 0xd6, 0xe8);
        static readonly Color CyanBottom = Color.FromArgb(0x2b, 0x9f, 0xb8);
        static readonly Color CyanInk = Color.FromArgb(0x05, 0x19, 0x1e);
        static readonly Color TextPrimary = Color.FromArgb(0xf5, 0xf7, 0xfb);
        static readonly Color TextSecondary = Color.FromArgb(0xb6, 0xc4, 0xd8);
        static readonly Color StatusGreen = Color.FromArgb(0x34, 0xd3, 0x99);
        static readonly Color StatusAmber = Color.FromArgb(0xf5, 0x9e, 0x0b);

        public event Action SinglePlayerClicked;
        public event Action MultiplayerClicked;
        public event Action SettingsClicked;
        public event Action ChangeGameCopyClicked;

        string statusTitle = "Ready to play";
        string statusSubtitle = "Checking your Psychonauts copy...";
        bool statusReady = false;
        Bitmap appIconBmp;

        // Computed DPI-scaled layout rectangles
        Rectangle rectHeader;
        Rectangle rectStatus;

        readonly StyledButton btnSettings;
        readonly HeroCardButton btnSingle;
        readonly HeroCardButton btnMulti;
        readonly StyledButton btnChangeCopy;

        public BrainTumblerHomePanel()
        {
            DoubleBuffered = true;
            SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.UserPaint | ControlStyles.ResizeRedraw | ControlStyles.OptimizedDoubleBuffer, true);
            BackColor = BgTop;
            try
            {
                var ic = Icon.ExtractAssociatedIcon(Application.ExecutablePath);
                if (ic != null) appIconBmp = ic.ToBitmap();
            }
            catch (Exception) { }

            btnSettings = new StyledButton("Settings", SurfaceCard, SurfaceHover, Hairline, TextPrimary, BgTop, 10)
            {
                AccessibleName = "Settings",
                TabIndex = 0,
            };
            btnSettings.Click += (o, e) => { if (SettingsClicked != null) SettingsClicked(); };

            btnSingle = new HeroCardButton(
                "Single Player",
                "Play the original story with your graphics, controls, and fixes",
                "Native Windows",
                GoldTop, GoldBottom, GoldInk, false)
            {
                AccessibleName = "Single Player - Play the original story",
                TabIndex = 1,
            };
            btnSingle.Click += (o, e) => { if (SinglePlayerClicked != null) SinglePlayerClicked(); };

            btnMulti = new HeroCardButton(
                "Multiplayer",
                "Host or join an online co-op or party game with friends",
                "Online & LAN",
                CyanTop, CyanBottom, CyanInk, true)
            {
                AccessibleName = "Multiplayer - Host or join a game with friends",
                TabIndex = 2,
            };
            btnMulti.Click += (o, e) => { if (MultiplayerClicked != null) MultiplayerClicked(); };

            btnChangeCopy = new StyledButton("Choose Game", SurfaceBtn, SurfaceHover, Hairline, TextPrimary, SurfaceCard, 9)
            {
                AccessibleName = "Choose Game",
                TabIndex = 3,
            };
            btnChangeCopy.Click += (o, e) => { if (ChangeGameCopyClicked != null) ChangeGameCopyClicked(); };

            Controls.Add(btnSettings);
            Controls.Add(btnSingle);
            Controls.Add(btnMulti);
            Controls.Add(btnChangeCopy);
            LayoutChildren();
        }

        public void SetStatus(string title, string subtitle, bool ready = true)
        {
            statusTitle = title ?? "";
            statusSubtitle = subtitle ?? "";
            statusReady = ready;
            Invalidate();
        }

        protected override void Dispose(bool disposing)
        {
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

            // Vertical budget for hero cards + status bar, centered cleanly below header
            int gapBetweenCardAndStatus = Theme.S(22);
            int statusH = Theme.S(74);
            int bottomMargin = Theme.S(28);
            int availableTop = rectHeader.Bottom + Theme.S(24);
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

            using (var bg = new LinearGradientBrush(ClientRectangle, BgTop, BgBottom, 135f))
                g.FillRectangle(bg, ClientRectangle);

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

                TextRenderer.DrawText(g, titleStr, fTitle, new Point(textX, titleY), TextPrimary, noPrefix);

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
                using (var pb = new SolidBrush(Color.FromArgb(24, 255, 255, 255)))
                    g.FillPath(pb, pp);
                TextRenderer.DrawText(g, verStr, fVer, pillRect, TextSecondary,
                    TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter | TextFormatFlags.NoPrefix);

                TextRenderer.DrawText(g, "Launcher and multiplayer for Psychonauts", fSub,
                    new Point(textX, titleY + titleSz.Height + Theme.S(2)), TextSecondary, noPrefix);

                // Status bar card
                using (var p = RoundedRect(rectStatus, Theme.S(14)))
                using (var b = new SolidBrush(SurfaceCard))
                using (var pen = new Pen(Hairline, 1f))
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
                var stTitleSz = TextRenderer.MeasureText(g, statusTitle, fStatusTitle, Size.Empty, noPrefix);
                var stSubSz = TextRenderer.MeasureText(g, statusSubtitle, fSub, Size.Empty, noPrefix);
                int stTotalH = stTitleSz.Height + Theme.S(3) + stSubSz.Height;
                int stY = rectStatus.Y + Math.Max(Theme.S(8), (rectStatus.Height - stTotalH) / 2);

                TextRenderer.DrawText(g, statusTitle, fStatusTitle,
                    new Rectangle(statusTextX, stY, statusTextW, stTitleSz.Height + Theme.S(2)),
                    TextPrimary, TextFormatFlags.Left | TextFormatFlags.EndEllipsis | TextFormatFlags.NoPrefix);
                TextRenderer.DrawText(g, statusSubtitle, fSub,
                    new Rectangle(statusTextX, stY + stTitleSz.Height + Theme.S(3), statusTextW, stSubSz.Height + Theme.S(2)),
                    TextSecondary, TextFormatFlags.Left | TextFormatFlags.EndEllipsis | TextFormatFlags.NoPrefix);
            }
        }

        class StyledButton : Button
        {
            readonly Color fill, hover, border, text, backdrop;
            readonly int radiusDip;
            bool isHovered;

            public StyledButton(string label, Color fill, Color hover, Color border, Color text, Color backdrop, int radiusDip)
            {
                Text = label;
                this.fill = fill;
                this.hover = hover;
                this.border = border;
                this.text = text;
                this.backdrop = backdrop;
                this.radiusDip = radiusDip;
                FlatStyle = FlatStyle.Flat;
                FlatAppearance.BorderSize = 0;
                Cursor = Cursors.Hand;
                SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.UserPaint | ControlStyles.OptimizedDoubleBuffer, true);
            }

            protected override void OnMouseEnter(EventArgs e) { base.OnMouseEnter(e); isHovered = true; Invalidate(); }
            protected override void OnMouseLeave(EventArgs e) { base.OnMouseLeave(e); isHovered = false; Invalidate(); }

            protected override void OnPaint(PaintEventArgs e)
            {
                var g = e.Graphics;
                g.SmoothingMode = SmoothingMode.AntiAlias;
                g.Clear(backdrop);
                var r = new Rectangle(1, 1, Math.Max(2, Width - 2), Math.Max(2, Height - 2));
                bool showFocus = Focused && ShowFocusCues;
                using (var p = RoundedRect(r, Theme.S(radiusDip)))
                using (var b = new SolidBrush(isHovered ? hover : fill))
                {
                    g.FillPath(b, p);
                    using (var pen = new Pen(showFocus ? Color.White : border, showFocus ? 2f : 1f))
                        g.DrawPath(pen, p);
                }
                using (var f = new Font("Segoe UI", 9.5f, FontStyle.Bold))
                    TextRenderer.DrawText(g, Text, f, ClientRectangle, text,
                        TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter | TextFormatFlags.NoPrefix);
            }
        }

        class HeroCardButton : Button
        {
            readonly string heading, subtitle, badge;
            readonly Color topColor, bottomColor, ink;
            readonly bool multi;
            bool isHovered;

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

            protected override void OnMouseEnter(EventArgs e) { base.OnMouseEnter(e); isHovered = true; Invalidate(); }
            protected override void OnMouseLeave(EventArgs e) { base.OnMouseLeave(e); isHovered = false; Invalidate(); }

            protected override void OnPaint(PaintEventArgs e)
            {
                if (Width <= 4 || Height <= 4) return;
                var g = e.Graphics;
                g.SmoothingMode = SmoothingMode.AntiAlias;
                g.TextRenderingHint = System.Drawing.Text.TextRenderingHint.ClearTypeGridFit;
                if (Parent != null && Parent.ClientRectangle.Width > 0 && Parent.ClientRectangle.Height > 0)
                {
                    var pr = new Rectangle(-Left, -Top, Parent.ClientRectangle.Width, Parent.ClientRectangle.Height);
                    using (var bg = new LinearGradientBrush(pr, BgTop, BgBottom, 135f))
                        g.FillRectangle(bg, ClientRectangle);
                }
                else
                {
                    g.Clear(BgTop);
                }

                var r = new Rectangle(2, 2, Width - 4, Height - 4);
                var c1 = isHovered ? ControlPaint.Light(topColor, 0.08f) : topColor;
                var c2 = isHovered ? ControlPaint.Light(bottomColor, 0.08f) : bottomColor;
                bool showFocus = Focused && ShowFocusCues;
                using (var p = RoundedRect(r, Theme.S(20)))
                using (var b = new LinearGradientBrush(r, c1, c2, 135f))
                {
                    g.FillPath(b, p);
                    using (var pen = new Pen(showFocus ? Color.White : Color.FromArgb(85, 255, 255, 255), showFocus ? 3f : 1.25f))
                        g.DrawPath(pen, p);
                }

                int pad = Theme.S(24);
                var noPrefix = TextFormatFlags.NoPrefix | TextFormatFlags.NoPadding;

                // Mode badge pill in top-right (auto-measured)
                using (var fBadge = new Font("Segoe UI", 8.5f, FontStyle.Bold))
                {
                    var bsz = TextRenderer.MeasureText(g, badge, fBadge, Size.Empty, noPrefix);
                    int bw = bsz.Width + Theme.S(18);
                    int bh = bsz.Height + Theme.S(8);
                    var br = new Rectangle(Width - pad - bw, pad, bw, bh);
                    using (var bp = RoundedRect(br, bh / 2))
                    using (var bb = new SolidBrush(Color.FromArgb(30, ink)))
                        g.FillPath(bb, bp);
                    TextRenderer.DrawText(g, badge, fBadge, br, ink,
                        TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter | TextFormatFlags.NoPrefix);
                }

                // Goggles vector artwork scaled by DPI
                float s = 0.62f * Theme.Scale;
                float ox = pad;
                float oy = pad;
                using (var pen = new Pen(ink, 7.5f * s) { StartCap = LineCap.Flat, EndCap = LineCap.Flat })
                {
                    if (multi)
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
                    else
                    {
                        g.DrawLine(pen, ox + 4 * s, oy + 52 * s, ox + 26 * s, oy + 52 * s);
                        g.DrawLine(pen, ox + 130 * s, oy + 52 * s, ox + 152 * s, oy + 52 * s);
                        g.DrawEllipse(pen, ox + 25 * s, oy + 27 * s, 50 * s, 50 * s);
                        g.DrawEllipse(pen, ox + 81 * s, oy + 27 * s, 50 * s, 50 * s);
                    }
                }

                // Title and wrapped subtitle anchored from bottom using measured heights (zero overlap!)
                int textW = Math.Max(Theme.S(120), Width - pad * 2);
                using (var fTitle = new Font("Segoe UI", 22f, FontStyle.Bold))
                using (var fSub = new Font("Segoe UI", 10f, FontStyle.Regular))
                {
                    var subFlags = TextFormatFlags.Left | TextFormatFlags.WordBreak | TextFormatFlags.NoPrefix | TextFormatFlags.NoPadding;
                    var subSz = TextRenderer.MeasureText(g, subtitle, fSub, new Size(textW, 0), subFlags);
                    var titleSz = TextRenderer.MeasureText(g, heading, fTitle, new Size(textW, 0), noPrefix);

                    int subY = Height - pad - subSz.Height;
                    int titleY = subY - Theme.S(6) - titleSz.Height;

                    TextRenderer.DrawText(g, heading, fTitle, new Rectangle(pad, titleY, textW, titleSz.Height + Theme.S(2)), ink, noPrefix);
                    TextRenderer.DrawText(g, subtitle, fSub, new Rectangle(pad, subY, textW, subSz.Height + Theme.S(4)), ink, subFlags);
                }
            }
        }
    }
}
