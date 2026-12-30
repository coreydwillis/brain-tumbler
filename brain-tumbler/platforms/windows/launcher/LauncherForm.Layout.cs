using System;
using System.Collections.Generic;
using System.Drawing;
using System.Linq;
using System.Windows.Forms;

namespace BrainTumbler
{
    // A card with a title and what it does on the left, and controls on the right
    class RowCard : Surface
    {
        public readonly InkLabel Title, Help;

        public RowCard(string title, string help)
        {
            IsCard = true;
            Title = Theme.Label(title, Theme.BodyStrong);
            Title.Location = new Point(16, 10);
            Help = Theme.Label(help, Theme.Caption, Ink.Secondary);
            Help.Location = new Point(16, 32);
            Title.AutoSize = Help.AutoSize = false; // Fit() sizes them
            Controls.Add(Title);
            Controls.Add(Help);
        }

        // Wraps the text where the controls start, and makes the card high enough for it
        public void Fit()
        {
            var others = Controls.Cast<Control>().Where(c => c != Title && c != Help).ToList();
            int edge = others.Select(c => c.Left - Theme.S(12)).Concat(new[] { Width - Theme.S(16) }).Min();
            int left = Theme.S(16), width = Math.Max(Theme.S(80), edge - left), gap = Theme.S(2);
            int title = TextHeight(Title, width), help = Help.Text.Length > 0 ? TextHeight(Help, width) : 0;
            int text = title + (help > 0 ? gap + help : 0);
            Height = Math.Max(Theme.S(58), text + Theme.S(19));
            int top = (Height - text) / 2;
            Title.Bounds = new Rectangle(left, top, width, title);
            Help.Bounds = new Rectangle(left, top + title + gap, width, help);
            foreach (var control in others) control.Top = (Height - control.Height) / 2;
        }

        public static int TextHeight(InkLabel label, int width)
        {
            return TextRenderer.MeasureText(label.Text, label.Font, new Size(width, 0),
                TextFormatFlags.WordBreak | TextFormatFlags.TextBoxControl | TextFormatFlags.NoPrefix).Height;
        }
    }

    // Puts the rows of a settings page under each other. A page adds its rows in order. The `y` they start with
    // is only a first guess: LayoutPage() moves them once it knows how high their text is.
    partial class LauncherForm
    {
        readonly HashSet<Control> hiddenRows = new HashSet<Control>();
        readonly HashSet<Surface> layoutSuspendedPages = new HashSet<Surface>();
        readonly HashSet<Surface> layoutDirtyPages = new HashSet<Surface>();
        bool scaled;

        Surface NewPage()
        {
            var page = new Surface
            {
                Size = new Size(content.Width, content.Height),
                Padding = new Padding(0, 0, 12, 16),
            };
            page.Layout += (o, e) => LayoutPage(page);
            page.SizeChanged += (o, e) => LayoutPage(page);
            page.ControlAdded += (o, e) =>
            {
                var card = e.Control as RowCard;
                if (card != null) card.Help.TextChanged += (s, a) => LayoutPage(page);
                else if (e.Control is InfoBar) e.Control.TextChanged += (s, a) => LayoutPage(page);
            };
            return page;
        }

        void LayoutPage(Surface page)
        {
            if (!scaled || page.Width <= 0) return;
            if (layoutSuspendedPages.Contains(page))
            {
                layoutDirtyPages.Add(page);
                return;
            }
            // Leaves room for the scroll bar even when there is none, so that cards keep their width when rows are hidden
            int width = Math.Max(Theme.S(240), page.Width - SystemInformation.VerticalScrollBarWidth - Theme.S(20));
            page.SuspendLayout();
            int y = Theme.S(4) + page.AutoScrollPosition.Y;
            bool first = true;
            foreach (Control row in page.Controls)
            {
                bool heading = row is InkLabel;
                if (!heading) row.Width = width;
                if (hiddenRows.Contains(row)) continue;
                if (heading && !first) y += Theme.S(8);
                first = false;
                row.Top = y;
                if (heading)
                {
                    y += Theme.S(26);
                    continue;
                }
                var card = row as RowCard;
                var note = row as InfoBar;
                if (card != null) card.Fit();
                else if (note != null) note.Fit();
                y += row.Height + Theme.S(6);
            }
            page.ResumeLayout(true);
        }

        // Updates row visibility without relayout, returning true if it changed
        bool SetRowVisible(Control row, bool show)
        {
            if (!(show ? hiddenRows.Remove(row) : hiddenRows.Add(row))) return false;
            row.Visible = show;
            return true;
        }

        // Rows that don't apply are hidden, and the ones below move up
        void ShowRow(Control row, bool show)
        {
            if (SetRowVisible(row, show)) LayoutPage((Surface)row.Parent);
        }

        int AddHeading(Surface page, string text, int y)
        {
            var lbl = Theme.Label(text, Theme.BodyStrong);
            lbl.Location = new Point(4, y);
            page.Controls.Add(lbl);
            return y + 26;
        }

        Surface AddCard(Surface page, int y, int height)
        {
            var c = new Surface { IsCard = true };
            AddCard(page, y, height, c);
            return c;
        }

        void AddCard(Surface page, int y, int height, Control card)
        {
            card.Bounds = new Rectangle(4, y, CardW, height);
            card.Anchor = AnchorStyles.Top | AnchorStyles.Left;
            page.Controls.Add(card);
        }

        // `controls` go on the right, last one first
        RowCard AddRow(Surface page, int y, string title, string help, params Control[] controls)
        {
            var card = new RowCard(title, help);
            AddCard(page, y, 58, card);
            int right = card.Width - 16;
            foreach (var control in controls)
            {
                control.Location = new Point(right - control.Width, 13);
                control.Anchor = AnchorStyles.Top | AnchorStyles.Right;
                control.AccessibleName = control is FluentButton ? control.Text : title;
                card.Controls.Add(control);
                right -= control.Width + 8;
            }
            return card;
        }

        int AddNote(Surface page, int y, string text)
        {
            AddCard(page, y, 48, new InfoBar { Severity = Severity.Info, Text = text });
            return y + 54;
        }

        // Buttons under each other look uneven when each is only as wide as its own text
        static void MatchWidths(params FluentButton[] buttons)
        {
            int width = buttons.Max(b => b.Width);
            foreach (var button in buttons)
                button.SetBounds(button.Right - width, button.Top, width, button.Height);
        }

        // Fails when text on a settings page is cut off or covered, or when the rows aren't evenly spaced
        public void VerifyLayout()
        {
            var levels = cutLevels;
            var hidden = hiddenRows.ToList();
            var originalSize = Size;
            var problems = new List<string>();
            WaitForCutLevels();
            try
            {
                foreach (var row in hidden) ShowRow(row, true);
                ShowCutLevels(SampleCutLevels);
                foreach (var size in new[] { MinimumSize, originalSize, new Size(originalSize.Width * 5 / 4, originalSize.Height) })
                {
                    Size = size;
                    PerformLayout();
                    for (int i = 0; i < pages.Count; i++)
                    {
                        ShowPage(i);
                        WaitForCutLevels();
                        if (i == CutContentPageIndex) ShowCutLevels(SampleCutLevels);
                        problems.AddRange(LayoutProblems(pages[i]).Select(p => pageNames[i] + " at " + Size + ": " + p));
                    }
                }
            }
            finally
            {
                Size = originalSize;
                ShowCutLevels(levels);
                foreach (var row in hidden) ShowRow(row, false);
            }
            if (problems.Count > 0) throw new InvalidOperationException(string.Join(Environment.NewLine, problems));
        }

        static IEnumerable<string> LayoutProblems(Surface page)
        {
            Control above = null;
            foreach (Control row in page.Controls)
            {
                if (!row.Visible) continue;
                if (above != null)
                {
                    int gap = above is InkLabel ? row.Top - above.Top - Theme.S(26) : row.Top - above.Bottom;
                    int wanted = above is InkLabel ? 0 : row is InkLabel ? Theme.S(8) + Theme.S(6) : Theme.S(6);
                    if (gap != wanted) yield return "the gap above \"" + RowName(row) + "\" is " + gap + ", not " + wanted;
                }
                above = row;

                var bar = row as InfoBar;
                if (bar != null)
                {
                    var room = bar.TextBounds;
                    var needs = TextRenderer.MeasureText(bar.Text, bar.Font, new Size(room.Width, 0), TextFormatFlags.WordBreak | TextFormatFlags.NoPrefix);
                    if (needs.Height > room.Height) yield return "\"" + bar.Text + "\" needs " + needs.Height + " and has " + room.Height;
                    int below = bar.Height - room.Top - needs.Height;
                    if (needs.Height > Theme.S(24) && below > room.Top + Theme.S(2)) yield return "\"" + bar.Text + "\" has " + below + " under it, and " + room.Top + " above";
                }
                var inside = row.ClientRectangle;
                var controls = row.Controls.Cast<Control>().Where(c => c.Visible && (c.Text.Length > 0 || !(c is InkLabel))).ToList();
                for (int i = 0; i < controls.Count; i++)
                {
                    var label = controls[i] as InkLabel;
                    if (label != null && !label.AutoSize && RowCard.TextHeight(label, label.Width) > label.Height) yield return "\"" + label.Text + "\" is cut off";
                    if (!inside.Contains(controls[i].Bounds)) yield return "\"" + controls[i].Text + "\" sticks out of \"" + RowName(row) + "\"";
                    if (bar != null && bar.TextBounds.IntersectsWith(controls[i].Bounds)) yield return "\"" + controls[i].Text + "\" covers \"" + bar.Text + "\"";
                    for (int j = i + 1; j < controls.Count; j++)
                        if (controls[i].Bounds.IntersectsWith(controls[j].Bounds))
                            yield return "\"" + controls[i].Text + "\" and \"" + controls[j].Text + "\" overlap in \"" + RowName(row) + "\"";
                }
            }
        }

        static string RowName(Control row)
        {
            var card = row as RowCard;
            return card != null ? card.Title.Text : row.Text.Length > 0 ? row.Text : row.GetType().Name;
        }
    }
}
