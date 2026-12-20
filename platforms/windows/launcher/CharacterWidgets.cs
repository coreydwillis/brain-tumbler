using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Windows.Forms;

namespace PsyCoopDX
{
    sealed class CharacterCard : Control
    {
        public readonly CharacterEntry Entry;
        public readonly string SearchKey;
        Image portrait;
        bool selected;
        bool hover;
        int portraitSize = 48;

        public event EventHandler Chosen;

        public CharacterCard(CharacterEntry entry)
        {
            Entry = entry;
            SearchKey = (entry.Id + " " + entry.DisplayName + " " + entry.Role).ToLowerInvariant();
            SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.UserPaint |
                ControlStyles.OptimizedDoubleBuffer | ControlStyles.ResizeRedraw, true);
            BackColor = Theme.Window;
            Cursor = Cursors.Hand;
            TabStop = true;
        }

        public bool Selected
        {
            get { return selected; }
            set { if (selected != value) { selected = value; Invalidate(); } }
        }

        public int PortraitSize
        {
            get { return portraitSize; }
            set { if (portraitSize != value) { portraitSize = value; Invalidate(); } }
        }

        public void SetPortrait(Image img)
        {
            portrait = img;
            Invalidate();
        }

        protected override void OnPaintBackground(PaintEventArgs pevent) { }
        protected override void OnMouseEnter(EventArgs e) { hover = true; Invalidate(); base.OnMouseEnter(e); }
        protected override void OnMouseLeave(EventArgs e) { hover = false; Invalidate(); base.OnMouseLeave(e); }
        protected override void OnMouseClick(MouseEventArgs e)
        {
            if (e.Button == MouseButtons.Left && Chosen != null) Chosen(this, EventArgs.Empty);
            base.OnMouseClick(e);
        }
        protected override void OnKeyDown(KeyEventArgs e)
        {
            if ((e.KeyCode == Keys.Enter || e.KeyCode == Keys.Space) && Chosen != null)
            {
                Chosen(this, EventArgs.Empty);
                e.Handled = true;
            }
            base.OnKeyDown(e);
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            var g = e.Graphics;
            g.Clear(Theme.Window);
            g.SmoothingMode = SmoothingMode.AntiAlias;
            g.PixelOffsetMode = PixelOffsetMode.HighQuality;
            g.InterpolationMode = InterpolationMode.HighQualityBicubic;

            var bg = selected
                ? Theme.Blend(Theme.Card, Theme.Accent, 0.16)
                : (hover ? Theme.CardLit : Theme.Card);
            var border = selected ? Theme.Accent : (hover ? Theme.StrongStroke : Theme.CardStroke);
            float borderW = selected ? 2f : 1f;

            var rect = new RectangleF(1f, 1f, Width - 2.5f, Height - 2.5f);
            using (var path = Theme.Round(rect, Theme.S(8)))
            using (var br = new SolidBrush(bg))
            using (var pen = new Pen(border, borderW))
            {
                g.FillPath(br, path);
                g.DrawPath(pen, path);
            }

            int av = Theme.S(portraitSize);
            bool vertical = portraitSize >= 64;
            if (vertical)
            {
                int topPad = Theme.S(12);
                var avRect = new Rectangle((Width - av) / 2, topPad, av, av);
                DrawAvatar(g, avRect, Entry, portrait);

                int padX = Theme.S(10);
                int textW = Math.Max(20, Width - padX * 2);
                var nameRect = new Rectangle(padX, avRect.Bottom + Theme.S(8), textW, Theme.S(20));
                var roleRect = new Rectangle(padX, nameRect.Bottom + Theme.S(1), textW, Theme.S(16));

                TextRenderer.DrawText(g, Entry.DisplayName, Theme.BodyStrong, nameRect, Theme.Text,
                    TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter | TextFormatFlags.EndEllipsis | TextFormatFlags.NoPrefix);
                TextRenderer.DrawText(g, Entry.Role, Theme.Caption, roleRect, Theme.TextSecondary,
                    TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter | TextFormatFlags.EndEllipsis | TextFormatFlags.NoPrefix);
            }
            else
            {
                int pad = Theme.S(10);
                var avRect = new Rectangle(pad, (Height - av) / 2, av, av);
                DrawAvatar(g, avRect, Entry, portrait);

                int textX = avRect.Right + Theme.S(10);
                int rightPad = selected ? Theme.S(26) : Theme.S(10);
                int textW = Math.Max(20, Width - textX - rightPad);
                int midY = Height / 2;
                var nameRect = new Rectangle(textX, midY - Theme.S(20), textW, Theme.S(20));
                var roleRect = new Rectangle(textX, midY + Theme.S(1), textW, Theme.S(17));

                TextRenderer.DrawText(g, Entry.DisplayName, Theme.BodyStrong, nameRect, Theme.Text,
                    TextFormatFlags.Left | TextFormatFlags.VerticalCenter | TextFormatFlags.EndEllipsis | TextFormatFlags.NoPrefix);
                TextRenderer.DrawText(g, Entry.Role, Theme.Caption, roleRect, Theme.TextSecondary,
                    TextFormatFlags.Left | TextFormatFlags.VerticalCenter | TextFormatFlags.EndEllipsis | TextFormatFlags.NoPrefix);
            }

            if (selected)
            {
                using (var f = Theme.Icons(11f))
                {
                    var checkRect = new Rectangle(Width - Theme.S(24), Theme.S(8), Theme.S(16), Theme.S(16));
                    TextRenderer.DrawText(g, "\uE73E", f, checkRect, Theme.AccentText,
                        TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter);
                }
            }
        }

        public static void DrawAvatar(Graphics g, Rectangle rect, CharacterEntry entry, Image portrait)
        {
            using (var circle = new GraphicsPath())
            {
                circle.AddEllipse(rect);
                if (portrait != null)
                {
                    var state = g.Save();
                    g.SetClip(circle);
                    g.DrawImage(portrait, rect);
                    g.Restore(state);
                }
                else
                {
                    using (var br = new SolidBrush(entry.AccentColor))
                        g.FillPath(br, circle);
                    string initial = string.IsNullOrEmpty(entry.DisplayName) ? "?" : entry.DisplayName.Substring(0, 1).ToUpperInvariant();
                    using (var f = new Font(Theme.BodyStrong.FontFamily, Math.Max(10f, rect.Height * 0.36f), FontStyle.Bold, GraphicsUnit.Pixel))
                    {
                        var lum = entry.AccentColor.R * 0.299 + entry.AccentColor.G * 0.587 + entry.AccentColor.B * 0.114;
                        var fg = lum > 155 ? Color.FromArgb(24, 24, 28) : Color.White;
                        TextRenderer.DrawText(g, initial, f, rect, fg,
                            TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter | TextFormatFlags.NoPrefix);
                    }
                }
                using (var pen = new Pen(Color.FromArgb(90, entry.AccentColor), 1.5f))
                    g.DrawPath(pen, circle);
            }
        }
    }

    sealed class ProfileSummaryBar : Control
    {
        CharacterEntry entry = PsyCoopData.Characters[0];
        string playerName = "Raz";
        Image portrait;
        readonly FluentButton editBtn;
        readonly string verb;

        public event EventHandler EditRequested;

        public ProfileSummaryBar(string verb)
        {
            this.verb = verb;
            SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.UserPaint |
                ControlStyles.OptimizedDoubleBuffer | ControlStyles.ResizeRedraw, true);
            BackColor = Theme.Window;
            editBtn = Theme.Button("Edit Profile", false, Theme.GlyphPeople).Fit(132);
            editBtn.Anchor = AnchorStyles.Top | AnchorStyles.Right;
            editBtn.Click += (o, e) => { if (EditRequested != null) EditRequested(this, EventArgs.Empty); };
            Controls.Add(editBtn);
        }

        public void UpdateProfile(string name, CharacterEntry ch, Image img)
        {
            playerName = string.IsNullOrWhiteSpace(name) ? "Raz" : name.Trim();
            entry = ch ?? PsyCoopData.Characters[0];
            portrait = img;
            Invalidate();
        }

        protected override void OnPaintBackground(PaintEventArgs pevent) { }

        protected override void OnLayout(LayoutEventArgs levent)
        {
            base.OnLayout(levent);
            if (editBtn != null)
                editBtn.Location = new Point(Width - editBtn.Width - Theme.S(12), (Height - editBtn.Height) / 2);
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            var g = e.Graphics;
            g.Clear(Theme.Window);
            g.SmoothingMode = SmoothingMode.AntiAlias;
            g.PixelOffsetMode = PixelOffsetMode.HighQuality;
            g.InterpolationMode = InterpolationMode.HighQualityBicubic;

            var rect = new RectangleF(0.5f, 0.5f, Width - 1.5f, Height - 1.5f);
            using (var path = Theme.Round(rect, Theme.S(8)))
            using (var br = new SolidBrush(Theme.Card))
            using (var pen = new Pen(Theme.CardStroke, 1f))
            {
                g.FillPath(br, path);
                g.DrawPath(pen, path);
            }

            int av = Theme.S(36);
            int pad = Theme.S(12);
            var avRect = new Rectangle(pad, (Height - av) / 2, av, av);
            CharacterCard.DrawAvatar(g, avRect, entry, portrait);

            int textX = avRect.Right + Theme.S(12);
            int textW = Math.Max(40, (editBtn != null ? editBtn.Left : Width) - textX - Theme.S(12));
            var titleRect = new Rectangle(textX, Theme.S(9), textW, Theme.S(20));
            var subRect = new Rectangle(textX, Theme.S(29), textW, Theme.S(18));

            TextRenderer.DrawText(g, verb + " " + playerName, Theme.BodyStrong, titleRect, Theme.Text,
                TextFormatFlags.Left | TextFormatFlags.VerticalCenter | TextFormatFlags.EndEllipsis | TextFormatFlags.NoPrefix);
            TextRenderer.DrawText(g, entry.DisplayName + "  \u00B7  " + entry.Role, Theme.Caption, subRect, Theme.TextSecondary,
                TextFormatFlags.Left | TextFormatFlags.VerticalCenter | TextFormatFlags.EndEllipsis | TextFormatFlags.NoPrefix);
        }
    }
}
