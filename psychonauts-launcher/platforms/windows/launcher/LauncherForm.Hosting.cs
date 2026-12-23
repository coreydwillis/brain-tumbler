using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Text;
using System.Windows.Forms;

namespace PsychonautsLauncher
{
    // The Hosting tab: set up a multiplayer room, start it, and import or export the setup
    partial class LauncherForm
    {
        const int HostingPageIndex = 6;

        // One line of the page. Lines that don't apply are hidden, and the ones below move up.
        class HostingLine
        {
            public Control Control;
            public Func<bool> Applies;
            public Action Show = () => { };
        }

        readonly List<HostingLine> hostingLines = new List<HostingLine>();
        readonly Timer hostingSave = new Timer { Interval = 300 };
        HostingSetup hosting = new HostingSetup();
        string hostingPassword = "";
        bool showingHosting;
        Surface hostingPage;
        TextField tbHostingPassword;

        Surface BuildHostingPage()
        {
            hostingPage = NewPage();
            hostingSave.Tick += (o, e) => SaveHosting();

            HostingHeading(() => "Host a Game", null);
            HostingButtons("Start Hosting", "Starts Psychonauts and opens your room",
                HostingButton("Start Hosting", true, StartHosting));
            HostingButtons("Setup File", "Save this setup as a JSON file, or use one you have",
                HostingButton("Export", false, ExportHosting), HostingButton("Import", false, ImportHosting));
            HostingButtons("Reset Hosting", "Puts every setting on this page back to normal",
                HostingButton("Reset", false, ResetHosting));

            HostingHeading(() => "Game", null);
            HostingCombo("Game Mode", () => HostingModeHelp(), null,
                Hosting.Modes.Select(m => new KeyValuePair<object, string>(m.Id, m.Name)),
                () => hosting.Mode, v => hosting.SetMode((string)v));
            HostingCombo("Start In", () => "Where everyone starts", () => hosting.PicksWorld,
                Hosting.Worlds.Select(w => new KeyValuePair<object, string>(w.Id, w.Name)),
                () => hosting.StartLevel, v => hosting.StartLevel = (string)v);
            HostingSwitch("Story Cutscenes", "Off skips them, so the group can keep playing", () => hosting.Mode == "coop",
                () => hosting.StoryCutscenes, v => hosting.StoryCutscenes = v);

            HostingHeading(() => "Room", null);
            HostingCombo("Who Can Join", () => Hosting.WhoCanJoin.First(w => w.Id == hosting.Who).Help, null,
                Hosting.WhoCanJoin.Select(w => new KeyValuePair<object, string>(w.Id, w.Name)),
                () => hosting.Who, v => hosting.Who = (string)v);
            tbHostingPassword = HostingText("Password", "Set one to limit who can join. It isn't saved", null,
                () => hostingPassword, v => Hosting.ValidText(v, 64), v => hostingPassword = v);
            tbHostingPassword.Box.UseSystemPasswordChar = true;
            HostingSwitch("Invites Include Password", "Invited friends skip typing it. Anyone who gets the invite can join",
                () => hosting.Who != "network" && hostingPassword.Length > 0,
                () => hosting.InvitesIncludePassword, v => hosting.InvitesIncludePassword = v);
            HostingText("Room Name", "Leave it empty to use your name", null,
                () => hosting.RoomName, v => Hosting.ValidRoomName(v), v => hosting.RoomName = v);
            HostingText("Room Code", "Leave it empty for a new one each time", () => hosting.Who != "network",
                () => hosting.RoomCode, v => Hosting.ValidRoomCode(v), v => hosting.RoomCode = v);
            HostingText("Game Port", "1024 to 65535. 27777 is normal", null, () => hosting.Port.ToString(), v =>
            {
                int port;
                return int.TryParse(v, out port) && Hosting.ValidPort((double)port);
            }, v => hosting.Port = int.Parse(v));

            foreach (var group in Hosting.Rules.GroupBy(r => r.Group))
            {
                var rules = group.ToList();
                var name = group.Key;
                HostingHeading(() => name == "This Mode" ? HostingModeName() : name, () => rules.Any(r => r.AppliesTo(hosting.Mode)));
                foreach (var each in rules)
                {
                    var rule = each;
                    Func<bool> applies = () => rule.AppliesTo(hosting.Mode);
                    if (rule.IsSwitch)
                        HostingSwitch(rule.Label, rule.Help.TrimEnd('.'), applies, () => (bool)hosting.Rules[rule.Key], v => hosting.Rules[rule.Key] = v);
                    else
                        HostingCombo(rule.Label, () => rule.Help.TrimEnd('.'), applies, rule.Choices,
                            () => hosting.Rules[rule.Key], v => hosting.Rules[rule.Key] = v);
                }
            }
            return hostingPage;
        }

        string HostingModeName()
        {
            var mode = Hosting.Modes.FirstOrDefault(m => m.Id == hosting.Mode);
            return mode == null ? hosting.Mode : mode.Name;
        }

        string HostingModeHelp()
        {
            var mode = Hosting.Modes.FirstOrDefault(m => m.Id == hosting.Mode);
            return mode == null ? "From a Lua mod" : mode.Help.TrimEnd('.');
        }

        HostingLine HostingAdd(Control control, Func<bool> applies)
        {
            var line = new HostingLine { Control = control, Applies = applies ?? (() => true) };
            hostingLines.Add(line);
            return line;
        }

        void HostingHeading(Func<string> text, Func<bool> applies)
        {
            AddHeading(hostingPage, text(), 4);
            var label = hostingPage.Controls[hostingPage.Controls.Count - 1];
            HostingAdd(label, applies).Show = () => label.Text = text();
        }

        // A card with a title and what it does. `controls` go on the right, last one first.
        InkLabel HostingCard(string title, string help, Func<bool> applies, out HostingLine line, params Control[] controls)
        {
            var card = AddCard(hostingPage, 4, 58);
            var name = Theme.Label(title, Theme.BodyStrong);
            name.Location = new Point(16, help.Length > 0 ? 10 : 19);
            card.Controls.Add(name);
            var sub = Theme.Label(help, Theme.Caption, Ink.Secondary);
            sub.Location = new Point(16, 32);
            card.Controls.Add(sub);
            int right = card.Width - 16;
            foreach (var control in controls)
            {
                control.Location = new Point(right - control.Width, 13);
                control.Anchor = AnchorStyles.Top | AnchorStyles.Right;
                control.AccessibleName = control is FluentButton ? control.Text : title;
                card.Controls.Add(control);
                right -= control.Width + 8;
            }
            line = HostingAdd(card, applies);
            return sub;
        }

        static FluentButton HostingButton(string text, bool accent, Action run)
        {
            var button = Theme.Button(text, accent).Fit(100);
            button.Click += (o, e) => run();
            return button;
        }

        void HostingButtons(string title, string help, params Control[] buttons)
        {
            HostingLine line;
            HostingCard(title, help, null, out line, buttons);
        }

        void HostingSwitch(string title, string help, Func<bool> applies, Func<bool> get, Action<bool> set)
        {
            var toggle = new ToggleSwitch();
            HostingLine line;
            HostingCard(title, help, applies, out line, toggle);
            toggle.CheckedChanged += (o, e) => HostingChanged(() => set(toggle.Checked));
            line.Show = () => toggle.Checked = get();
        }

        void HostingCombo(string title, Func<string> help, Func<bool> applies, IEnumerable<KeyValuePair<object, string>> choices,
            Func<object> get, Action<object> set)
        {
            var values = new List<object>();
            var combo = new FluentCombo { Width = 250 };
            foreach (var choice in choices)
            {
                values.Add(choice.Key);
                combo.Items.Add(choice.Value);
            }
            HostingLine line;
            var sub = HostingCard(title, help(), applies, out line, combo);
            combo.SelectedIndexChanged += (o, e) =>
            {
                if (combo.SelectedIndex >= 0) HostingChanged(() => set(values[combo.SelectedIndex]));
            };
            line.Show = () =>
            {
                var value = get();
                if (!values.Contains(value)) // set in a file, to something between the usual choices
                {
                    values.Add(value);
                    combo.Items.Add(Convert.ToString(value, System.Globalization.CultureInfo.InvariantCulture));
                }
                combo.SelectedIndex = values.IndexOf(value);
                sub.Text = help();
            };
        }

        TextField HostingText(string title, string help, Func<bool> applies, Func<string> get, Func<string, bool> valid, Action<string> set)
        {
            var field = new TextField { Width = 250 };
            HostingLine line;
            var sub = HostingCard(title, help, applies, out line, field);
            field.Box.AccessibleName = title;
            field.Box.TextChanged += (o, e) =>
            {
                bool ok = valid(field.Text);
                sub.Text = ok ? help : "This can't be used, so the last one that could stays";
                if (ok) HostingChanged(() => set(field.Text));
            };
            line.Show = () => { if (field.Text != get() && !(field.Box.Focused && !valid(field.Text))) field.Text = get(); };
            return field;
        }

        void HostingChanged(Action change)
        {
            if (showingHosting) return;
            change();
            ShowHosting();
            hostingSave.Stop();
            hostingSave.Start();
        }

        // Puts the setup on the page
        void ShowHosting()
        {
            showingHosting = true;
            hostingPage.SuspendLayout();
            int y = Theme.S(4) + hostingPage.AutoScrollPosition.Y;
            foreach (var line in hostingLines)
            {
                bool applies = line.Applies();
                line.Show();
                line.Control.Visible = applies;
                if (!applies) continue;
                bool heading = line.Control is InkLabel;
                if (heading && line != hostingLines[0]) y += Theme.S(8);
                line.Control.Top = y;
                y += heading ? Theme.S(26) : line.Control.Height + Theme.S(6);
            }
            hostingPage.ResumeLayout(true);
            showingHosting = false;
        }

        // Shows what was changed in the game's own Host menu since
        void ReloadHosting()
        {
            if (!hostingSave.Enabled) hosting = Hosting.Load();
            ShowHosting();
        }

        bool SaveHosting()
        {
            hostingSave.Stop();
            try
            {
                Hosting.Save(hosting);
                return true;
            }
            catch (Exception ex)
            {
                statusLabel.Text = "The hosting setup wasn't saved: " + ex.Message;
                return false;
            }
        }

        void StartHosting()
        {
            if (!LauncherCore.IsValidGameDir(tbGameDir.Text.Trim())) ShowPage(5); // Launch, where the game folder is
            else if (SaveHosting()) LaunchFromHome(true, true);
        }

        void ResetHosting()
        {
            if (!MessageDialog.Ask(this, "Reset Hosting", "This puts every setting on the Hosting page back to normal.", Severity.Info, "Reset")) return;
            hosting = new HostingSetup();
            hostingPassword = "";
            HostingChanged(() => { });
        }

        void ImportHosting()
        {
            using (var dialog = new OpenFileDialog { Title = "Import Hosting Setup", Filter = "Hosting setups (*.json)|*.json|All files (*.*)|*.*" })
                if (dialog.ShowDialog(this) == DialogResult.OK) ImportHosting(dialog.FileName);
        }

        void ImportHosting(string path)
        {
            HostingImport import;
            try { import = Hosting.Read(path, hosting); }
            catch (Exception ex)
            {
                MessageDialog.Show(this, "The Setup Wasn't Imported", ex.Message, Severity.Warning);
                return;
            }
            HostingChanged(() =>
            {
                hosting = import.Setup;
                if (import.Password != null) hostingPassword = import.Password;
            });
            statusLabel.Text = "Setup imported.";
            if (import.Skipped.Count > 0)
                MessageDialog.Show(this, "Setup Imported", "These settings were left out, because they don't exist or can't have that value: " +
                    string.Join(", ", import.Skipped.Take(12)) + (import.Skipped.Count > 12 ? " and more." : "."), Severity.Info);
        }

        // Leaves out what lets people in, unless asked
        void ExportHosting()
        {
            bool include = false;
            var secrets = new List<string>();
            if (hostingPassword.Length > 0) secrets.Add("password");
            if (hosting.RoomCode.Length > 0) secrets.Add("room code");
            if (secrets.Count > 0)
            {
                var what = string.Join(" and ", secrets);
                var answer = MessageDialog.Choose(this, "Export Hosting Setup", "Include the " + what + "? Anyone who gets the file can read the " +
                    what + ". Leave this out if you're sharing it.", Severity.Info, "Leave Out", "Include");
                if (answer != DialogResult.OK && answer != DialogResult.No) return;
                include = answer == DialogResult.No;
            }
            using (var dialog = new SaveFileDialog { Title = "Export Hosting Setup", Filter = "Hosting setups (*.json)|*.json", FileName = "hosting-setup.json" })
            {
                if (dialog.ShowDialog(this) != DialogResult.OK) return;
                try
                {
                    File.WriteAllText(dialog.FileName, Hosting.ExportText(hosting, include ? hostingPassword : null, include), new UTF8Encoding(false));
                    statusLabel.Text = "Setup exported.";
                }
                catch (Exception ex)
                {
                    MessageDialog.Show(this, "The Setup Wasn't Exported", ex.Message, Severity.Warning);
                }
            }
        }
    }
}
