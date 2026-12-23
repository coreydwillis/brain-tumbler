using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Windows.Forms;

namespace PsychonautsLauncher
{
    /// <summary>
    /// Brain Tumbler unified home screen matching the Combined Launcher Design mockup:
    /// dark #1d1f24 canvas, Brain Tumbler header + Settings button, side-by-side gold
    /// Single Player and cyan Multiplayer hero cards with Raz goggles artwork, and bottom
    /// status bar with Change Game Copy. Uses focusable child Button controls for full
    /// keyboard and screen-reader accessibility.
    /// </summary>
    class BrainTumblerHomePanel : Panel
    {
        static readonly Color BgCanvas = Color.FromArgb(0x1d, 0x1f, 0x24);
        static readonly Color CardDark = Color.FromArgb(0x2a, 0x2d, 0x35);
        static readonly Color BtnDark = Color.FromArgb(0x35, 0x39, 0x44);
        static readonly Color BtnHover = Color.FromArgb(0x3f, 0x44, 0x52);
        static readonly Color BorderMuted = Color.FromArgb(0x56, 0x5b, 0x68);
        static readonly Color GoldCard = Color.FromArgb(0xf2, 0xb6, 0x3a);
        static readonly Color GoldHover = Color.FromArgb(0xf7, 0xc3, 0x55);
        static readonly Color GoldInk = Color.FromArgb(0x1c, 0x16, 0x08);
        static readonly Color CyanCard = Color.FromArgb(0x55, 0xc7, 0xd9);
        static readonly Color CyanHover = Color.FromArgb(0x6c, 0xd1, 0xe1);
        static readonly Color CyanInk = Color.FromArgb(0x06, 0x19, 0x1d);
        static readonly Color TextPrimary = Color.FromArgb(0xf4, 0xf4, 0xf6);
        static readonly Color TextSecondary = Color.FromArgb(0xc3, 0xc7, 0xd1);

        public event Action SinglePlayerClicked;
        public event Action MultiplayerClicked;
        public event Action SettingsClicked;
        public event Action ChangeGameCopyClicked;

        string statusTitle = "Ready to play";
        string statusSubtitle = "Checking your Psychonauts copy...";
        Rectangle rectStatus;

        readonly StyledButton btnSettings;
        readonly HeroCardButton btnSingle;
        readonly HeroCardButton btnMulti;
        readonly StyledButton btnChangeCopy;

        public BrainTumblerHomePanel()
        {
            DoubleBuffered = true;
            SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.UserPaint | ControlStyles.ResizeRedraw | ControlStyles.OptimizedDoubleBuffer, true);
            BackColor = BgCanvas;

            btnSettings = new StyledButton("Settings", CardDark, BtnHover, BorderMuted, TextPrimary, 8)
            {
                AccessibleName = "Settings",
                TabIndex = 0,
            };
            btnSettings.Click += (o, e) => { if (SettingsClicked != null) SettingsClicked(); };

            btnSingle = new HeroCardButton("Single Player", "Play the original story", GoldCard, GoldHover, GoldInk, false)
            {
                AccessibleName = "Single Player - Play the original story",
                TabIndex = 1,
            };
            btnSingle.Click += (o, e) => { if (SinglePlayerClicked != null) SinglePlayerClicked(); };

            btnMulti = new HeroCardButton("Multiplayer", "Host or join a game with friends", CyanCard, CyanHover, CyanInk, true)
            {
                AccessibleName = "Multiplayer - Host or join a game with friends",
                TabIndex = 2,
            };
            btnMulti.Click += (o, e) => { if (MultiplayerClicked != null) MultiplayerClicked(); };

            btnChangeCopy = new StyledButton("Change Game Copy", BtnDark, BtnHover, Color.Transparent, TextPrimary, 8)
            {
                AccessibleName = "Change Game Copy",
                TabIndex = 3,
            };
            btnChangeCopy.Click += (o, e) => { if (ChangeGameCopyClicked != null) ChangeGameCopyClicked(); };

            Controls.Add(btnSettings);
            Controls.Add(btnSingle);
            Controls.Add(btnMulti);
            Controls.Add(btnChangeCopy);
            LayoutChildren();
        }

        public void SetStatus(string title, string subtitle)
        {
            statusTitle = title ?? "";
            statusSubtitle = subtitle ?? "";
            Invalidate();
        }

        protected override void OnResize(EventArgs e)
        {
            base.OnResize(e);
            LayoutChildren();
        }

        void LayoutChildren()
        {
            int padX = Math.Max(32, (Width - 1040) / 2);
            int innerW = Math.Max(400, Width - padX * 2);

            btnSettings.Bounds = new Rectangle(padX + innerW - 116, 22, 116, 42);

            int cardsTop = Math.Max(110, (Height - 380) / 2);
            int gap = 24;
            int cardW = (innerW - gap) / 2;
            int cardH = Math.Min(300, Math.Max(230, Height - cardsTop - 130));
            btnSingle.Bounds = new Rectangle(padX, cardsTop, cardW, cardH);
            btnMulti.Bounds = new Rectangle(padX + cardW + gap, cardsTop, innerW - cardW - gap, cardH);

            int statusTop = btnSingle.Bottom + 24;
            rectStatus = new Rectangle(padX, statusTop, innerW, 74);
            btnChangeCopy.Bounds = new Rectangle(rectStatus.Right - 176, rectStatus.Top + 16, 158, 42);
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

            int padX = btnSingle.Left;
            using (var fTitle = new Font("Segoe UI", 18f, FontStyle.Bold))
            using (var fSub = new Font("Segoe UI", 10.5f, FontStyle.Regular))
            using (var fStatusTitle = new Font("Segoe UI", 10.5f, FontStyle.Bold))
            using (var bPrimary = new SolidBrush(TextPrimary))
            using (var bSecondary = new SolidBrush(TextSecondary))
            {
                g.DrawString("Brain Tumbler", fTitle, bPrimary, padX, 18);
                g.DrawString("Launcher and multiplayer for Psychonauts", fSub, bSecondary, padX, 50);

                using (var p = RoundedRect(rectStatus, 12))
                using (var b = new SolidBrush(CardDark))
                    g.FillPath(b, p);
                g.DrawString(statusTitle, fStatusTitle, bPrimary, rectStatus.X + 20, rectStatus.Y + 14);
                var subRect = new Rectangle(rectStatus.X + 20, rectStatus.Y + 38, rectStatus.Width - 210, 26);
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
                g.Clear(Parent != null ? Parent.BackColor : BgCanvas);
                var r = new Rectangle(1, 1, Width - 2, Height - 2);
                using (var p = RoundedRect(r, radius))
                using (var b = new SolidBrush(isHovered ? hover : fill))
                {
                    g.FillPath(b, p);
                    if (border.A > 0)
                    {
                        using (var pen = new Pen(Focused ? Color.White : border, Focused ? 2f : 1f))
                            g.DrawPath(pen, p);
                    }
                    else if (Focused)
                    {
                        using (var pen = new Pen(Color.White, 2f))
                            g.DrawPath(pen, p);
                    }
                }
                using (var f = new Font("Segoe UI", 10f, FontStyle.Regular))
                    TextRenderer.DrawText(g, Text, f, ClientRectangle, text,
                        TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter);
            }
        }

        class HeroCardButton : Button
        {
            readonly string heading, subtitle;
            readonly Color fill, hover, ink;
            readonly bool multi;
            bool isHovered;

            public HeroCardButton(string heading, string subtitle, Color fill, Color hover, Color ink, bool multi)
            {
                this.heading = heading;
                this.subtitle = subtitle;
                this.fill = fill;
                this.hover = hover;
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
                g.Clear(BgCanvas);
                var r = new Rectangle(2, 2, Width - 4, Height - 4);
                using (var p = RoundedRect(r, 18))
                using (var b = new SolidBrush(isHovered ? hover : fill))
                {
                    g.FillPath(b, p);
                    if (Focused)
                    {
                        using (var pen = new Pen(Color.White, 3f))
                            g.DrawPath(pen, p);
                    }
                }
                float s = 0.72f;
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
                using (var fTitle = new Font("Segoe UI", 26f, FontStyle.Bold))
                using (var fSub = new Font("Segoe UI", 12f, FontStyle.Regular))
                using (var bInk = new SolidBrush(ink))
                {
                    g.DrawString(heading, fTitle, bInk, 28, Height - 98);
                    g.DrawString(subtitle, fSub, bInk, 30, Height - 46);
                }
            }
        }
    }
}
