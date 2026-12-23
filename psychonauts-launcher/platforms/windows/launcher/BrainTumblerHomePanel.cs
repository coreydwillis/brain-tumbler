using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Windows.Forms;

namespace PsychonautsLauncher
{
    /// <summary>
    /// Polished Brain Tumbler unified home screen harmonized with the navy/gold/cyan app icon:
    /// layered navy-indigo backdrop, real app icon + version badge, tactile gradient Single Player
    /// and Multiplayer hero cards with Raz goggles artwork, and frosted bottom status bar.
    /// Uses real focusable Button controls for full keyboard and screen-reader accessibility.
    /// </summary>
    class BrainTumblerHomePanel : Panel
    {
        static readonly Color BgTop = Color.FromArgb(0x0f, 0x17, 0x2a);
        static readonly Color BgBottom = Color.FromArgb(0x13, 0x24, 0x38);
        static readonly Color SurfaceCard = Color.FromArgb(0x1a, 0x26, 0x3b);
        static readonly Color SurfaceBtn = Color.FromArgb(0x24, 0x33, 0x4d);
        static readonly Color SurfaceHover = Color.FromArgb(0x2d, 0x3f, 0x5e);
        static readonly Color Hairline = Color.FromArgb(36, 255, 255, 255);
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

            btnSettings = new StyledButton("Settings", SurfaceCard, SurfaceHover, Hairline, TextPrimary, 10)
            {
                AccessibleName = "Settings",
                TabIndex = 0,
            };
            btnSettings.Click += (o, e) => { if (SettingsClicked != null) SettingsClicked(); };

            btnSingle = new HeroCardButton("Single Player", "Play the original story with your graphics, controls & fixes", "Native Windows", GoldTop, GoldBottom, GoldInk, false)
            {
                AccessibleName = "Single Player - Play the original story",
                TabIndex = 1,
            };
            btnSingle.Click += (o, e) => { if (SinglePlayerClicked != null) SinglePlayerClicked(); };

            btnMulti = new HeroCardButton("Multiplayer", "Host or join an online co-op or party game with friends", "PsyCoopDX", CyanTop, CyanBottom, CyanInk, true)
            {
                AccessibleName = "Multiplayer - Host or join a game with friends",
                TabIndex = 2,
            };
            btnMulti.Click += (o, e) => { if (MultiplayerClicked != null) MultiplayerClicked(); };

            btnChangeCopy = new StyledButton("Choose Game", SurfaceBtn, SurfaceHover, Hairline, TextPrimary, 9)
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

        protected override void OnResize(EventArgs e)
        {
            base.OnResize(e);
            LayoutChildren();
        }

        void LayoutChildren()
        {
            int padX = Math.Max(34, (Width - 1040) / 2);
            int innerW = Math.Max(400, Width - padX * 2);

            btnSettings.Bounds = new Rectangle(padX + innerW - 118, 24, 118, 40);

            int cardsTop = Math.Max(112, (Height - 386) / 2);
            int gap = 22;
            int cardW = (innerW - gap) / 2;
            int cardH = Math.Min(306, Math.Max(238, Height - cardsTop - 134));
            btnSingle.Bounds = new Rectangle(padX, cardsTop, cardW, cardH);
            btnMulti.Bounds = new Rectangle(padX + cardW + gap, cardsTop, innerW - cardW - gap, cardH);

            int statusTop = btnSingle.Bottom + 22;
            rectStatus = new Rectangle(padX, statusTop, innerW, 74);
            btnChangeCopy.Bounds = new Rectangle(rectStatus.Right - 148, rectStatus.Top + 17, 130, 40);
        }

        internal static GraphicsPath RoundedRect(Rectangle r, int radius)
        {
            int d = radius * 2;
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
            var g = e.Graphics;
            g.SmoothingMode = SmoothingMode.AntiAlias;
            g.TextRenderingHint = System.Drawing.Text.TextRenderingHint.ClearTypeGridFit;

            using (var bg = new LinearGradientBrush(ClientRectangle, BgTop, BgBottom, 135f))
                g.FillRectangle(bg, ClientRectangle);

            int padX = btnSingle.Left;
            int textX = padX;
            if (appIconBmp != null)
            {
                g.InterpolationMode = InterpolationMode.HighQualityBicubic;
                g.DrawImage(appIconBmp, new Rectangle(padX, 22, 42, 42));
                textX = padX + 54;
            }

            using (var fTitle = new Font("Segoe UI", 18f, FontStyle.Bold))
            using (var fSub = new Font("Segoe UI", 10f, FontStyle.Regular))
            using (var fVer = new Font("Consolas", 8.5f, FontStyle.Bold))
            using (var fStatusTitle = new Font("Segoe UI", 10.5f, FontStyle.Bold))
            using (var bPrimary = new SolidBrush(TextPrimary))
            using (var bSecondary = new SolidBrush(TextSecondary))
            {
                g.DrawString("Brain Tumbler", fTitle, bPrimary, textX, 18);
                var titleSz = g.MeasureString("Brain Tumbler", fTitle);
                var pillRect = new Rectangle(textX + (int)titleSz.Width + 6, 25, 96, 22);
                using (var pp = RoundedRect(pillRect, 10))
                using (var pb = new SolidBrush(Color.FromArgb(24, 255, 255, 255)))
                    g.FillPath(pb, pp);
                TextRenderer.DrawText(g, "v" + ProductInfo.Version, fVer, pillRect, TextSecondary,
                    TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter);

                g.DrawString("Launcher and multiplayer for Psychonauts", fSub, bSecondary, textX, 49);

                using (var p = RoundedRect(rectStatus, 14))
                using (var b = new SolidBrush(SurfaceCard))
                using (var pen = new Pen(Hairline, 1f))
                {
                    g.FillPath(b, p);
                    g.DrawPath(pen, p);
                }

                using (var dot = new SolidBrush(statusReady ? StatusGreen : StatusAmber))
                    g.FillEllipse(dot, rectStatus.X + 20, rectStatus.Y + 32, 10, 10);

                g.DrawString(statusTitle, fStatusTitle, bPrimary, rectStatus.X + 42, rectStatus.Y + 14);
                var subRect = new Rectangle(rectStatus.X + 42, rectStatus.Y + 38, rectStatus.Width - 208, 26);
                TextRenderer.DrawText(g, statusSubtitle, fSub, subRect, TextSecondary,
                    TextFormatFlags.Left | TextFormatFlags.VerticalCenter | TextFormatFlags.EndEllipsis);
            }
        }

        class StyledButton : Button
        {
            readonly Color fill, hover, border, text;
            readonly int radius;
            bool isHovered;

            public StyledButton(string label, Color fill, Color hover, Color border, Color text, int radius)
            {
                Text = label;
                this.fill = fill;
                this.hover = hover;
                this.border = border;
                this.text = text;
                this.radius = radius;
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
                g.Clear(BgTop);
                var r = new Rectangle(1, 1, Width - 2, Height - 2);
                using (var p = RoundedRect(r, radius))
                using (var b = new SolidBrush(isHovered ? hover : fill))
                {
                    g.FillPath(b, p);
                    using (var pen = new Pen(Focused ? Color.White : border, Focused ? 2f : 1f))
                        g.DrawPath(pen, p);
                }
                using (var f = new Font("Segoe UI", 9.5f, FontStyle.Bold))
                    TextRenderer.DrawText(g, Text, f, ClientRectangle, text,
                        TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter);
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
                var g = e.Graphics;
                g.SmoothingMode = SmoothingMode.AntiAlias;
                g.TextRenderingHint = System.Drawing.Text.TextRenderingHint.ClearTypeGridFit;
                g.Clear(BgTop);
                var r = new Rectangle(2, 2, Width - 4, Height - 4);
                var c1 = isHovered ? ControlPaint.Light(topColor, 0.08f) : topColor;
                var c2 = isHovered ? ControlPaint.Light(bottomColor, 0.08f) : bottomColor;
                using (var p = RoundedRect(r, 20))
                using (var b = new LinearGradientBrush(r, c1, c2, 135f))
                {
                    g.FillPath(b, p);
                    using (var pen = new Pen(Focused ? Color.White : Color.FromArgb(80, 255, 255, 255), Focused ? 3f : 1.25f))
                        g.DrawPath(pen, p);
                }

                // Mode badge pill in top-right
                using (var fBadge = new Font("Segoe UI", 8.5f, FontStyle.Bold))
                {
                    var bsz = TextRenderer.MeasureText(badge, fBadge);
                    var br = new Rectangle(Width - bsz.Width - 36, 22, bsz.Width + 16, 24);
                    using (var bp = RoundedRect(br, 11))
                    using (var bb = new SolidBrush(Color.FromArgb(30, ink)))
                        g.FillPath(bb, bp);
                    TextRenderer.DrawText(g, badge, fBadge, br, ink,
                        TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter);
                }

                float s = 0.70f;
                using (var pen = new Pen(ink, 8f * s) { StartCap = LineCap.Flat, EndCap = LineCap.Flat })
                {
                    if (multi)
                    {
                        Action<float, float, float, float, float> pair = (cx1, cx2, cy, ls, rs) =>
                        {
                            g.DrawLine(pen, 26 + ls * s, 20 + cy * s, 26 + (ls + 18) * s, 20 + cy * s);
                            g.DrawLine(pen, 26 + rs * s, 20 + cy * s, 26 + (rs + 18) * s, 20 + cy * s);
                            g.DrawEllipse(pen, 26 + (cx1 - 22) * s, 20 + (cy - 22) * s, 44 * s, 44 * s);
                            g.DrawEllipse(pen, 26 + (cx2 - 22) * s, 20 + (cy - 22) * s, 44 * s, 44 * s);
                        };
                        pair(46, 94, 38, 4, 118);
                        pair(218, 266, 38, 176, 290);
                        pair(132, 180, 90, 90, 204);
                    }
                    else
                    {
                        g.DrawLine(pen, 26 + 4 * s, 20 + 60 * s, 26 + 26 * s, 20 + 60 * s);
                        g.DrawLine(pen, 26 + 130 * s, 20 + 60 * s, 26 + 152 * s, 20 + 60 * s);
                        g.DrawEllipse(pen, 26 + 25 * s, 20 + 35 * s, 50 * s, 50 * s);
                        g.DrawEllipse(pen, 26 + 81 * s, 20 + 35 * s, 50 * s, 50 * s);
                    }
                }
                using (var fTitle = new Font("Segoe UI", 24f, FontStyle.Bold))
                using (var fSub = new Font("Segoe UI", 10.5f, FontStyle.Regular))
                using (var bInk = new SolidBrush(ink))
                {
                    g.DrawString(heading, fTitle, bInk, 26, Height - 104);
                    var subRect = new Rectangle(28, Height - 56, Width - 56, 40);
                    TextRenderer.DrawText(g, subtitle, fSub, subRect, ink,
                        TextFormatFlags.Left | TextFormatFlags.WordBreak);
                }
            }
        }
    }
}
