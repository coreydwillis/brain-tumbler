using System;
using System.Collections.Generic;
using System.Drawing;
using System.Linq;
using System.Windows.Forms;

namespace BrainTumbler
{
    partial class LauncherForm
    {
        readonly TextField settingsSearch = new TextField();
        readonly List<SettingsResult> searchResults = new List<SettingsResult>();
        InkLabel noSearchResults;

        void BuildSettingsSearch()
        {
            nav.AutoScroll = true;
            var caption = Theme.Label("Search settings", Theme.Caption, Ink.Secondary);
            caption.Location = new Point(8, 2);
            nav.Controls.Add(caption);
            settingsSearch.Bounds = new Rectangle(4, 22, NavW - 10, 32);
            settingsSearch.Box.AccessibleName = "Search settings";
            nav.Controls.Add(settingsSearch);
            noSearchResults = Theme.Label("No settings found", Theme.Caption, Ink.Secondary);
            noSearchResults.Location = new Point(8, 66);
            noSearchResults.Visible = false;
            nav.Controls.Add(noSearchResults);
            settingsSearch.Box.TextChanged += (o, e) => UpdateSettingsSearch();
            settingsSearch.Box.KeyDown += (o, e) =>
            {
                if (e.KeyCode == Keys.Enter && searchResults.Count > 0)
                {
                    OpenSettingsResult(searchResults[0].Item);
                    e.SuppressKeyPress = true;
                }
                else if (e.KeyCode == Keys.Escape)
                {
                    settingsSearch.Text = "";
                    e.SuppressKeyPress = true;
                }
                else if (e.KeyCode == Keys.Down && searchResults.Count > 0)
                {
                    searchResults[0].Focus();
                    e.SuppressKeyPress = true;
                }
            };
        }

        void UpdateSettingsSearch()
        {
            foreach (var result in searchResults)
            {
                nav.Controls.Remove(result);
                result.Dispose();
            }
            searchResults.Clear();
            nav.AutoScrollPosition = Point.Empty;
            bool searching = !string.IsNullOrWhiteSpace(settingsSearch.Text);
            foreach (var item in navItems) item.Visible = !searching;
            var matches = SettingsSearch.Find(settingsSearch.Text);
            noSearchResults.Visible = searching && matches.Length == 0;
            int top = Theme.S(62);
            for (int i = 0; i < matches.Length; i++)
            {
                int width = nav.ClientSize.Width - Theme.S(14) - SystemInformation.VerticalScrollBarWidth;
                var result = new SettingsResult(matches[i], width);
                result.Bounds = new Rectangle(Theme.S(4), top, width, result.PreferredHeight);
                top += result.Height + Theme.S(4);
                result.Click += (o, e) => OpenSettingsResult(result.Item);
                searchResults.Add(result);
                nav.Controls.Add(result);
            }
        }

        void OpenSettingsResult(SearchItem item)
        {
            int index = pageNames.IndexOf(item.Tab);
            if (index < 0) return;
            settingsSearch.Text = "";
            ShowPage(index);
            navItems[index].Focus();
        }
    }

    class SettingsResult : NavItem
    {
        internal readonly SearchItem Item;
        readonly int titleHeight;
        internal int PreferredHeight { get { return titleHeight + Theme.S(26); } }
        internal SettingsResult(SearchItem item, int width)
        {
            Item = item;
            titleHeight = TextRenderer.MeasureText(item.Title, Theme.Body, new Size(width - Theme.S(20), 0),
                TextFormatFlags.WordBreak | TextFormatFlags.NoPrefix | TextFormatFlags.TextBoxControl).Height;
            Text = item.Title;
            AccessibleName = item.Title + ", " + Category;
            AccessibleRole = AccessibleRole.PushButton;
        }

        string Category { get { return System.Globalization.CultureInfo.InvariantCulture.TextInfo.ToTitleCase(Item.Tab.Replace("-", " ")); } }

        protected override void OnPaint(PaintEventArgs e)
        {
            var g = e.Graphics;
            if (Hover || Down) Theme.Surface(g, ClientRectangle, Theme.ControlRadius, Down ? Theme.NavPressed : Theme.NavHover, null);
            var flags = TextFormatFlags.NoPrefix | TextFormatFlags.EndEllipsis;
            TextRenderer.DrawText(g, Item.Title, Theme.Body, new Rectangle(Theme.S(10), Theme.S(4), Width - Theme.S(20), titleHeight),
                Theme.Text, flags | TextFormatFlags.WordBreak | TextFormatFlags.TextBoxControl);
            TextRenderer.DrawText(g, Category, Theme.Caption, new Rectangle(Theme.S(10), titleHeight + Theme.S(5), Width - Theme.S(20), Theme.S(18)),
                Theme.TextSecondary, flags | TextFormatFlags.SingleLine);
            if (ShowFocus) Theme.FocusRing(g, ClientRectangle);
        }
    }
}
