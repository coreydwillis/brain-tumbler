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
    /// status bar with Change Game Copy.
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
        int hovered = 0; // 1=settings, 2=single, 3=multi, 4=changeCopy

        Rectangle rectSettings, rectSingle, rectMulti, rectStatus, rectChangeCopy;

        public BrainTumblerHomePanel()
        {
            DoubleBuffered = true;
            SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.UserPaint | ControlStyles.ResizeRedraw | ControlStyles.OptimizedDoubleBuffer, true);
            BackColor = BgCanvas;
            Cursor = Cursors.Default;
        }

        public void SetStatus(string title, string subtitle)
        {
            statusTitle = title ?? "";
            statusSubtitle = subtitle ?? "";
            Invalidate();
        }

        void ComputeLayout()
        {
            int padX = Math.Max(32, (Width - 1040) / 2);
            int innerW = Math.Max(400, Width - padX * 2);

            rectSettings = new Rectangle(padX + innerW - 116, 22, 116, 42);

            int cardsTop = Math.Max(110, (Height - 380) / 2);
            int gap = 24;
            int cardW = (innerW - gap) / 2;
            int cardH = Math.Min(300, Math.Max(230, Height - cardsTop - 130));
            rectSingle = new Rectangle(padX, cardsTop, cardW, cardH);
            rectMulti = new Rectangle(padX + cardW + gap, cardsTop, innerW - cardW - gap, cardH);

            int statusTop = rectSingle.Bottom + 24;
            rectStatus = new Rectangle(padX, statusTop, innerW, 74);
            rectChangeCopy = new Rectangle(rectStatus.Right - 176, rectStatus.Top + 16, 158, 42);
        }

        int HitTest(Point p)
        {
            if (rectSettings.Contains(p)) return 1;
            if (rectSingle.Contains(p)) return 2;
            if (rectMulti.Contains(p)) return 3;
            if (rectChangeCopy.Contains(p)) return 4;
            return 0;
        }

        protected override void OnMouseMove(MouseEventArgs e)
        {
            base.OnMouseMove(e);
            int h = HitTest(e.Location);
            if (h != hovered)
            {
                hovered = h;
                Cursor = h != 0 ? Cursors.Hand : Cursors.Default;
                Invalidate();
            }
        }

        protected override void OnMouseLeave(EventArgs e)
        {
            base.OnMouseLeave(e);
            if (hovered != 0)
            {
                hovered = 0;
                Cursor = Cursors.Default;
                Invalidate();
            }
        }

        protected override void OnMouseClick(MouseEventArgs e)
        {
            base.OnMouseClick(e);
            if (e.Button != MouseButtons.Left) return;
            switch (HitTest(e.Location))
            {
                case 1: if (SettingsClicked != null) SettingsClicked(); break;
                case 2: if (SinglePlayerClicked != null) SinglePlayerClicked(); break;
                case 3: if (MultiplayerClicked != null) MultiplayerClicked(); break;
                case 4: if (ChangeGameCopyClicked != null) ChangeGameCopyClicked(); break;
            }
        }

        static GraphicsPath RoundedRect(Rectangle r, int radius)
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

        static void DrawSingleGoggles(Graphics g, float ox, float oy, float s, Color color)
        {
            using (var pen = new Pen(color, 8f * s) { StartCap = LineCap.Flat, EndCap = LineCap.Flat })
            {
                g.DrawLine(pen, ox + 4 * s, oy + 60 * s, ox + 26 * s, oy + 60 * s);
                g.DrawLine(pen, ox + 130 * s, oy + 60 * s, ox + 152 * s, oy + 60 * s);
                g.DrawEllipse(pen, ox + 25 * s, oy + 35 * s, 50 * s, 50 * s);
                g.DrawEllipse(pen, ox + 81 * s, oy + 35 * s, 50 * s, 50 * s);
            }
        }

        static void DrawMultiGoggles(Graphics g, float ox, float oy, float s, Color color)
        {
            using (var pen = new Pen(color, 8f * s) { StartCap = LineCap.Flat, EndCap = LineCap.Flat })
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

        protected override void OnPaint(PaintEventArgs e)
        {
            base.OnPaint(e);
            ComputeLayout();
            var g = e.Graphics;
            g.SmoothingMode = SmoothingMode.AntiAlias;
            g.TextRenderingHint = System.Drawing.Text.TextRenderingHint.ClearTypeGridFit;

            int padX = rectSingle.X;
            using (var fTitle = new Font("Segoe UI", 18f, FontStyle.Bold))
            using (var fSub = new Font("Segoe UI", 10.5f, FontStyle.Regular))
            using (var fCardTitle = new Font("Segoe UI", 26f, FontStyle.Bold))
            using (var fCardSub = new Font("Segoe UI", 12f, FontStyle.Regular))
            using (var fBtn = new Font("Segoe UI", 10f, FontStyle.Regular))
            using (var fStatusTitle = new Font("Segoe UI", 10.5f, FontStyle.Bold))
            using (var bPrimary = new SolidBrush(TextPrimary))
            using (var bSecondary = new SolidBrush(TextSecondary))
            {
                g.DrawString("Brain Tumbler", fTitle, bPrimary, padX, 18);
                g.DrawString("Launcher and multiplayer for Psychonauts", fSub, bSecondary, padX, 50);

                // Settings button
                using (var p = RoundedRect(rectSettings, 8))
                using (var b = new SolidBrush(hovered == 1 ? BtnHover : CardDark))
                using (var pen = new Pen(BorderMuted, 1f))
                {
                    g.FillPath(b, p);
                    g.DrawPath(pen, p);
                }
                TextRenderer.DrawText(g, "Settings", fBtn, rectSettings, TextPrimary,
                    TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter);

                // Single Player card
                using (var p = RoundedRect(rectSingle, 18))
                using (var b = new SolidBrush(hovered == 2 ? GoldHover : GoldCard))
                    g.FillPath(b, p);
                DrawSingleGoggles(g, rectSingle.X + 26, rectSingle.Y + 20, 0.72f, GoldInk);
                using (var bInk = new SolidBrush(GoldInk))
                {
                    g.DrawString("Single Player", fCardTitle, bInk, rectSingle.X + 28, rectSingle.Bottom - 98);
                    g.DrawString("Play the original story", fCardSub, bInk, rectSingle.X + 30, rectSingle.Bottom - 46);
                }

                // Multiplayer card
                using (var p = RoundedRect(rectMulti, 18))
                using (var b = new SolidBrush(hovered == 3 ? CyanHover : CyanCard))
                    g.FillPath(b, p);
                DrawMultiGoggles(g, rectMulti.X + 26, rectMulti.Y + 20, 0.72f, CyanInk);
                using (var bInk = new SolidBrush(CyanInk))
                {
                    g.DrawString("Multiplayer", fCardTitle, bInk, rectMulti.X + 28, rectMulti.Bottom - 98);
                    g.DrawString("Host or join a game with friends", fCardSub, bInk, rectMulti.X + 30, rectMulti.Bottom - 46);
                }

                // Bottom status bar
                using (var p = RoundedRect(rectStatus, 12))
                using (var b = new SolidBrush(CardDark))
                    g.FillPath(b, p);
                g.DrawString(statusTitle, fStatusTitle, bPrimary, rectStatus.X + 20, rectStatus.Y + 14);
                var subRect = new Rectangle(rectStatus.X + 20, rectStatus.Y + 38, rectStatus.Width - 210, 26);
                TextRenderer.DrawText(g, statusSubtitle, fSub, subRect, TextSecondary,
                    TextFormatFlags.Left | TextFormatFlags.VerticalCenter | TextFormatFlags.EndEllipsis);

                // Change Game Copy button
                using (var p = RoundedRect(rectChangeCopy, 8))
                using (var b = new SolidBrush(hovered == 4 ? BtnHover : BtnDark))
                    g.FillPath(b, p);
                TextRenderer.DrawText(g, "Change Game Copy", fBtn, rectChangeCopy, TextPrimary,
                    TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter);
            }
        }
    }
}
