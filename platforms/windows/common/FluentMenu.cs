using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Windows.Forms;

namespace BrainTumblerMultiplayer
{
    static class FluentMenu
    {
        public static void Apply(ContextMenuStrip menu, Control owner)
        {
            if (menu == null) return;
            StyleDropDown(menu);
            menu.Closed += (o, e) =>
            {
                if (owner != null && owner.IsHandleCreated && !owner.IsDisposed)
                {
                    try
                    {
                        owner.BeginInvoke(new Action(() =>
                        {
                            if (!menu.IsDisposed) menu.Dispose();
                        }));
                    }
                    catch (Exception) { }
                }
            };
        }

        static void StyleDropDown(ToolStripDropDownMenu dd)
        {
            dd.Renderer = new FluentMenuRenderer();
            dd.BackColor = Theme.Flyout;
            dd.ForeColor = Theme.Text;
            dd.Font = Theme.Body;
            dd.ShowImageMargin = false;
            dd.ShowCheckMargin = true;
            dd.DropShadowEnabled = true;
            dd.Padding = new Padding(Theme.S(4), Theme.S(4), Theme.S(4), Theme.S(4));
            dd.Opened += (o, e) =>
            {
                if (dd.IsHandleCreated && !dd.IsDisposed)
                    Theme.RoundPopup(dd.Handle);
            };
            foreach (ToolStripItem item in dd.Items)
            {
                item.ForeColor = Theme.Text;
                item.Font = Theme.Body;
                var mi = item as ToolStripMenuItem;
                if (mi != null)
                {
                    mi.Padding = new Padding(Theme.S(2), Theme.S(4), Theme.S(6), Theme.S(4));
                    var sub = mi.DropDown as ToolStripDropDownMenu;
                    if (sub != null && mi.HasDropDownItems)
                        StyleDropDown(sub);
                }
            }
        }

        sealed class FluentMenuRenderer : ToolStripRenderer
        {
            protected override void OnRenderToolStripBackground(ToolStripRenderEventArgs e)
            {
                using (var br = new SolidBrush(Theme.Flyout))
                    e.Graphics.FillRectangle(br, e.AffectedBounds);
            }

            protected override void OnRenderToolStripBorder(ToolStripRenderEventArgs e)
            {
                var r = e.AffectedBounds;
                using (var pen = new Pen(Theme.FlyoutStroke))
                    e.Graphics.DrawRectangle(pen, r.X, r.Y, r.Width - 1, r.Height - 1);
            }

            protected override void OnRenderMenuItemBackground(ToolStripItemRenderEventArgs e)
            {
                if (!e.Item.Selected || !e.Item.Enabled) return;
                var g = e.Graphics;
                g.SmoothingMode = SmoothingMode.AntiAlias;
                var r = new RectangleF(Theme.S(4), 1f, e.Item.Width - Theme.S(8), e.Item.Height - 2f);
                using (var path = Theme.Round(r, Theme.S(5)))
                using (var br = new SolidBrush(Theme.NavHover))
                    g.FillPath(br, path);
            }

            protected override void OnRenderItemText(ToolStripItemTextRenderEventArgs e)
            {
                e.TextColor = e.Item.Enabled ? Theme.Text : Theme.TextDisabled;
                e.TextFont = Theme.Body;
                base.OnRenderItemText(e);
            }

            protected override void OnRenderItemCheck(ToolStripItemImageRenderEventArgs e)
            {
                var rect = new Rectangle(e.ImageRectangle.X, 0, Math.Max(e.ImageRectangle.Width, Theme.S(18)), e.Item.Height);
                Theme.Glyph(e.Graphics, "\uE73E", Theme.Icon12, rect, Theme.AccentText);
            }

            protected override void OnRenderArrow(ToolStripArrowRenderEventArgs e)
            {
                var rect = new Rectangle(e.ArrowRectangle.X - Theme.S(2), 0, Math.Max(e.ArrowRectangle.Width, Theme.S(14)), e.Item.Height);
                Theme.Glyph(e.Graphics, "\uE76C", Theme.Icon12, rect, e.Item.Enabled ? Theme.TextSecondary : Theme.TextDisabled);
            }

            protected override void OnRenderSeparator(ToolStripSeparatorRenderEventArgs e)
            {
                int y = e.Item.Height / 2;
                using (var pen = new Pen(Theme.Divider))
                    e.Graphics.DrawLine(pen, Theme.S(10), y, e.Item.Width - Theme.S(10), y);
            }
        }
    }
}
