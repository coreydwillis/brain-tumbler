using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace BrainTumbler
{
    partial class LauncherForm : Form
    {
        public static bool AutomaticChecks = true;
        const int W = 960, H = 700, NavW = 220, M = 20, CardW = 676;

        static readonly Tuple<int, int>[] Presets =
        {
            Tuple.Create(3840, 2160),
            Tuple.Create(2560, 1440),
            Tuple.Create(1920, 1080),
            Tuple.Create(1280, 800),
            Tuple.Create(1280, 720),
        };
        static readonly string[] LodModes = { "default", "extended", "ultra", "max" };
        static readonly string[] FogModes = { "default", "far", "minimal", "off" };
        static readonly int[] AfLevels = { 0, 2, 4, 8, 16 };
        static readonly int[] MsaaLevels = { 0, 2, 4, 8 };
        static readonly double[] SharpnessLevels = { 0.0, -0.5, -1.0 };
        static readonly int[] BlurLevels = { 1, 2, 4, 8 };
        static readonly int[] ShadowResLevels = { 1, 2, 4, 8 };

        readonly Surface nav = new Surface();
        readonly Surface content = new Surface();
        readonly Surface bottom = new Surface();
        readonly List<NavItem> navItems = new List<NavItem>();
        readonly List<Surface> pages = new List<Surface>();
        readonly List<string> pageNames = new List<string>();
        readonly InkLabel statusLabel = Theme.Label("", Theme.Body, Ink.Secondary);
        readonly Timer saveDebounce = new Timer { Interval = 160 };
        readonly Timer onlineTimer = new Timer { Interval = OnlinePlayers.RefreshSeconds(null) * 1000 };
        readonly System.Diagnostics.Stopwatch onlineChecked = new System.Diagnostics.Stopwatch();
        bool onlineChecking;

        // Hero & update bar
        readonly BrainTumblerHomePanel homePanel = new BrainTumblerHomePanel();
        readonly DoubleBufferedPanel hero = new DoubleBufferedPanel();
        readonly InfoBar gameStatusBar = new InfoBar();
        readonly InfoBar updateBar = new InfoBar();
        readonly FluentButton btnInstallUpdate = Theme.Button("Update Now", true, Theme.GlyphDownload);

        // Display controls
        FluentCombo cbResolution, cbFrameLimit;
        static readonly int[] FrameLimits = { 0, 60, 120, 144, 240 };
        Surface customResCard;
        TextField tbWidth, tbHeight;
        ToggleSwitch tgSubtitles;
        ToggleSwitch tgPreloadVoice;
        FluentSlider slPacketSize, slMusicPacketSize;
        InkLabel lblPacketSize, lblMusicPacketSize;
        readonly FluentSlider[] audioSliders = new FluentSlider[4];
        readonly InkLabel[] audioLabels = new InkLabel[4];
        FluentCombo ambientCombo;
        ToggleSwitch tgFullscreen, tgVSync, tgFramerate, tgShadows, tgFsaa, tgFsfx, tgShading;
        FluentSlider slGamma;
        InkLabel lblGamma;

        // Enhanced Graphics controls
        FluentSlider slDrawDist, slFov;
        InkLabel lblDrawDist, lblFov;
        FluentCombo cbLod, cbFog, cbAf, cbMsaa, cbSharpness, cbBlur, cbShadowRes;
        ToggleSwitch tgAlphaToCov, tgTrilinear, tgNoBloom, tgNoMotionBlur, tgPillarboxVideos;

        // Camera & Controls
        InfoBar profilesBar;
        FluentCombo cbCamHoriz, cbCamVert, cbFpVert, cbControllerPrompts;
        ToggleSwitch tgAutoCenter, tgAutoLevel, tgRumble, tgSpinFix, tgHotplugFix, tgSwapAbxy;
        static readonly string[] PromptModes = { "auto", "original", "xbox", "playstation", "switch" };
        FluentSlider slMouseSens, slDeadzone;
        InkLabel lblMouseSens, lblDeadzone;
        readonly Dictionary<string, string> kbBindings = new Dictionary<string, string>(LauncherCore.ModernKbPreset, StringComparer.OrdinalIgnoreCase);
        readonly Dictionary<string, string> gpBindings = new Dictionary<string, string>(LauncherCore.ModernGpPreset, StringComparer.OrdinalIgnoreCase);
        readonly Dictionary<string, FluentCombo> kbCombos = new Dictionary<string, FluentCombo>(StringComparer.OrdinalIgnoreCase);
        readonly Dictionary<string, FluentCombo> gpCombos = new Dictionary<string, FluentCombo>(StringComparer.OrdinalIgnoreCase);

        // Gameplay
        ToggleSwitch tgStandardBrain, tgHostileAnimals, tgProtectAnimals, tgGrantHolidayDinner, tgEnemiesAttack, tgOneHitKo, tgMeatCircus, tgNarrativeCombat, tgDisableCameraShake, tgRegenHealth, tgUnlimitedLives, tgUnlimitedAmmo, tgUnlockPowers, tgUnlockItems;
        FluentCombo cbCameraShake, cbDamageTaken, cbEnemyHealth, cbEnemySpeed, cbGravity, cbPlayerSpeed, cbPlayerSize;

        // Fixes
        ToggleSwitch tgFixBugs, tgRazLines, tgBoydItems, tgFredProps, tgCleaverFire, tgStartCamera;
        InkLabel lblFixBugs;
        readonly List<Control> bugFixCards = new List<Control>();
        bool settingBugFixes;
        ToggleSwitch tgHighDpi, tgCompatMode, tgLimitCpu;

        // Game
        TextField tbGameDir, tbExtraArgs;
        FluentButton btnGogInstall, btnPcCdPatch;
        RowCard pcCdPatchRow;
        bool gogInstallerFound, pcCdPatchBusy;

        // Bottom buttons
        FluentButton btnPlay;

        Action verifyAccessibility;
        bool loading = true;
        int currentPage;
        ReleaseUpdateInfo pendingUpdate;
        bool updating;
        readonly Timer gameWatch = new Timer { Interval = 500 };
        bool gameSeen, gamePlaying, gameMultiplayer;
        System.Threading.Mutex gameStartLock;
        DateTime gameStarted, gameLastSeen;
        readonly string overrideGameDir;

        public LauncherForm(string overrideGameDir = null)
        {
            this.overrideGameDir = overrideGameDir;
            Text = "Brain Tumbler";
            try { Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath); } catch (Exception) { }
            FormBorderStyle = FormBorderStyle.Sizable;
            MinimumSize = new Size(820, 580);
            StartPosition = FormStartPosition.CenterScreen;
            BackColor = Theme.Window;
            ForeColor = Theme.Text;
            Font = Theme.Body;
            AutoScaleMode = AutoScaleMode.None;
            ClientSize = new Size(W, H);
            DoubleBuffered = true;

            gameWatch.Tick += (o, e) => WatchGame();
            saveDebounce.Tick += (o, e) => { saveDebounce.Stop(); SaveImmediate(); };

            BuildLayout();
            LoadState();
            ShowPage(0);
            homePanel.Dock = DockStyle.Fill;
            homePanel.MultiplayerClicked += () => LaunchFromHome(!tgStandardBrain.Checked);
            homePanel.SettingsClicked += () => SetHomeVisible(false);
            homePanel.JoinClicked += () => LaunchFromHome(true, join: true);
            homePanel.HostClicked += () => { SetHomeVisible(false); ShowPage(HostingPageIndex); };
            homePanel.UpdateClicked += InstallUpdate;
            homePanel.WhatsNewClicked += OpenReleasePage;
            homePanel.ChangeGameCopyClicked += () => { SetHomeVisible(false); ShowPage(6); };
            homePanel.MenuClicked += ShowLauncherMenu;
            Controls.Add(homePanel);
            SetHomeVisible(AutomaticChecks);
            Theme.ScaleToDpi(this);
            scaled = true;
            foreach (var page in pages) LayoutPage(page);
            Theme.Changed += OnThemeChanged;
            if (AutomaticChecks)
            {
                Shown += (o, e) => BeginInvoke(new Action(() => { CheckUpdatesAsync(false); RefreshOnlinePlayers(); onlineTimer.Start(); }));
                // Not while a game is in front
                onlineTimer.Tick += (o, e) => { if (ActiveForm == this) RefreshOnlinePlayers(); };
            }
            Activated += (o, e) => { if (AutomaticChecks && !loading) { SyncProfiles(false); RefreshOnlinePlayers(); if (currentPage == HostingPageIndex) ReloadHosting(); } };
        }

        protected override void OnHandleCreated(EventArgs e)
        {
            base.OnHandleCreated(e);
            Theme.StyleFrame(this);
        }

        protected override void WndProc(ref Message m)
        {
            base.WndProc(ref m);
            if ((m.Msg == 0x001A || m.Msg == 0x0015 || m.Msg == 0x031A || m.Msg == 0x0320) && IsHandleCreated)
                BeginInvoke(new Action(() => Theme.Reload()));
        }

        void OnThemeChanged()
        {
            BackColor = Theme.Window;
            ForeColor = Theme.Text;
            Theme.StyleFrame(this);
            Invalidate(true);
        }

        readonly Stack<int> pageHistory = new Stack<int>();
        bool navigatingBack;

        void ShowLauncherMenu(Control anchor)
        {
            var menu = new ContextMenuStrip();
            var appearance = new ToolStripMenuItem("Appearance");
            foreach (var choice in new[] { "system", "light", "dark" })
            {
                var value = choice;
                var item = new ToolStripMenuItem(value == "system" ? "Follow System" : value == "light" ? "Light" : "Dark");
                item.Checked = (string.IsNullOrEmpty(Theme.Forced) ? "system" : Theme.Forced) == value;
                item.Click += (o, e) => { Theme.SetAppearance(value); };
                appearance.DropDownItems.Add(item);
            }
            menu.Items.Add(appearance);
            var updates = new ToolStripMenuItem("Updates");
            updates.DropDownItems.Add("Check for Updates", null, (o, e) => CheckUpdatesAsync(true));
            var tests = new ToolStripMenuItem("Get Test Versions") { Checked = LauncherCore.TestVersions, Enabled = !updating };
            tests.Click += (o, e) => SetTestVersions(!tests.Checked);
            updates.DropDownItems.Add(tests);
            menu.Items.Add(updates);
            var advanced = new ToolStripMenuItem("Advanced");
            advanced.DropDownItems.Add("Open Settings Folder", null, (o, e) =>
                WindowsFiles.OpenFolder(Path.GetDirectoryName(LauncherCore.ConfigPath)));
            var gameDir = tbGameDir.Text.Trim();
            var modsOverride = Environment.GetEnvironmentVariable("BRAIN_TUMBLER_MODS_DIR");
            if (!string.IsNullOrEmpty(modsOverride) || LauncherCore.IsValidGameDir(gameDir))
            {
                advanced.DropDownItems.Add("Open Multiplayer Mods Folder", null, (o, e) =>
                {
                    try
                    {
                        var modsDir = string.IsNullOrEmpty(modsOverride)
                            ? Path.Combine(gameDir, "brain_tumbler_mods") : modsOverride;
                        Directory.CreateDirectory(modsDir);
                        WindowsFiles.OpenFolder(modsDir);
                    }
                    catch (Exception ex) { MessageBox.Show(this, ex.Message, "Could not open mods folder"); }
                });
            }
            if (LauncherCore.IsValidGameDir(gameDir))
            {
                // brain-tumbler.log is in the game's folder
                advanced.DropDownItems.Add("Open Multiplayer Logs", null, (o, e) => WindowsFiles.OpenFolder(gameDir));
            }
            advanced.DropDownItems.Add("Make a Problem Report", null, (o, e) => MakeProblemReport(gameDir));
            if (LauncherCore.IsValidGameDir(gameDir))
            {
                advanced.DropDownItems.Add(new ToolStripSeparator());
                advanced.DropDownItems.Add("Remove Multiplayer From the Game", null, (o, e) => RemoveMultiplayer(gameDir));
            }
            menu.Items.Add(advanced);
            FluentMenu.Apply(menu, this);
            menu.Show(anchor, new Point(0, anchor.Height + Theme.S(2)));
        }

        // Saves a report where the player says and opens it, so they can read it before they attach it to an issue
        void MakeProblemReport(string gameDir)
        {
            using (var dialog = new SaveFileDialog
            {
                Title = "Make a Problem Report", Filter = "Text files (*.txt)|*.txt", FileName = "brain-tumbler-report.txt",
                InitialDirectory = Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory),
            })
            {
                if (dialog.ShowDialog(this) != DialogResult.OK) return;
                try
                {
                    File.WriteAllText(dialog.FileName, ProblemReport.Make(gameDir).Replace("\n", "\r\n"), new UTF8Encoding(false));
                }
                catch (Exception ex)
                {
                    MessageDialog.Show(this, "The Report Wasn't Saved", ex.Message, Severity.Warning);
                    return;
                }
                try { Process.Start(dialog.FileName); }
                catch (Exception) { WindowsFiles.OpenFolder(Path.GetDirectoryName(dialog.FileName)); }
            }
        }

        protected override bool ProcessCmdKey(ref Message msg, Keys keyData)
        {
            int index = (int)(keyData & Keys.KeyCode) - (int)Keys.D1;
            if ((keyData & Keys.Modifiers) == Keys.Control && index >= 0 && index < pages.Count)
            {
                ShowPage(index);
                return true;
            }
            if (keyData == (Keys.Alt | Keys.Left) && pageHistory.Count > 0)
            {
                navigatingBack = true;
                try { ShowPage(pageHistory.Pop()); }
                finally { navigatingBack = false; }
                return true;
            }
            if (keyData == (Keys.Control | Keys.Tab) || keyData == (Keys.Control | Keys.Shift | Keys.Tab))
            {
                int delta = (keyData & Keys.Shift) == Keys.Shift ? -1 : 1;
                ShowPage((currentPage + delta + pages.Count) % pages.Count);
                return true;
            }
            return base.ProcessCmdKey(ref msg, keyData);
        }

        public void VerifyNavigation()
        {
            bool wasLoading = loading;
            loading = true;
            try { verifyAccessibility(); }
            finally { loading = wasLoading; }
            int original = currentPage;
            var originalSize = Size;
            navigatingBack = true;
            try
            {
                foreach (var size in new[] { originalSize, MinimumSize })
                {
                    Size = size;
                    PerformLayout();
                    for (int i = 0; i < pages.Count; i++)
                    {
                        var message = new Message();
                        if (!ProcessCmdKey(ref message, Keys.Control | (Keys)((int)Keys.D1 + i)))
                            throw new InvalidOperationException("Section shortcut was ignored");

                        for (int j = 0; j < pages.Count; j++)
                            if (pages[j].Visible != (i == j) || navItems[j].Selected != (i == j))
                                throw new InvalidOperationException("Navigation failed at page " + i + ", item " + j);
                        foreach (Control child in pages[i].Controls)
                            if (child is Surface && child.Right > pages[i].ClientSize.Width + 2)
                                throw new InvalidOperationException("Page " + i + " has clipped content: " + child.Bounds + " in " + pages[i].ClientSize);
                    }
                }
                VerifySettingsSearch();
            }
            finally { Size = originalSize; navigatingBack = false; }
            navigatingBack = true;
            try { ShowPage(original); }
            finally { navigatingBack = false; }
        }

        void BuildLayout()
        {
            hero.Bounds = new Rectangle(M, 14, W - 2 * M, 84);
            hero.Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right;
            hero.Paint += (o, e) => Banner.Paint(e.Graphics, hero.ClientRectangle, Theme.Window,
                ProductInfo.Kicker, ProductInfo.Name,
                "Display, controls, gameplay, and fixes - v" + ProductInfo.Version);
            Controls.Add(hero);
            var menuButton = Theme.Button("Menu", false, Theme.GlyphChevronDown).Fit(90);
            menuButton.Location = new Point(hero.Width - menuButton.Width - 12, 24);
            menuButton.Anchor = AnchorStyles.Top | AnchorStyles.Right;
            menuButton.AccessibleName = "Launcher menu";
            menuButton.Click += (o, e) => ShowLauncherMenu(menuButton);
            var backButton = Theme.Button("Back", false).Fit(78);
            backButton.Location = new Point(hero.Width - menuButton.Width - backButton.Width - 20, 24);
            backButton.Anchor = AnchorStyles.Top | AnchorStyles.Right;
            backButton.Click += (o, e) => SetHomeVisible(true);
            hero.Controls.Add(backButton);
            hero.Controls.Add(menuButton);

            nav.Bounds = new Rectangle(12, 110, NavW, H - 110 - 68);
            nav.Anchor = AnchorStyles.Top | AnchorStyles.Bottom | AnchorStyles.Left;
            Controls.Add(nav);
            BuildSettingsSearch();

            content.Bounds = new Rectangle(NavW + 20, 110, W - NavW - 36, H - 110 - 68);
            content.Anchor = AnchorStyles.Top | AnchorStyles.Bottom | AnchorStyles.Left | AnchorStyles.Right;
            Controls.Add(content);

            bottom.Bounds = new Rectangle(0, H - 64, W, 64);
            bottom.Dock = DockStyle.Bottom;
            bottom.Paint += (o, e) =>
            {
                using (var p = new Pen(Theme.Divider))
                    e.Graphics.DrawLine(p, 0, 0, bottom.Width, 0);
            };
            Controls.Add(bottom);

            BuildBottomBar();
            AddPage("Display", Theme.GlyphDisplay, "display", BuildDisplayPage());
            AddPage("Graphics", Theme.GlyphSparkle, "graphics", BuildGraphicsPage());
            AddPage("Controls", Theme.GlyphGamepad, "controls", BuildControlsPage());
            var accessibilityPage = NewPage();
            AddPage("Accessibility", Theme.GlyphSettings, "accessibility", accessibilityPage);
            AddPage("Gameplay", Theme.GlyphPuzzle, "gameplay", BuildGameplayPage());
            AddPage("Fixes", Theme.GlyphSettings, "fixes", BuildFixesPage());
            AddPage("Launch", Theme.GlyphPlay, "launch", BuildLaunchPage());
            AddPage("Hosting", Theme.GlyphPeople, "hosting", BuildHostingPage());
            AddPage("Cut Content", Theme.GlyphFolder, "cut-content", BuildCutContentPage());
            AddPage("Mods", Theme.GlyphFolder, "mods", BuildModsPage());
            BuildAccessibilityPage(accessibilityPage);
        }

        void BuildBottomBar()
        {
            statusLabel.Location = new Point(M, 22);
            statusLabel.MaximumSize = new Size(560, 0);
            bottom.Controls.Add(statusLabel);

            btnPlay = Theme.Button("Launch", true, Theme.GlyphPlay).Fit(170);
            btnPlay.Anchor = AnchorStyles.Top | AnchorStyles.Right;
            btnPlay.Location = new Point(W - M - btnPlay.Width, 16);
            btnPlay.Click += (o, e) => LaunchFromHome(!tgStandardBrain.Checked);
            bottom.Controls.Add(btnPlay);
        }

        void AddPage(string title, string glyph, string snapName, Surface page)
        {
            int idx = pages.Count;
            var item = new NavItem
            {
                Text = title,
                AccessibleName = title,
                AccessibleRole = AccessibleRole.PageTab,
                Glyph = glyph,
                Bounds = new Rectangle(4, 62 + idx * 42, NavW - 8, 36),
            };
            item.Click += (o, e) => ShowPage(idx);
            nav.Controls.Add(item);
            navItems.Add(item);

            page.Dock = DockStyle.Fill;
            page.AutoScroll = true;
            page.Visible = false;
            content.Controls.Add(page);
            pages.Add(page);
            pageNames.Add(snapName);
        }

        public void ShowPage(int idx)
        {
            if (idx < 0 || idx >= pages.Count) return;
            if (idx != currentPage && !navigatingBack) pageHistory.Push(currentPage);
            currentPage = idx;
            for (int i = 0; i < pages.Count; i++)
            {
                pages[i].Visible = (i == idx);
                navItems[i].Selected = (i == idx);
            }
            if (idx == HostingPageIndex) ReloadHosting(false);
            if (idx == CutContentPageIndex) ReloadCutLevels();
            if (idx == ModsPageIndex) ReloadMods();
            LayoutPage(pages[idx]);
        }

        int AddToggleRow(Surface page, int y, string title, string subtitle, out ToggleSwitch toggle)
        {
            toggle = new ToggleSwitch();
            toggle.CheckedChanged += (o, e) => ScheduleSave();
            AddRow(page, y, title, subtitle, toggle);
            return y + 64;
        }

        int AddResetRow(Surface page, int y, string title, string subtitle, Action reset)
        {
            var button = Theme.Button("Reset", false, Theme.GlyphRefresh).Fit(100);
            button.Click += (o, e) => ConfirmReset(title, reset);
            AddRow(page, y, title, subtitle, button);
            return y + 64;
        }

        void RemoveMultiplayer(string gameDir)
        {
            const string title = "Remove Multiplayer From the Game";
            if (!MessageDialog.Ask(this, title,
                "This deletes the multiplayer mod from your Psychonauts folder. Your saves, Lua mods and logs stay. Choosing Multiplayer again puts it back.",
                Severity.Info, "Remove")) return;
            try
            {
                MessageDialog.Show(this, title, LauncherCore.RemoveMultiplayer(gameDir)
                    ? "Multiplayer is out of your Psychonauts folder." : "Multiplayer wasn't in your Psychonauts folder.", Severity.Info);
            }
            catch (Exception ex)
            {
                MessageDialog.Show(this, title, "Couldn't remove it. Close Psychonauts and try again. " + ex.Message, Severity.Warning);
            }
        }

        void ConfirmReset(string title, Action reset)
        {
            if (MessageDialog.Ask(this, title,
                "This changes every setting in the launcher, including your key bindings. Your saves aren't touched.",
                Severity.Info, "Reset"))
                reset();
        }

        int AddComboRow(Surface page, int y, string title, string subtitle, string[] items, out FluentCombo combo)
        {
            combo = new FluentCombo { Width = 250 };
            foreach (var it in items) combo.Items.Add(it);
            combo.SelectedIndex = 0;
            combo.SelectedIndexChanged += (o, e) => ScheduleSave();
            AddRow(page, y, title, subtitle, combo);
            return y + 64;
        }

        int AddSliderRow(Surface page, int y, string title, string subtitle, int min, int max, int initial, out FluentSlider slider, out InkLabel valLabel)
        {
            slider = new FluentSlider { Minimum = min, Maximum = max, Value = initial, Width = 220 };
            var card = AddRow(page, y, title, subtitle, slider);
            slider.Left = card.Width - 304;
            valLabel = Theme.Label("", Theme.BodyStrong, Ink.Accent);
            valLabel.Location = new Point(card.Width - 74, 19);
            valLabel.Anchor = AnchorStyles.Top | AnchorStyles.Right;
            card.Controls.Add(valLabel);
            return y + 64;
        }

        // Both pages edit the original controls, which remain the only values saved.
        static void MirrorCombo(FluentCombo source, FluentCombo target)
        {
            target.SelectedIndex = source.SelectedIndex;
            source.SelectedIndexChanged += (o, e) => { if (target.SelectedIndex != source.SelectedIndex) target.SelectedIndex = source.SelectedIndex; };
            target.SelectedIndexChanged += (o, e) => { if (source.SelectedIndex != target.SelectedIndex) source.SelectedIndex = target.SelectedIndex; };
        }

        static void MirrorSlider(FluentSlider source, FluentSlider target)
        {
            target.Value = source.Value;
            source.ValueChanged += (o, e) => { if (target.Value != source.Value) target.Value = source.Value; };
            target.ValueChanged += (o, e) => { if (source.Value != target.Value) source.Value = target.Value; };
        }

        void BuildAccessibilityPage(Surface page)
        {
            int y = AddHeading(page, "Accessibility", 4);
            var controlsLink = Theme.Button("Open Controls", false).Fit(140);
            controlsLink.Click += (o, e) => ShowPage(2);
            AddRow(page, y, "Keyboard and Controller Bindings", "Rebind keys and buttons on the Controls page.", controlsLink);
            y += 64;
            y = AddHeading(page, "Audio & Subtitles", y);
            y = AddToggleRow(page, y, "Subtitles", "Show dialogue subtitles", out tgSubtitles);
            tgSubtitles.CheckedChanged += (o, e) =>
            {
                if (loading || !AutomaticChecks) return;
                try { LauncherCore.SaveShowSubtitles(tbGameDir.Text.Trim(), tgSubtitles.Checked); }
                catch (Exception ex)
                {
                    loading = true;
                    tgSubtitles.Checked = LauncherCore.LoadShowSubtitles(tbGameDir.Text.Trim());
                    loading = false;
                    statusLabel.Text = "Could not save subtitles: " + ex.Message;
                }
            };
            for (int i = 0; i < audioSliders.Length; ++i)
            {
                var index = i;
                FluentSlider slider;
                InkLabel label;
                y = AddSliderRow(page, y, new[] { "Master Volume", "Effects Volume", "Music Volume", "Voice Volume" }[i],
                    "Apply audio volumes before starting the game", 0, 100, 100, out slider, out label);
                audioSliders[i] = slider;
                audioLabels[i] = label;
                label.Text = "100%";
                slider.ValueChanged += (o, e) => audioLabels[index].Text = audioSliders[index].Value + "%";
            }
            var ambientChoices = new[] { "Match effects" }.Concat(Enumerable.Range(0, 21).Select(n => (n * 5) + "%")).ToArray();
            y = AddComboRow(page, y, "Ambient Volume", "Separate from effects when selected", ambientChoices, out ambientCombo);
            var applyAudio = Theme.Button("Apply", false).Fit(100);
            applyAudio.Click += (o, e) =>
            {
                if (!AutomaticChecks) return;
                var values = new double[audioSliders.Length];
                for (int i = 0; i < values.Length; ++i) values[i] = audioSliders[i].Value / 100.0;
                try
                {
                    LauncherCore.SaveAudioVolumes(tbGameDir.Text.Trim(), values);
                    LauncherCore.SaveAmbientVolume(ambientCombo.SelectedIndex == 0 ? -1 : (ambientCombo.SelectedIndex - 1) * 5);
                    statusLabel.Text = "Audio volumes saved.";
                }
                catch (Exception ex) { statusLabel.Text = "Could not save audio volumes: " + ex.Message; }
            };
            AddRow(page, y, "Save Audio Volumes", "Changes take effect on the next game launch", applyAudio);
            y += 64;
            y = AddSliderRow(page, y, "Sound Packet Size", "Streaming buffer in milliseconds", 25, 1000, 250, out slPacketSize, out lblPacketSize);
            y = AddSliderRow(page, y, "Music Packet Size", "Streaming buffer in milliseconds", 25, 1000, 350, out slMusicPacketSize, out lblMusicPacketSize);
            slPacketSize.ValueChanged += (o, e) => lblPacketSize.Text = slPacketSize.Value + " ms";
            slMusicPacketSize.ValueChanged += (o, e) => lblMusicPacketSize.Text = slMusicPacketSize.Value + " ms";
            y = AddToggleRow(page, y, "Preload Voice", "Disabling reduces memory use and may cause voice skipping.", out tgPreloadVoice);
            var applyStreaming = Theme.Button("Apply", false).Fit(100);
            applyStreaming.Click += (o, e) =>
            {
                if (!AutomaticChecks) return;
                try
                {
                    LauncherCore.SaveAudioStreaming(tbGameDir.Text.Trim(), slPacketSize.Value, slMusicPacketSize.Value, tgPreloadVoice.Checked);
                    statusLabel.Text = "Audio streaming settings saved.";
                }
                catch (Exception ex) { statusLabel.Text = "Could not save audio streaming settings: " + ex.Message; }
            };
            AddRow(page, y, "Audio Streaming", "Apply changes on the next game launch", applyStreaming);
            y += 64;
            var defaultStreaming = Theme.Button("Defaults", false).Fit(100);
            defaultStreaming.Click += (o, e) =>
            {
                slPacketSize.Value = 250;
                slMusicPacketSize.Value = 350;
                tgPreloadVoice.Checked = true;
            };
            AddRow(page, y, "Audio Streaming Defaults", "Restore the values, then apply to save", defaultStreaming);
            y += 64;
            y = AddHeading(page, "Display & Graphics", y);
            FluentSlider brightness;
            InkLabel brightnessLabel;
            y = AddSliderRow(page, y, "Brightness", "Shared with Display gamma", 50, 200, 100, out brightness, out brightnessLabel);
            MirrorSlider(slGamma, brightness);
            brightnessLabel.Text = (brightness.Value / 100.0).ToString("0.00", CultureInfo.InvariantCulture);
            brightness.ValueChanged += (o, e) => brightnessLabel.Text = (brightness.Value / 100.0).ToString("0.00", CultureInfo.InvariantCulture);
            ToggleSwitch blur;
            y = AddToggleRow(page, y, "Disable Motion Blur", "Shared with Graphics", out blur);
            void MirrorToggle(ToggleSwitch source, ToggleSwitch target)
            {
                target.Checked = source.Checked;
                source.CheckedChanged += (o, e) => { if (target.Checked != source.Checked) target.Checked = source.Checked; };
                target.CheckedChanged += (o, e) => { if (source.Checked != target.Checked) source.Checked = target.Checked; };
            }
            MirrorToggle(tgNoMotionBlur, blur);
            y = AddHeading(page, "Camera", y);
            FluentCombo horizontal, vertical, firstPerson;
            y = AddComboRow(page, y, "Horizontal Camera (X)", "Shared with Controls", new[] { "Modern", "Inverted" }, out horizontal);
            MirrorCombo(cbCamHoriz, horizontal);
            y = AddComboRow(page, y, "Vertical Camera (Y)", "Shared with Controls", new[] { "Modern", "Inverted" }, out vertical);
            MirrorCombo(cbCamVert, vertical);
            y = AddComboRow(page, y, "First-Person Vertical Aim", "Shared with Controls", new[] { "Standard", "Inverted" }, out firstPerson);
            MirrorCombo(cbFpVert, firstPerson);
            ToggleSwitch shake;
            y = AddToggleRow(page, y, "Disable Camera Shake", "Shared with Gameplay", out shake);
            MirrorToggle(tgDisableCameraShake, shake);
            y = AddComboRow(page, y, "Camera Shake Intensity", "Scales camera shake effects when not fully disabled",
                new[] { "0%", "25%", "50%", "75%", "100%" }, out cbCameraShake);
            ToggleSwitch center, level, vibration;
            y = AddToggleRow(page, y, "Auto-Center Camera Behind Raz", "On: swings behind Raz while moving. Off: keeps your horizontal camera angle.", out center);
            MirrorToggle(tgAutoCenter, center);
            y = AddToggleRow(page, y, "Auto-Level Camera Pitch", "On: tilts back to level while moving. Off: keeps your vertical camera angle.", out level);
            MirrorToggle(tgAutoLevel, level);
            y = AddHeading(page, "Input", y);
            FluentSlider sensitivity, deadzone;
            InkLabel sensitivityLabel, deadzoneLabel;
            y = AddSliderRow(page, y, "Mouse Sensitivity", "Shared with Controls", 10, 200, 50, out sensitivity, out sensitivityLabel);
            MirrorSlider(slMouseSens, sensitivity);
            sensitivityLabel.Text = (sensitivity.Value / 100.0).ToString("0.00", CultureInfo.InvariantCulture);
            sensitivity.ValueChanged += (o, e) => sensitivityLabel.Text = (sensitivity.Value / 100.0).ToString("0.00", CultureInfo.InvariantCulture);
            y = AddSliderRow(page, y, "Controller Stick Deadzone", "Shared with Controls", 5, 40, 15, out deadzone, out deadzoneLabel);
            MirrorSlider(slDeadzone, deadzone);
            deadzoneLabel.Text = (deadzone.Value / 100.0).ToString("0.00", CultureInfo.InvariantCulture);
            deadzone.ValueChanged += (o, e) => deadzoneLabel.Text = (deadzone.Value / 100.0).ToString("0.00", CultureInfo.InvariantCulture);
            y = AddToggleRow(page, y, "Controller Vibration (Rumble)", "Shared with Controls", out vibration);
            MirrorToggle(tgRumble, vibration);
            FluentCombo prompts;
            y = AddComboRow(page, y, "In-Game Button Prompts", "Shared with Controls", new[] { "Auto (Match Your Controller)", "Original (Game Default)", "Xbox (A / B / X / Y)", "PlayStation (Cross / Circle / Square / Triangle)", "Nintendo Switch (B / A / Y / X)" }, out prompts);
            MirrorCombo(cbControllerPrompts, prompts);
            y = AddHeading(page, "Gameplay", y);
            ToggleSwitch invincible;
            y = AddToggleRow(page, y, "Invincibility", "Uses Damage Taken: None in Gameplay", out invincible);
            invincible.Checked = cbDamageTaken.SelectedIndex == 0;
            cbDamageTaken.SelectedIndexChanged += (o, e) => { invincible.Checked = cbDamageTaken.SelectedIndex == 0; };
            invincible.CheckedChanged += (o, e) =>
            {
                if (invincible.Checked && cbDamageTaken.SelectedIndex != 0) cbDamageTaken.SelectedIndex = 0;
                else if (!invincible.Checked && cbDamageTaken.SelectedIndex == 0) cbDamageTaken.SelectedIndex = 2;
            };
            FluentCombo health, speed, damage;
            y = AddComboRow(page, y, "Enemy Health", "Shared with Gameplay", new[] { "0.5x", "1x", "1.5x", "2x", "3x", "5x" }, out health);
            MirrorCombo(cbEnemyHealth, health);
            y = AddComboRow(page, y, "Enemy Speed", "Shared with Gameplay", new[] { "0.75x", "1x", "1.25x", "1.5x", "2x" }, out speed);
            MirrorCombo(cbEnemySpeed, speed);
            y = AddComboRow(page, y, "Damage Taken", "Shared with Gameplay", new[] { "None", "0.5x", "1x", "1.5x", "2x", "3x", "4x" }, out damage);
            MirrorCombo(cbDamageTaken, damage);
            ToggleSwitch regen, lives;
            y = AddToggleRow(page, y, "Regenerate Health", "Shared with Gameplay", out regen);
            MirrorToggle(tgRegenHealth, regen);
            y = AddToggleRow(page, y, "Unlimited Lives", "Shared with Gameplay", out lives);
            MirrorToggle(tgUnlimitedLives, lives);
            var narrative = Theme.Button("Apply", false).Fit(100);
            narrative.Click += (o, e) =>
            {
                tgNarrativeCombat.Checked = true;
                cbEnemyHealth.SelectedIndex = Array.IndexOf(GameplayData.EnemyHealthChoices, 50);
                cbDamageTaken.SelectedIndex = Array.IndexOf(GameplayData.DamageTakenChoices, 50);
            };
            AddRow(page, y, "Narrative Combat", "Halves enemy health, doubles player damage, and halves damage taken", narrative);
            verifyAccessibility = () =>
            {
                Action<FluentCombo, FluentCombo> checkCombo = (source, target) =>
                {
                    int original = source.SelectedIndex;
                    try
                    {
                        source.SelectedIndex = original == 0 ? 1 : 0;
                        if (target.SelectedIndex != source.SelectedIndex) throw new InvalidOperationException("Setting did not update Accessibility");
                        target.SelectedIndex = original;
                        if (source.SelectedIndex != original) throw new InvalidOperationException("Accessibility setting did not update its source");
                    }
                    finally { source.SelectedIndex = original; }
                };
                checkCombo(cbCamHoriz, horizontal);
                checkCombo(cbCamVert, vertical);
                checkCombo(cbFpVert, firstPerson);
                checkCombo(cbControllerPrompts, prompts);
                checkCombo(cbEnemyHealth, health);
                checkCombo(cbEnemySpeed, speed);
                checkCombo(cbDamageTaken, damage);
                foreach (var pair in new[] { Tuple.Create(tgDisableCameraShake, shake), Tuple.Create(tgRegenHealth, regen), Tuple.Create(tgUnlimitedLives, lives), Tuple.Create(tgNoMotionBlur, blur), Tuple.Create(tgAutoCenter, center), Tuple.Create(tgAutoLevel, level), Tuple.Create(tgRumble, vibration) })
                {
                    bool original = pair.Item1.Checked;
                    try
                    {
                        pair.Item1.Checked = !original;
                        if (pair.Item2.Checked != !original) throw new InvalidOperationException("Toggle did not update Accessibility");
                        pair.Item2.Checked = original;
                        if (pair.Item1.Checked != original) throw new InvalidOperationException("Accessibility toggle did not update its source");
                    }
                    finally { pair.Item1.Checked = original; }
                }
                int gamma = slGamma.Value;
                try
                {
                    slGamma.Value = gamma == slGamma.Minimum ? slGamma.Maximum : slGamma.Minimum;
                    if (brightness.Value != slGamma.Value) throw new InvalidOperationException("Brightness did not update Accessibility");
                    brightness.Value = gamma;
                    if (slGamma.Value != gamma) throw new InvalidOperationException("Accessibility brightness did not update Display");
                }
                finally { slGamma.Value = gamma; }
                foreach (var pair in new[] { Tuple.Create(slMouseSens, sensitivity), Tuple.Create(slDeadzone, deadzone) })
                {
                    int original = pair.Item1.Value;
                    try
                    {
                        pair.Item1.Value = original == pair.Item1.Minimum ? pair.Item1.Maximum : pair.Item1.Minimum;
                        if (pair.Item2.Value != pair.Item1.Value) throw new InvalidOperationException("Input slider did not update Accessibility");
                        pair.Item2.Value = original;
                        if (pair.Item1.Value != original) throw new InvalidOperationException("Accessibility slider did not update Controls");
                    }
                    finally { pair.Item1.Value = original; }
                }
                int originalHealth = cbEnemyHealth.SelectedIndex;
                int originalDamage = cbDamageTaken.SelectedIndex;
                try
                {
                    narrative.PerformClick();
                    if (!tgNarrativeCombat.Checked ||
                        GameplayData.EnemyHealthChoices[health.SelectedIndex] != 50 ||
                        GameplayData.DamageTakenChoices[damage.SelectedIndex] != 50)
                        throw new InvalidOperationException("Narrative Combat did not update shared settings");
                    cbDamageTaken.SelectedIndex = 0;
                    if (!invincible.Checked) throw new InvalidOperationException("Damage did not update Invincibility");
                    invincible.Checked = false;
                    if (cbDamageTaken.SelectedIndex != 2) throw new InvalidOperationException("Invincibility did not update Gameplay");
                }
                finally
                {
                    cbEnemyHealth.SelectedIndex = originalHealth;
                    cbDamageTaken.SelectedIndex = originalDamage;
                }
            };
        }

        Surface BuildDisplayPage()
        {
            var page = NewPage();
            int y = AddHeading(page, "Display", 4);
            y = AddComboRow(page, y, "Resolution", "Written directly to DisplaySettings.ini",
                new[] { "3840 x 2160 (4K)", "2560 x 1440 (1440p)", "1920 x 1080 (1080p)", "1280 x 800 (16:10 / Handheld)", "1280 x 720 (720p)", "Custom" },
                out cbResolution);
            cbResolution.SelectedIndexChanged += (o, e) =>
            {
                if (loading) return;
                bool custom = cbResolution.SelectedIndex == Presets.Length;
                ShowRow(customResCard, custom);
                if (!custom && cbResolution.SelectedIndex >= 0 && cbResolution.SelectedIndex < Presets.Length)
                {
                    var p = Presets[cbResolution.SelectedIndex];
                    tbWidth.Text = p.Item1.ToString();
                    tbHeight.Text = p.Item2.ToString();
                }
                ScheduleSave();
            };

            customResCard = AddCard(page, y, 56);
            var lw = Theme.Label("Custom width", Theme.BodyStrong);
            lw.Location = new Point(16, 18);
            customResCard.Controls.Add(lw);
            tbWidth = new TextField { Bounds = new Rectangle(130, 12, 96, 32), Text = "1920" };
            tbWidth.Box.TextChanged += (o, e) => ScheduleSave();
            customResCard.Controls.Add(tbWidth);
            var lh = Theme.Label("Height", Theme.BodyStrong);
            lh.Location = new Point(250, 18);
            customResCard.Controls.Add(lh);
            tbHeight = new TextField { Bounds = new Rectangle(312, 12, 96, 32), Text = "1080" };
            tbHeight.Box.TextChanged += (o, e) => ScheduleSave();
            customResCard.Controls.Add(tbHeight);
            y += 62;

            y = AddToggleRow(page, y, "Fullscreen", "Run Psychonauts in fullscreen mode", out tgFullscreen);
            y = AddToggleRow(page, y, "Vertical Sync (VSync)", "Off by default to avoid mouse input lag", out tgVSync);
            y = AddComboRow(page, y, "Frame rate limit", "VSync can also limit the frame rate", new[] { "Unlimited", "60 FPS", "120 FPS", "144 FPS", "240 FPS" }, out cbFrameLimit);
            y = AddToggleRow(page, y, "Show Framerate", "Frames per second, in the top left corner of the game", out tgFramerate);
            y = AddSliderRow(page, y, "Gamma Correction", "Adjust display brightness (0.50 to 2.00)", 50, 200, 100, out slGamma, out lblGamma);
            slGamma.ValueChanged += (o, e) =>
            {
                lblGamma.Text = (slGamma.Value / 100.0).ToString("0.00", CultureInfo.InvariantCulture);
                ScheduleSave();
            };

            ShowRow(customResCard, false);

            return page;
        }

        Surface BuildGraphicsPage()
        {
            var page = NewPage();
            int y = AddHeading(page, "Graphics Quality", 4);
            y = AddToggleRow(page, y, "Shadows", "Character and environment shadows", out tgShadows);
            y = AddToggleRow(page, y, "Anti-Aliasing (FSAA)", "Hardware fullscreen anti-aliasing", out tgFsaa);
            y = AddToggleRow(page, y, "Full-Screen Effects (FSFX)", "Bloom, mental-world post-processing, and blur", out tgFsfx);
            y = AddToggleRow(page, y, "Advanced Shading", "Modern lighting and shader effects", out tgShading);

            y += 8;
            y = AddHeading(page, "Enhanced Graphics", y);
            y = AddNote(page, y, "Uses psygraphics_d3d9.dll automatically when enabled; removed at Default and never overwrites ReShade.");

            y = AddSliderRow(page, y, "Draw Distance", "Extend far clip plane (1.0x to 4.0x)", 10, 40, 10, out slDrawDist, out lblDrawDist);
            slDrawDist.ValueChanged += (o, e) =>
            {
                double val = Math.Round((slDrawDist.Value / 10.0) * 2.0) / 2.0;
                lblDrawDist.Text = val.ToString("0.0", CultureInfo.InvariantCulture) + "x";
                ScheduleSave();
            };

            y = AddComboRow(page, y, "Object Detail / LOD Distance", "Keep full-detail models, grass, and props visible farther away",
                new[] { "Default", "Extended (2x)", "Ultra (3x)", "Maximum (4x / No Pop-in)" }, out cbLod);
            y = AddComboRow(page, y, "Distance Fog", "Push back or disable far fog",
                new[] { "Default", "2x Farther", "4x Farther", "Disabled" }, out cbFog);
            y = AddComboRow(page, y, "Anisotropic Filtering", "Sharpen angled ground and wall textures",
                new[] { "Default", "2x", "4x", "8x", "16x (Best)" }, out cbAf);
            y = AddComboRow(page, y, "Anti-Aliasing (MSAA)", "Multisample anti-aliasing via D3D9 proxy",
                new[] { "Default", "2x MSAA", "4x MSAA", "8x MSAA" }, out cbMsaa);
            y = AddComboRow(page, y, "Texture Sharpness", "Mipmap LOD bias for crisper textures",
                new[] { "Default (0.0)", "Sharp (-0.5)", "Extra Sharp (-1.0)" }, out cbSharpness);

            y = AddSliderRow(page, y, "Camera FOV", "Field of view override (74 = game default)", 74, 120, 74, out slFov, out lblFov);
            slFov.ValueChanged += (o, e) =>
            {
                lblFov.Text = slFov.Value <= 74 ? "Default" : slFov.Value + " deg";
                ScheduleSave();
            };

            y = AddComboRow(page, y, "Menu Blur / Effects Quality", "Upscale post-process render targets",
                new[] { "Default (1x)", "2x", "4x", "8x" }, out cbBlur);
            y = AddComboRow(page, y, "Character Shadow Resolution", "Higher resolution projected shadows",
                new[] { "Default (1x)", "2x (256 / 128)", "4x (512 / 256)", "8x (1024 / 512)" }, out cbShadowRes);
            y = AddToggleRow(page, y, "Alpha-to-Coverage", "Smooth foliage transparency when MSAA is enabled", out tgAlphaToCov);
            y = AddToggleRow(page, y, "Force Trilinear Filtering", "Eliminate mipmap transition seams", out tgTrilinear);
            y = AddToggleRow(page, y, "4:3 Videos", "Preserve the original proportions of opening videos and cutscenes in native Windows", out tgPillarboxVideos);
            y = AddToggleRow(page, y, "Disable Bloom / Glow", "Remove soft glow bloom pass for a cleaner image", out tgNoBloom);
            y = AddToggleRow(page, y, "Disable Motion Blur", "Turn off camera and movement motion blur", out tgNoMotionBlur);

            var recommendedBtn = Theme.Button("Recommended Graphics", false, Theme.GlyphRefresh).Fit(200);
            recommendedBtn.Location = new Point(0, 4);
            recommendedBtn.Click += (o, e) => ResetGraphics(EnhancedGraphicsData.Recommended());
            var defaultsBtn = Theme.Button("Game Default Graphics", false, Theme.GlyphRefresh).Fit(200);
            defaultsBtn.Location = new Point(recommendedBtn.Right + 8, 4);
            defaultsBtn.Click += (o, e) => ResetGraphics(new EnhancedGraphicsData());
            var buttons = new Surface();
            AddCard(page, y, 36, buttons);
            buttons.Controls.AddRange(new Control[] { recommendedBtn, defaultsBtn });

            return page;
        }

        Surface BuildLaunchPage()
        {
            var page = NewPage();
            int y = 4;

            AddCard(page, y, 48, updateBar);
            updateBar.Severity = Severity.Info;
            btnInstallUpdate.Fit(126);
            btnInstallUpdate.Location = new Point(updateBar.Width - btnInstallUpdate.Width - 10, 8);
            btnInstallUpdate.Anchor = AnchorStyles.Top | AnchorStyles.Right;
            btnInstallUpdate.Click += (o, e) => InstallUpdate();
            updateBar.Controls.Add(btnInstallUpdate);
            ShowRow(updateBar, false);

            AddCard(page, y, 48, gameStatusBar);
            y += 62;

            y = AddHeading(page, "Game Folder", y);
            var dirCard = AddCard(page, y, 64);
            var btnBrowse = Theme.Button("Browse...", false, Theme.GlyphFolder).Fit(116);
            btnGogInstall = Theme.Button("Install...", false);
            btnGogInstall.Click += (o, e) => InstallFromGog();
            MatchWidths(btnBrowse, btnGogInstall);
            btnBrowse.Location = new Point(dirCard.Width - btnBrowse.Width - 16, 16);
            btnBrowse.Anchor = AnchorStyles.Top | AnchorStyles.Right;
            tbGameDir = new TextField { Bounds = new Rectangle(16, 16, btnBrowse.Left - 24, 32), Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right };
            tbGameDir.Box.TextChanged += (o, e) =>
            {
                if (!loading && tgSubtitles != null && AutomaticChecks)
                {
                    loading = true;
                    tgSubtitles.Checked = LauncherCore.LoadShowSubtitles(tbGameDir.Text.Trim());
                    RefreshAudioVolumes(tbGameDir.Text.Trim());
                    loading = false;
                }
                ScheduleSave();
            };
            dirCard.Controls.Add(tbGameDir);
            btnBrowse.Click += (o, e) =>
            {
                var picked = FolderPicker.Select(this, "Choose Psychonauts Install Folder", tbGameDir.Text.Trim());
                if (!string.IsNullOrEmpty(picked))
                {
                    tbGameDir.Text = picked;
                    SaveImmediate();
                }
            };
            dirCard.Controls.Add(btnBrowse);
            y += 70;

            AddRow(page, y, "GOG Backup Installer", "Install the game from setup_psychonauts_*.exe and its .bin files", btnGogInstall);
            y += 72;
            btnPcCdPatch = Theme.Button("Apply 1.04...", false);
            btnPcCdPatch.Click += (o, e) => ApplyPcCdPatch();
            pcCdPatchRow = AddRow(page, y, "PC CD Update", "Back up the original files and run your verified official patch.", btnPcCdPatch);
            ShowRow(pcCdPatchRow, false);
            y += 72;

            y = AddHeading(page, "Extra Launch Arguments", y);
            var argsCard = AddCard(page, y, 64);
            tbExtraArgs = new TextField { Bounds = new Rectangle(16, 16, argsCard.Width - 32, 32), Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right };
            tbExtraArgs.Box.TextChanged += (o, e) => ScheduleSave();
            argsCard.Controls.Add(tbExtraArgs);
            y += 78;

            y = AddHeading(page, "Reset All Settings", y);
            y = AddResetRow(page, y, "Reset to Recommended", "See farther with more detail and a wider view, and use modern controls", ApplyRecommendedDefaults);
            y = AddResetRow(page, y, "Reset to Game Defaults", "Everything the way the game shipped in 2005", ApplyGameDefaults);

            return page;
        }

        Surface BuildControlsPage()
        {
            var page = NewPage();
            int y = 4;

            profilesBar = new InfoBar { Severity = Severity.Info, Text = "Checking Psychonauts save profiles..." };
            AddCard(page, y, 48, profilesBar);
            var btnSync = Theme.Button("Sync Profiles", false, Theme.GlyphSync).Fit(126);
            btnSync.Location = new Point(profilesBar.Width - btnSync.Width - 10, 8);
            btnSync.Anchor = AnchorStyles.Top | AnchorStyles.Right;
            btnSync.Click += (o, e) => SyncProfiles(true);
            profilesBar.Controls.Add(btnSync);
            y += 62;

            y = AddHeading(page, "Camera Behavior & Feel", y);
            y = AddComboRow(page, y, "Horizontal Camera (X)", "Left/right third-person look direction",
                new[] { "Modern (Right = Look Right)", "Classic 2005 (Inverted X)" }, out cbCamHoriz);
            y = AddComboRow(page, y, "Vertical Camera (Y)", "Up/down third-person look direction",
                new[] { "Modern (Up = Look Up)", "Inverted (Flight Style)" }, out cbCamVert);
            y = AddComboRow(page, y, "First-Person Vertical Aim", "Up/down aim in first-person view",
                new[] { "Standard (Up = Aim Up)", "Inverted (Flight Style)" }, out cbFpVert);
            y = AddToggleRow(page, y, "Auto-Center Camera Behind Raz", "On: swings behind Raz while moving. Off: keeps your horizontal camera angle.", out tgAutoCenter);
            y = AddToggleRow(page, y, "Auto-Level Camera Pitch", "On: tilts back to level while moving. Off: keeps your vertical camera angle.", out tgAutoLevel);
            y = AddToggleRow(page, y, "Controller Vibration (Rumble)", "Enable force feedback on gamepads", out tgRumble);
            y = AddToggleRow(page, y, "Fix Modern Controller Camera Spin", "Remaps right stick axes (JoyRotX / JoyRotY)", out tgSpinFix);
            y = AddComboRow(page, y, "In-Game Button Prompts", "Replaces button prompt icons (originals are backed up safely)",
                new[] { "Auto (Match Your Controller)", "Original (Game Default)", "Xbox (A / B / X / Y)", "PlayStation (Cross / Circle / Square / Triangle)", "Nintendo Switch (B / A / Y / X)" },
                out cbControllerPrompts);
            y = AddToggleRow(page, y, "Controller Hot-Plug & Any-Slot Fix", "Routes any active XInput controller to slot 0 and enables hot-plugging", out tgHotplugFix);
            y = AddToggleRow(page, y, "Swap Nintendo Switch A/B & X/Y Buttons", "Matches physical Nintendo Switch face-button layout via XInput proxy", out tgSwapAbxy);

            y = AddSliderRow(page, y, "Mouse Sensitivity", "Camera turn speed (0.10 to 2.00)", 10, 200, 50, out slMouseSens, out lblMouseSens);
            slMouseSens.ValueChanged += (o, e) =>
            {
                lblMouseSens.Text = (slMouseSens.Value / 100.0).ToString("0.00", CultureInfo.InvariantCulture);
                ScheduleSave();
            };

            y = AddSliderRow(page, y, "Controller Deadzone", "Analog stick deadzone (0.05 to 0.40)", 5, 40, 15, out slDeadzone, out lblDeadzone);
            slDeadzone.ValueChanged += (o, e) =>
            {
                lblDeadzone.Text = (slDeadzone.Value / 100.0).ToString("0.00", CultureInfo.InvariantCulture);
                ScheduleSave();
            };

            y += 8;
            y = AddHeading(page, "Keyboard & Mouse Bindings", y);
            var kbBar = AddCard(page, y, 52);
            var kbModern = Theme.Button("Modern PC (E Interact)").Fit(170);
            kbModern.Location = new Point(12, 10);
            kbModern.Click += (o, e) => ApplyKbPreset(LauncherCore.ModernKbPreset, "Applied Modern PC keyboard preset.");
            var kbClassic = Theme.Button("Classic PC (F Interact)").Fit(166);
            kbClassic.Location = new Point(kbModern.Right + 8, 10);
            kbClassic.Click += (o, e) => ApplyKbPreset(LauncherCore.ClassicKbPreset, "Applied Classic PC keyboard preset.");
            var kbEsdf = Theme.Button("ESDF").Fit(86);
            kbEsdf.Location = new Point(kbClassic.Right + 8, 10);
            kbEsdf.Click += (o, e) => ApplyKbPreset(LauncherCore.EsdfKbPreset, "Applied ESDF keyboard preset.");
            kbBar.Controls.AddRange(new Control[] { kbModern, kbClassic, kbEsdf });
            y += 58;

            var kbCard = AddCard(page, y, LauncherCore.InputActions.Length * 40 + 16);
            int by = 10;
            foreach (var act in LauncherCore.InputActions)
            {
                var actionKey = act.Key;
                var lbl = Theme.Label(act.Label, Theme.Body);
                lbl.Location = new Point(16, by + 6);
                kbCard.Controls.Add(lbl);
                var cb = new FluentCombo { Location = new Point(kbCard.Width - 256, by), Width = 240, Anchor = AnchorStyles.Top | AnchorStyles.Right };
                foreach (var opt in LauncherCore.KeyboardOptions) cb.Items.Add(opt);
                cb.SelectedIndexChanged += (o, e) => OnBindingChanged(actionKey, cb, kbBindings, kbCombos, LauncherCore.KeyboardOptions);
                kbCard.Controls.Add(cb);
                kbCombos[actionKey] = cb;
                by += 40;
            }
            y += kbCard.Height + 14;

            y = AddHeading(page, "Controller / Gamepad Bindings", y);
            var gpBar = AddCard(page, y, 52);
            var gpModern = Theme.Button("Modern Controller (Xbox / PS / Deck)").Fit(260);
            gpModern.Location = new Point(12, 10);
            gpModern.Click += (o, e) => ApplyGpPreset(LauncherCore.ModernGpPreset, "Applied Modern Controller preset.");
            var gpClassic = Theme.Button("Classic Gamepad").Fit(146);
            gpClassic.Location = new Point(gpModern.Right + 8, 10);
            gpClassic.Click += (o, e) => ApplyGpPreset(LauncherCore.ClassicGpPreset, "Applied Classic Gamepad preset.");
            gpBar.Controls.AddRange(new Control[] { gpModern, gpClassic });
            y += 58;

            var gpCard = AddCard(page, y, LauncherCore.InputActions.Length * 40 + 16);
            by = 10;
            foreach (var act in LauncherCore.InputActions)
            {
                var actionKey = act.Key;
                var lbl = Theme.Label(act.Label, Theme.Body);
                lbl.Location = new Point(16, by + 6);
                gpCard.Controls.Add(lbl);
                var cb = new FluentCombo { Location = new Point(gpCard.Width - 256, by), Width = 240, Anchor = AnchorStyles.Top | AnchorStyles.Right };
                foreach (var opt in LauncherCore.GamepadOptions) cb.Items.Add(opt);
                cb.SelectedIndexChanged += (o, e) => OnBindingChanged(actionKey, cb, gpBindings, gpCombos, LauncherCore.GamepadOptions);
                gpCard.Controls.Add(cb);
                gpCombos[actionKey] = cb;
                by += 40;
            }

            return page;
        }

        Surface BuildGameplayPage()
        {
            var page = NewPage();
            int y = AddNote(page, 4, "Gameplay options are for single player. In multiplayer, the host picks the rules.");

            y += 8;
            y = AddToggleRow(page, y, "Standard Brain", "Original start menu without multiplayer or the museum", out tgStandardBrain);
            y = AddHeading(page, "Animals", y);
            y = AddToggleRow(page, y, "Friendly Animals at Camp", "Bears and cougars leave Raz alone, and he can't hurt them", out tgHostileAnimals);
            y = AddToggleRow(page, y, "Protect Harmless Animals", "Raz can't attack them, as in Psychonauts 2. Use the toggle below for Holiday Dinner", out tgProtectAnimals);
            y = AddToggleRow(page, y, "Grant Holiday Dinner Achievement", "Unlocks Holiday Dinner (ACH_HOLIDAY_DINNER) on Steam without hurting animals", out tgGrantHolidayDinner);

            y += 8;
            y = AddHeading(page, "Difficulty", y);
            y = AddToggleRow(page, y, "Enemies Attack", "When off, enemies leave Raz alone and nothing hurts him. A boss fight may need this on", out tgEnemiesAttack);
            y = AddComboRow(page, y, "Enemy Health", "How many hits enemies and bosses take",
                new[] { "0.5x", "1x", "1.5x", "2x", "3x", "5x" }, out cbEnemyHealth);
            y = AddComboRow(page, y, "Enemy Speed", "How fast enemies move and attack",
                new[] { "0.75x", "1x", "1.25x", "1.5x", "2x" }, out cbEnemySpeed);
            y = AddToggleRow(page, y, "One-Hit KO", "Any hit knocks Raz out", out tgOneHitKo);
            y = AddToggleRow(page, y, "Original Meat Circus", "Undoes most of what 2011 made easier: less health for Little Oly, faster knives, higher water and the original camera", out tgMeatCircus);
            y = AddToggleRow(page, y, "Narrative Combat", "Halves enemy health and doubles player damage for story-focused combat", out tgNarrativeCombat);

            y += 8;
            y = AddHeading(page, "Speed and Size", y);
            y = AddComboRow(page, y, "Gravity", "How fast Raz falls. Lower gravity also means higher jumps",
                new[] { "Moon", "Low", "Normal", "Heavy" }, out cbGravity);
            y = AddComboRow(page, y, "Player Speed", "How fast Raz runs, rolls, and grinds",
                new[] { "Slow", "Normal", "Fast", "Turbo", "Hyper" }, out cbPlayerSpeed);
            y = AddComboRow(page, y, "Player Size", "How big Raz is",
                new[] { "Tiny", "Small", "Normal", "Big", "Giant" }, out cbPlayerSize);

            y += 8;
            y = AddHeading(page, "Cheats", y);
            y = AddToggleRow(page, y, "Unlock All Abilities", "Raz has every PSI power. Turn off to go back to the ones he has earned", out tgUnlockPowers);
            y = AddToggleRow(page, y, "Unlock All Items", "Every shop item and tool, but no story items. They stay in your save", out tgUnlockItems);
            y = AddComboRow(page, y, "Damage Taken", "How much health Raz loses when he gets hurt",
                new[] { "None", "0.5x", "1x", "1.5x", "2x", "3x", "4x" }, out cbDamageTaken);
            y = AddToggleRow(page, y, "Disable Camera Shake", "Suppress camera shake during gameplay", out tgDisableCameraShake);
            y = AddToggleRow(page, y, "Regenerate Health", "Raz slowly heals, as he does at a high rank", out tgRegenHealth);
            y = AddToggleRow(page, y, "Unlimited Lives", "Raz is never thrown out of a mind for running out of lives", out tgUnlimitedLives);
            y = AddToggleRow(page, y, "Unlimited PSI Blast and Confusion", "Ammo refills by itself", out tgUnlimitedAmmo);
            return page;
        }

        Surface BuildFixesPage()
        {
            var page = NewPage();
            int y = AddHeading(page, "Original Game Bugs", 4);
            y = AddNote(page, y, "Fixed while the game runs, in single player. The game's files aren't changed.");
            y = AddToggleRow(page, y, "Fix Known Bugs", "Fixes mistakes in the original game", out tgFixBugs);
            lblFixBugs = ((RowCard)page.Controls[page.Controls.Count - 1]).Help;
            tgFixBugs.CheckedChanged += (o, e) => SetAllBugFixes();
            int firstFix = page.Controls.Count;
            y = AddToggleRow(page, y, "Raz Speaks His Own Lines", "Boyd the milkman and Dr. Loboto no longer say Raz's replies for him", out tgRazLines);
            y = AddToggleRow(page, y, "Boyd's Missing Replies", "Boyd answers when Raz shows him the hedge trimmers or Lili's bracelet", out tgBoydItems);
            y = AddToggleRow(page, y, "Fred's Missing Comments", "Fred talks about his gnome, teddy bear, and gurney wheel", out tgFredProps);
            y = AddToggleRow(page, y, "Butcher's Leftover Flames", "The cleaver flames go out when the Butcher leaves", out tgCleaverFire);
            y = AddToggleRow(page, y, "Start Menu Camera", "Return the camera to the brain after the opening walk", out tgStartCamera);
            bugFixCards.AddRange(page.Controls.Cast<Control>().Skip(firstFix));
            foreach (var fix in BugFixes) fix.CheckedChanged += (o, e) => RefreshBugFixes();

            y += 8;
            y = AddHeading(page, "Windows Compatibility", y);
            y = AddToggleRow(page, y, "High-DPI Scaling Fix", "Prevents zoomed/cropped screen and cursor offset on 125%-200% displays", out tgHighDpi);
            y = AddToggleRow(page, y, "Windows XP SP3 Compatibility Mode", "Helps resolve startup or cutscene crashes on some systems", out tgCompatMode);
            y = AddToggleRow(page, y, "Limit CPU Affinity to 2 Cores", "Fixes cutscene freezes on high-core-count CPUs", out tgLimitCpu);
            RefreshBugFixes();
            return page;
        }

        ToggleSwitch[] BugFixes
        {
            get { return new[] { tgRazLines, tgBoydItems, tgFredProps, tgCleaverFire, tgStartCamera }; }
        }

        // Matches the Fix Known Bugs switch to the fixes below it, and shows or hides those.
        void RefreshBugFixes()
        {
            if (settingBugFixes) return;
            int on = BugFixes.Count(fix => fix.Checked), total = BugFixes.Length;
            settingBugFixes = true;
            tgFixBugs.Checked = on == total;
            settingBugFixes = false;
            lblFixBugs.Text = on > 0 && on < total
                ? on + " of " + total + " fixes are on"
                : "Fixes " + total + " mistakes in the original game";
            foreach (var card in bugFixCards) ShowRow(card, !tgFixBugs.Checked);
        }

        void SetAllBugFixes()
        {
            if (settingBugFixes || loading) return;
            settingBugFixes = true;
            foreach (var fix in BugFixes) fix.Checked = tgFixBugs.Checked;
            settingBugFixes = false;
            RefreshBugFixes();
        }

        void OnBindingChanged(string actionKey, FluentCombo combo, Dictionary<string, string> map, Dictionary<string, FluentCombo> combos, KeyChoice[] options)
        {
            if (loading || combo.SelectedIndex < 0 || combo.SelectedIndex >= options.Length) return;
            var newTok = options[combo.SelectedIndex].Key;
            string oldTok;
            map.TryGetValue(actionKey, out oldTok);
            if (string.Equals(oldTok, newTok, StringComparison.OrdinalIgnoreCase)) return;

            // Automatic duplicate-key swap.
            string conflict = null;
            foreach (var kv in map)
            {
                if (!string.Equals(kv.Key, actionKey, StringComparison.OrdinalIgnoreCase) &&
                    string.Equals(kv.Value, newTok, StringComparison.OrdinalIgnoreCase))
                {
                    conflict = kv.Key;
                    break;
                }
            }
            map[actionKey] = newTok;
            if (conflict != null && !string.IsNullOrEmpty(oldTok))
            {
                map[conflict] = oldTok;
                loading = true;
                SyncComboList(map, combos, options);
                loading = false;
            }
            ScheduleSave();
        }

        void ApplyKbPreset(Dictionary<string, string> preset, string msg)
        {
            loading = true;
            foreach (var kv in preset) kbBindings[kv.Key] = kv.Value;
            SyncComboList(kbBindings, kbCombos, LauncherCore.KeyboardOptions);
            loading = false;
            SaveImmediate();
            statusLabel.Text = msg;
        }

        void ApplyGpPreset(Dictionary<string, string> preset, string msg)
        {
            loading = true;
            foreach (var kv in preset) gpBindings[kv.Key] = kv.Value;
            SyncComboList(gpBindings, gpCombos, LauncherCore.GamepadOptions);
            loading = false;
            SaveImmediate();
            statusLabel.Text = msg;
        }

        static void SyncComboList(Dictionary<string, string> map, Dictionary<string, FluentCombo> combos, KeyChoice[] options)
        {
            foreach (var kv in combos)
            {
                string tok;
                map.TryGetValue(kv.Key, out tok);
                int idx = Array.FindIndex(options, o => string.Equals(o.Key, tok, StringComparison.OrdinalIgnoreCase));
                kv.Value.SelectedIndex = idx >= 0 ? idx : 0;
            }
        }

        void ShowResolution(Size size)
        {
            int preset = Array.FindIndex(Presets, p => p.Item1 == size.Width && p.Item2 == size.Height);
            cbResolution.SelectedIndex = preset >= 0 ? preset : Presets.Length;
            ShowRow(customResCard, preset < 0);
            tbWidth.Text = size.Width.ToString();
            tbHeight.Text = size.Height.ToString();
        }

        void RefreshAudioVolumes(string gameDir)
        {
            if (audioSliders[0] == null || !AutomaticChecks) return;
            if (slPacketSize != null && slMusicPacketSize != null && tgPreloadVoice != null)
            {
                var streaming = LauncherCore.LoadAudioStreaming(gameDir);
                slPacketSize.Value = streaming[0];
                slMusicPacketSize.Value = streaming[1];
                lblPacketSize.Text = streaming[0] + " ms";
                lblMusicPacketSize.Text = streaming[1] + " ms";
                tgPreloadVoice.Checked = streaming[2] != 0;
            }
            var values = LauncherCore.LoadAudioVolumes(gameDir);
            int ambient = LauncherCore.LoadAmbientVolume();
            if (ambientCombo != null) ambientCombo.SelectedIndex = ambient < 0 ? 0 : 1 + (int)Math.Round(ambient / 5.0);
            for (int i = 0; i < values.Length; ++i)
            {
                audioSliders[i].Value = (int)Math.Round(values[i] * 100);
                audioLabels[i].Text = audioSliders[i].Value + "%";
            }
        }

        void LoadState()
        {
            loading = true;
            var st = AutomaticChecks ? LauncherCore.LoadAll(overrideGameDir) : new LoadedState();
            if (!AutomaticChecks && overrideGameDir != null) // for pictures with a game folder; nothing is saved
            {
                st.GameDir = overrideGameDir;
                st.ValidGame = true;
            }

            ShowResolution(new Size(st.Settings.ScreenWidth, st.Settings.ScreenHeight));
            tgFullscreen.Checked = st.Settings.Fullscreen;
            tgVSync.Checked = st.Settings.VSync;
            cbFrameLimit.SelectedIndex = Math.Max(0, Array.IndexOf(FrameLimits, st.Settings.FrameLimit));
            tgShadows.Checked = st.Settings.Shadows;
            tgFsaa.Checked = st.Settings.Fsaa;
            tgFsfx.Checked = st.Settings.Fsfx;
            tgShading.Checked = st.Settings.AdvancedShading;
            slGamma.Value = (int)Math.Round(st.Settings.GammaCorrection * 100);
            lblGamma.Text = st.Settings.GammaCorrection.ToString("0.00", CultureInfo.InvariantCulture);

            ShowEnhancedGraphics(st.EnhancedGraphics);

            cbCamHoriz.SelectedIndex = st.Controls.ModernCamHoriz ? 0 : 1;
            cbCamVert.SelectedIndex = st.Controls.ModernCamVert ? 0 : 1;
            cbFpVert.SelectedIndex = st.Controls.InvertFpVert ? 1 : 0;
            tgAutoCenter.Checked = st.Controls.AutoCenterCamera;
            tgAutoLevel.Checked = st.Controls.AutoLevelCameraPitch;
            tgRumble.Checked = st.Controls.EnableRumble;
            tgSpinFix.Checked = st.Fixes.FixControllerSpin;
            cbControllerPrompts.SelectedIndex = Math.Max(0, Array.IndexOf(PromptModes, st.Controls.ControllerPrompts));
            tgHotplugFix.Checked = st.Controls.ControllerHotplugFix;
            tgSwapAbxy.Checked = st.Controls.ControllerSwapAbxy;
            slMouseSens.Value = (int)Math.Round(st.Controls.MouseSensitivity * 100);
            lblMouseSens.Text = st.Controls.MouseSensitivity.ToString("0.00", CultureInfo.InvariantCulture);
            slDeadzone.Value = (int)Math.Round(st.Controls.JoystickDeadzone * 100);
            lblDeadzone.Text = st.Controls.JoystickDeadzone.ToString("0.00", CultureInfo.InvariantCulture);

            foreach (var kv in st.Controls.KeyboardBindings) kbBindings[kv.Key] = kv.Value;
            foreach (var kv in st.Controls.GamepadBindings) gpBindings[kv.Key] = kv.Value;
            SyncComboList(kbBindings, kbCombos, LauncherCore.KeyboardOptions);
            SyncComboList(gpBindings, gpCombos, LauncherCore.GamepadOptions);

            tgStandardBrain.Checked = st.Gameplay.StandardBrain;
            tgHostileAnimals.Checked = !st.Gameplay.HostileCampAnimals;
            tgProtectAnimals.Checked = st.Gameplay.ProtectAnimals;
            tgGrantHolidayDinner.Checked = st.Gameplay.GrantHolidayDinner;
            tgEnemiesAttack.Checked = st.Gameplay.EnemiesAttack;
            tgOneHitKo.Checked = st.Gameplay.OneHitKo;
            tgMeatCircus.Checked = st.Gameplay.OriginalMeatCircus;
            tgNarrativeCombat.Checked = st.Gameplay.NarrativeCombat;
            cbDamageTaken.SelectedIndex = Array.IndexOf(GameplayData.DamageTakenChoices, st.Gameplay.DamageTaken);
            cbEnemyHealth.SelectedIndex = Array.IndexOf(GameplayData.EnemyHealthChoices, st.Gameplay.EnemyHealth);
            cbEnemySpeed.SelectedIndex = Array.IndexOf(GameplayData.EnemySpeedChoices, st.Gameplay.EnemySpeed);
            cbGravity.SelectedIndex = Array.IndexOf(GameplayData.GravityChoices, st.Gameplay.Gravity);
            cbPlayerSpeed.SelectedIndex = Array.IndexOf(GameplayData.PlayerSpeedChoices, st.Gameplay.PlayerSpeed);
            cbPlayerSize.SelectedIndex = Array.IndexOf(GameplayData.PlayerSizeChoices, st.Gameplay.PlayerSize);
            tgDisableCameraShake.Checked = st.Gameplay.DisableCameraShake;
            cbCameraShake.SelectedIndex = Array.IndexOf(GameplayData.CameraShakeChoices, st.Gameplay.CameraShake);
            tgRegenHealth.Checked = st.Gameplay.RegenerateHealth;
            tgUnlimitedLives.Checked = st.Gameplay.UnlimitedLives;
            tgUnlimitedAmmo.Checked = st.Gameplay.UnlimitedAmmo;
            tgUnlockPowers.Checked = st.Gameplay.UnlockPowers;
            tgUnlockItems.Checked = st.Gameplay.UnlockItems;
            tgRazLines.Checked = st.Fixes.FixRazLines;
            tgBoydItems.Checked = st.Fixes.FixBoydItems;
            tgFredProps.Checked = st.Fixes.FixFredProps;
            tgCleaverFire.Checked = st.Fixes.FixCleaverFire;
            tgStartCamera.Checked = st.Fixes.FixStartCamera;
            RefreshBugFixes();
            tgHighDpi.Checked = st.Fixes.WindowsHighDpiFix;
            tgCompatMode.Checked = st.Fixes.WindowsCompatMode;
            tgLimitCpu.Checked = st.Fixes.WindowsLimitCpuCores;
            tbGameDir.Text = st.GameDir;
            tgSubtitles.Checked = AutomaticChecks && LauncherCore.LoadShowSubtitles(st.GameDir);
            RefreshAudioVolumes(st.GameDir);
            tbExtraArgs.Text = st.ExtraArgs;

            loading = false;
            gogInstallerFound = AutomaticChecks && !st.ValidGame && GogInstaller.Find() != null;
            UpdateStatusBars(st.ValidGame, st.ProfilesFound, st.ProfileNames);
        }

        void Collect(out DisplaySettingsData s, out ModernizationFixesData f, out ControlSettingsData c, out EnhancedGraphicsData eg, out GameplayData g)
        {
            int w, h;
            if (!int.TryParse(tbWidth.Text.Trim(), out w)) w = 1920;
            if (!int.TryParse(tbHeight.Text.Trim(), out h)) h = 1080;
            s = new DisplaySettingsData
            {
                ScreenWidth = Math.Max(640, Math.Min(7680, w)),
                ScreenHeight = Math.Max(480, Math.Min(4320, h)),
                Fullscreen = tgFullscreen.Checked,
                VSync = tgVSync.Checked,
                FrameLimit = FrameLimits[Math.Max(0, cbFrameLimit.SelectedIndex)],
                Shadows = tgShadows.Checked,
                Fsaa = tgFsaa.Checked,
                Fsfx = tgFsfx.Checked,
                AdvancedShading = tgShading.Checked,
                GammaCorrection = slGamma.Value / 100.0,
            };
            f = new ModernizationFixesData
            {
                FixControllerSpin = tgSpinFix.Checked,
                WindowsHighDpiFix = tgHighDpi.Checked,
                WindowsCompatMode = tgCompatMode.Checked,
                WindowsLimitCpuCores = tgLimitCpu.Checked,
                FixRazLines = tgRazLines.Checked,
                FixBoydItems = tgBoydItems.Checked,
                FixFredProps = tgFredProps.Checked,
                FixCleaverFire = tgCleaverFire.Checked,
                FixStartCamera = tgStartCamera.Checked,
            };
            g = new GameplayData
            {
                StandardBrain = tgStandardBrain.Checked,
                HostileCampAnimals = !tgHostileAnimals.Checked,
                ProtectAnimals = tgProtectAnimals.Checked,
                GrantHolidayDinner = tgGrantHolidayDinner.Checked,
                EnemiesAttack = tgEnemiesAttack.Checked,
                OneHitKo = tgOneHitKo.Checked,
                OriginalMeatCircus = tgMeatCircus.Checked,
                NarrativeCombat = tgNarrativeCombat.Checked,
                DamageTaken = GameplayData.DamageTakenChoices[Math.Max(0, cbDamageTaken.SelectedIndex)],
                EnemyHealth = GameplayData.EnemyHealthChoices[Math.Max(0, cbEnemyHealth.SelectedIndex)],
                EnemySpeed = GameplayData.EnemySpeedChoices[Math.Max(0, cbEnemySpeed.SelectedIndex)],
                Gravity = GameplayData.GravityChoices[Math.Max(0, cbGravity.SelectedIndex)],
                PlayerSpeed = GameplayData.PlayerSpeedChoices[Math.Max(0, cbPlayerSpeed.SelectedIndex)],
                PlayerSize = GameplayData.PlayerSizeChoices[Math.Max(0, cbPlayerSize.SelectedIndex)],
                CameraShake = GameplayData.CameraShakeChoices[Math.Max(0, cbCameraShake.SelectedIndex)],
                DisableCameraShake = tgDisableCameraShake.Checked,
                RegenerateHealth = tgRegenHealth.Checked,
                UnlimitedLives = tgUnlimitedLives.Checked,
                UnlimitedAmmo = tgUnlimitedAmmo.Checked,
                UnlockPowers = tgUnlockPowers.Checked,
                UnlockItems = tgUnlockItems.Checked,
            };
            c = new ControlSettingsData
            {
                ModernCamHoriz = cbCamHoriz.SelectedIndex == 0,
                ModernCamVert = cbCamVert.SelectedIndex == 0,
                InvertFpVert = cbFpVert.SelectedIndex == 1,
                AutoCenterCamera = tgAutoCenter.Checked,
                AutoLevelCameraPitch = tgAutoLevel.Checked,
                EnableRumble = tgRumble.Checked,
                MouseSensitivity = slMouseSens.Value / 100.0,
                JoystickDeadzone = slDeadzone.Value / 100.0,
                ControllerPrompts = PromptModes[Math.Max(0, Math.Min(PromptModes.Length - 1, cbControllerPrompts.SelectedIndex))],
                ControllerHotplugFix = tgHotplugFix.Checked,
                ControllerSwapAbxy = tgSwapAbxy.Checked,
                KeyboardBindings = new Dictionary<string, string>(kbBindings, StringComparer.OrdinalIgnoreCase),
                GamepadBindings = new Dictionary<string, string>(gpBindings, StringComparer.OrdinalIgnoreCase),
            };
            double drawDist = Math.Round((slDrawDist.Value / 10.0) * 2.0) / 2.0;
            eg = new EnhancedGraphicsData
            {
                LodMode = LodModes[Math.Max(0, Math.Min(LodModes.Length - 1, cbLod.SelectedIndex))],
                DrawDistanceScale = drawDist,
                FogMode = FogModes[Math.Max(0, Math.Min(FogModes.Length - 1, cbFog.SelectedIndex))],
                AnisotropicFiltering = AfLevels[Math.Max(0, Math.Min(AfLevels.Length - 1, cbAf.SelectedIndex))],
                MsaaSamples = MsaaLevels[Math.Max(0, Math.Min(MsaaLevels.Length - 1, cbMsaa.SelectedIndex))],
                TextureLodBias = SharpnessLevels[Math.Max(0, Math.Min(SharpnessLevels.Length - 1, cbSharpness.SelectedIndex))],
                FovOverride = slFov.Value <= 74 ? 0 : slFov.Value,
                BlurQuality = BlurLevels[Math.Max(0, Math.Min(BlurLevels.Length - 1, cbBlur.SelectedIndex))],
                ShadowResolution = ShadowResLevels[Math.Max(0, Math.Min(ShadowResLevels.Length - 1, cbShadowRes.SelectedIndex))],
                AlphaToCoverage = tgAlphaToCov.Checked,
                TrilinearFiltering = tgTrilinear.Checked,
                PillarboxVideos = tgPillarboxVideos.Checked,
                NoBloom = tgNoBloom.Checked,
                NoMotionBlur = tgNoMotionBlur.Checked,
                ShowFramerate = tgFramerate.Checked,
            };
        }

        void ScheduleSave()
        {
            if (loading || pcCdPatchBusy) return;
            saveDebounce.Stop();
            saveDebounce.Start();
        }

        void SaveImmediate()
        {
            if (loading || pcCdPatchBusy || !AutomaticChecks) return;
            DisplaySettingsData s; ModernizationFixesData f; ControlSettingsData c; EnhancedGraphicsData eg; GameplayData g;
            Collect(out s, out f, out c, out eg, out g);
            try
            {
                bool valid; int total; List<string> names;
                LauncherCore.SaveAll(s, f, c, eg, g, tbGameDir.Text.Trim(), tbExtraArgs.Text.Trim(), false, out valid, out total, out names);
                UpdateStatusBars(valid, total, names);
                statusLabel.Text = valid ? "Saved. Ready to Play" : "Saved. Game Folder Required";
            }
            catch (UnauthorizedAccessException)
            {
                statusLabel.Text = "Could not save settings: folder is read-only or requires administrator permission.";
            }
            catch (IOException ex)
            {
                statusLabel.Text = "Could not save settings: " + ex.Message;
            }
        }

        void InstallFromGog()
        {
            var installer = GogInstaller.Find();
            if (installer != null)
            {
                var answer = MessageDialog.Choose(this, "Install Psychonauts",
                    "Found your GOG installer:\n" + installer + "\n\nThe game goes in " + GogInstaller.InstallDir + ". Windows may ask for permission.",
                    Severity.Info, "Install", "Choose Another...");
                if (answer == DialogResult.Cancel) return;
                if (answer == DialogResult.No) installer = null;
            }
            if (installer == null)
            {
                using (var dialog = new OpenFileDialog
                {
                    Title = "Choose the GOG Installer",
                    Filter = "GOG installer (setup_psychonauts*.exe)|setup_psychonauts*.exe",
                })
                {
                    if (dialog.ShowDialog(this) != DialogResult.OK) return;
                    installer = dialog.FileName;
                }
                if (!GogInstaller.IsInstaller(installer))
                {
                    MessageDialog.Show(this, "Install Psychonauts", "That isn't a GOG installer for Psychonauts. Its name starts with setup_psychonauts.", Severity.Error);
                    return;
                }
            }
            btnGogInstall.Enabled = false;
            statusLabel.Text = "Installing Psychonauts...";
            Task.Factory.StartNew(() => GogInstaller.Install(installer)).ContinueWith(t => OnUi(() =>
            {
                btnGogInstall.Enabled = true;
                statusLabel.Text = "";
                if (t.IsFaulted)
                    MessageDialog.Show(this, "Install Psychonauts", t.Exception.InnerException.Message, Severity.Error);
                else if (t.Result != null)
                    tbGameDir.Text = t.Result;
                SaveImmediate(); // also shows whether the game is ready
            }));
        }

        void ApplyPcCdPatch()
        {
            if (pcCdPatchBusy) return;
            if (GameRunning())
            {
                MessageDialog.Show(this, "PC CD Update", "Close Psychonauts before updating the PC CD installation.", Severity.Warning);
                return;
            }
            string game = tbGameDir.Text.Trim();
            if (!PcCdPatch.IsUnpatched(game))
            {
                MessageDialog.Show(this, "PC CD Update", "Choose a verified unpatched 2005 PC CD installation first.", Severity.Warning);
                return;
            }
            string installer;
            using (var dialog = new OpenFileDialog {
                Title = "Choose the Official Psychonauts 1.04 Patch",
                Filter = "Windows patch (*.exe)|*.exe",
                CheckFileExists = true
            })
            {
                if (dialog.ShowDialog(this) != DialogResult.OK) return;
                installer = dialog.FileName;
            }
            if (!MessageDialog.Ask(this, "Apply PC CD Update",
                "Brain Tumbler will verify your patch and back up the original files in a protected Windows folder. Windows may ask for administrator permission. In the patch wizard, select this folder:\n\n" + game,
                Severity.Warning, "Continue")) return;
            // Flush pending settings before the backup, then prevent writes until
            // the elevated worker has finished.
            if (saveDebounce.Enabled)
            {
                saveDebounce.Stop();
                SaveImmediate();
            }
            pcCdPatchBusy = true;
            Enabled = false;
            statusLabel.Text = "Preparing PC CD update...";
            Task.Factory.StartNew(() => PcCdPatch.RunElevated(game, installer)).ContinueWith(t => OnUi(() =>
            {
                pcCdPatchBusy = false;
                Enabled = true;
                statusLabel.Text = "";
                if (t.IsFaulted)
                    MessageDialog.Show(this, "PC CD Update", t.Exception.GetBaseException().Message, Severity.Error);
                else if (t.Result != null)
                    MessageDialog.Show(this, "PC CD Update", "Version 1.04 was detected. The original files are backed up here:\n\n" + t.Result, Severity.Success);
                else
                    MessageDialog.Show(this, "PC CD Update", "The update did not complete. Check the update message for details.", Severity.Warning);
                var names = LauncherCore.ListProfileNames(game);
                UpdateStatusBars(LauncherCore.IsValidGameDir(game), names.Count, names);
            }));
        }

        void UpdateStatusBars(bool validGame, int profiles, List<string> names)
        {
            var gameDir = tbGameDir.Text.Trim();
            if (pcCdPatchRow != null)
                ShowRow(pcCdPatchRow, validGame && PcCdPatch.IsUnpatched(gameDir));
            if (validGame)
            {
                gameStatusBar.Severity = Severity.Success;
                gameStatusBar.Text = "Psychonauts detected: " + gameDir;
            }
            else
            {
                gameStatusBar.Severity = Severity.Warning;
                gameStatusBar.Text = gogInstallerFound
                    ? "Psychonauts isn't installed yet. Install it from your GOG installer below."
                    : "Psychonauts.exe wasn't found. Choose your game folder below.";
            }
            btnPlay.Enabled = validGame;
            const string ready = "Ready to Play", required = "Game Folder Required";
            if (statusLabel.Text == "" || statusLabel.Text.EndsWith(ready) || statusLabel.Text.EndsWith(required))
                statusLabel.Text = validGame ? ready : required;
            homePanel.SetStatus(
                validGame ? "Ready to play" : "Choose your game copy",
                validGame ? ("Psychonauts ready at " + gameDir) : gogInstallerFound
                    ? "Found your GOG installer. Click Choose Game to install it."
                    : "Select your Psychonauts folder under Choose Game.",
                validGame
            );

            if (profiles > 0)
            {
                profilesBar.Severity = Severity.Success;
                profilesBar.Text = profiles + " profile" + (profiles == 1 ? "" : "s") + " synced: " + string.Join(", ", names);
            }
            else
            {
                profilesBar.Severity = Severity.Info;
                profilesBar.Text = "No save profiles found yet. Create one in-game and it syncs by itself.";
            }
        }

        void SyncProfiles(bool showStatus)
        {
            DisplaySettingsData s; ModernizationFixesData f; ControlSettingsData c; EnhancedGraphicsData eg; GameplayData g;
            Collect(out s, out f, out c, out eg, out g);
            int total;
            LauncherCore.ApplyProfileFixes(c, f.FixControllerSpin, tbGameDir.Text.Trim(), out total);
            UpdateStatusBars(LauncherCore.IsValidGameDir(tbGameDir.Text.Trim()), total, LauncherCore.ListProfileNames(tbGameDir.Text.Trim()));
            if (showStatus)
                statusLabel.Text = total > 0 ? "Synced " + total + " profile(s)." : "No save profiles found yet.";
        }

        void ApplyRecommendedDefaults()
        {
            loading = true;
            ShowResolution(Screen.FromControl(this).Bounds.Size);
            tgFullscreen.Checked = true;
            tgVSync.Checked = false;
            cbFrameLimit.SelectedIndex = 0;
            tgShadows.Checked = true;
            tgFsaa.Checked = true;
            tgFsfx.Checked = true;
            tgShading.Checked = true;
            slGamma.Value = 100;
            lblGamma.Text = "1.00";
            ShowEnhancedGraphics(EnhancedGraphicsData.Recommended());
            cbCamHoriz.SelectedIndex = 0;
            cbCamVert.SelectedIndex = 0;
            cbFpVert.SelectedIndex = 0;
            tgAutoCenter.Checked = false;
            tgAutoLevel.Checked = false;
            tgRumble.Checked = true;
            tgSpinFix.Checked = true;
            cbControllerPrompts.SelectedIndex = 0;
            tgHotplugFix.Checked = true;
            tgSwapAbxy.Checked = false;
            slMouseSens.Value = 50;
            lblMouseSens.Text = "0.50";
            slDeadzone.Value = 15;
            lblDeadzone.Text = "0.15";
            foreach (var kv in LauncherCore.ModernKbPreset) kbBindings[kv.Key] = kv.Value;
            foreach (var kv in LauncherCore.ModernGpPreset) gpBindings[kv.Key] = kv.Value;
            SyncComboList(kbBindings, kbCombos, LauncherCore.KeyboardOptions);
            SyncComboList(gpBindings, gpCombos, LauncherCore.GamepadOptions);
            SetOriginalGameplay();
            foreach (var fix in BugFixes) fix.Checked = true;
            tgHighDpi.Checked = true;
            tgCompatMode.Checked = false;
            tgLimitCpu.Checked = false;
            tbExtraArgs.Text = "";
            loading = false;
            SaveImmediate();
            statusLabel.Text = "Reset all settings to recommended.";
        }

        void ApplyGameDefaults()
        {
            loading = true;
            ShowResolution(new Size(1920, 1080));
            tgFullscreen.Checked = true;
            tgVSync.Checked = false;
            cbFrameLimit.SelectedIndex = 0;
            tgShadows.Checked = true;
            tgFsaa.Checked = true;
            tgFsfx.Checked = true;
            tgShading.Checked = true;
            slGamma.Value = 100;
            lblGamma.Text = "1.00";
            ShowEnhancedGraphics(new EnhancedGraphicsData());
            cbCamHoriz.SelectedIndex = 1;
            cbCamVert.SelectedIndex = 1;
            cbFpVert.SelectedIndex = 0;
            tgAutoCenter.Checked = true;
            tgAutoLevel.Checked = true;
            tgRumble.Checked = true;
            tgSpinFix.Checked = false;
            cbControllerPrompts.SelectedIndex = Array.IndexOf(PromptModes, "original");
            tgHotplugFix.Checked = false;
            tgSwapAbxy.Checked = false;
            slMouseSens.Value = 50;
            lblMouseSens.Text = "0.50";
            slDeadzone.Value = 15;
            lblDeadzone.Text = "0.15";
            foreach (var kv in LauncherCore.ClassicKbPreset) kbBindings[kv.Key] = kv.Value;
            foreach (var kv in LauncherCore.ClassicGpPreset) gpBindings[kv.Key] = kv.Value;
            SyncComboList(kbBindings, kbCombos, LauncherCore.KeyboardOptions);
            SyncComboList(gpBindings, gpCombos, LauncherCore.GamepadOptions);
            SetOriginalGameplay();
            tgHighDpi.Checked = false;
            tgCompatMode.Checked = false;
            tgLimitCpu.Checked = false;
            tbExtraArgs.Text = "";
            loading = false;
            SaveImmediate();
            statusLabel.Text = "Reset all settings to game defaults.";
        }

        void SetOriginalGameplay()
        {
            tgStandardBrain.Checked = false;
            tgHostileAnimals.Checked = false;
            tgProtectAnimals.Checked = false;
            tgGrantHolidayDinner.Checked = false;
            tgEnemiesAttack.Checked = true;
            tgOneHitKo.Checked = false;
            tgMeatCircus.Checked = false;
            tgNarrativeCombat.Checked = false;
            cbDamageTaken.SelectedIndex = Array.IndexOf(GameplayData.DamageTakenChoices, 100);
            cbEnemyHealth.SelectedIndex = Array.IndexOf(GameplayData.EnemyHealthChoices, 100);
            cbEnemySpeed.SelectedIndex = Array.IndexOf(GameplayData.EnemySpeedChoices, 100);
            cbGravity.SelectedIndex = Array.IndexOf(GameplayData.GravityChoices, 100);
            cbPlayerSpeed.SelectedIndex = Array.IndexOf(GameplayData.PlayerSpeedChoices, 100);
            cbPlayerSize.SelectedIndex = Array.IndexOf(GameplayData.PlayerSizeChoices, 100);
            tgDisableCameraShake.Checked = false;
            cbCameraShake.SelectedIndex = Array.IndexOf(GameplayData.CameraShakeChoices, 100);
            tgRegenHealth.Checked = false;
            tgUnlimitedLives.Checked = false;
            tgUnlimitedAmmo.Checked = false;
            tgUnlockPowers.Checked = false;
            tgUnlockItems.Checked = false;
            tgRazLines.Checked = false;
            tgBoydItems.Checked = false;
            tgFredProps.Checked = false;
            tgCleaverFire.Checked = false;
            tgStartCamera.Checked = false;
        }

        void ResetGraphics(EnhancedGraphicsData eg)
        {
            loading = true;
            eg.ShowFramerate = tgFramerate.Checked;
            ShowEnhancedGraphics(eg);
            loading = false;
            SaveImmediate();
            statusLabel.Text = "Enhanced Graphics reset.";
        }

        void ShowEnhancedGraphics(EnhancedGraphicsData eg)
        {
            cbLod.SelectedIndex = Math.Max(0, Array.IndexOf(LodModes, eg.LodMode));
            slDrawDist.Value = (int)Math.Round(eg.DrawDistanceScale * 10);
            lblDrawDist.Text = eg.DrawDistanceScale.ToString("0.0", CultureInfo.InvariantCulture) + "x";
            cbFog.SelectedIndex = Math.Max(0, Array.IndexOf(FogModes, eg.FogMode));
            cbAf.SelectedIndex = Math.Max(0, Array.IndexOf(AfLevels, eg.AnisotropicFiltering));
            cbMsaa.SelectedIndex = Math.Max(0, Array.IndexOf(MsaaLevels, eg.MsaaSamples));
            cbSharpness.SelectedIndex = Math.Max(0, Array.FindIndex(SharpnessLevels, v => Math.Abs(v - eg.TextureLodBias) < 0.1));
            slFov.Value = eg.FovOverride >= 75 ? Math.Min(120, eg.FovOverride) : 74;
            lblFov.Text = slFov.Value <= 74 ? "Default" : slFov.Value + " deg";
            cbBlur.SelectedIndex = Math.Max(0, Array.IndexOf(BlurLevels, eg.BlurQuality));
            cbShadowRes.SelectedIndex = Math.Max(0, Array.IndexOf(ShadowResLevels, eg.ShadowResolution));
            tgAlphaToCov.Checked = eg.AlphaToCoverage;
            tgTrilinear.Checked = eg.TrilinearFiltering;
            tgPillarboxVideos.Checked = eg.PillarboxVideos;
            tgNoBloom.Checked = eg.NoBloom;
            tgNoMotionBlur.Checked = eg.NoMotionBlur;
            tgFramerate.Checked = eg.ShowFramerate;
        }

        void SetHomeVisible(bool showHome)
        {
            homePanel.Visible = showHome;
            hero.Visible = !showHome;
            nav.Visible = !showHome;
            content.Visible = !showHome;
            bottom.Visible = !showHome;
            if (showHome) { homePanel.BringToFront(); RefreshOnlinePlayers(); }
        }

        // Updates the player count on the front page's Join a Game row, at most every 5 seconds
        void RefreshOnlinePlayers()
        {
            if (!AutomaticChecks || !IsHandleCreated || !homePanel.Visible || onlineChecking) return;
            if (onlineChecked.IsRunning && onlineChecked.ElapsedMilliseconds < 5000) return;
            onlineChecking = true;
            onlineChecked.Restart();
            Task.Factory.StartNew(() => OnlinePlayers.Count(OnlinePlayers.FindServer())).ContinueWith(t =>
            {
                var players = t.IsFaulted ? null : t.Result;
                OnUi(() =>
                {
                    onlineChecking = false;
                    homePanel.SetOnlinePlayers(players);
                    onlineTimer.Interval = OnlinePlayers.RefreshSeconds(players) * 1000;
                });
            });
        }

        public void SaveHomeSnapshot(string filePath)
        {
            SetHomeVisible(true);
            var wait = System.Diagnostics.Stopwatch.StartNew();
            while (onlineChecking && wait.ElapsedMilliseconds < 10000) { Application.DoEvents(); System.Threading.Thread.Sleep(50); }
            PerformLayout();
            homePanel.PerformLayout();
            Application.DoEvents();
            using (var bmp = new Bitmap(ClientSize.Width, ClientSize.Height))
            {
                DrawToBitmap(bmp, new Rectangle(0, 0, bmp.Width, bmp.Height));
                bmp.Save(filePath, System.Drawing.Imaging.ImageFormat.Png);
            }
        }

        void LaunchFromHome(bool multiplayerMode, bool host = false, bool join = false)
        {
            if (!LauncherCore.IsValidGameDir(tbGameDir.Text.Trim()))
            {
                SetHomeVisible(false);
                ShowPage(6); // Launch, where the game folder is
                return;
            }
            StartGame(multiplayerMode, () => multiplayerMode ? PlayMultiplayer(host, join) : LaunchGame());
        }

        // Shows on the front page that the game is starting. `start` returns false if it already said why it can't.
        void ReleaseGameStartLock()
        {
            PcCdPatch.ReleaseOperation(gameStartLock);
            gameStartLock = null;
        }

        void StartGame(bool multiplayerMode, Func<bool> start)
        {
            if (gameWatch.Enabled) return;
            if (pcCdPatchBusy)
            {
                MessageDialog.Show(this, "PC CD Update", "Wait for the PC CD update to finish before launching.", Severity.Info);
                return;
            }
            if (changingCutLevels)
            {
                MessageDialog.Show(this, "Cut Content", "Wait for the level files to finish updating.", Severity.Info);
                return;
            }
            gameStartLock = PcCdPatch.TryAcquireOperation();
            if (gameStartLock == null)
            {
                MessageDialog.Show(this, "PC CD Update", "Another launcher is starting the game or updating the PC CD installation. Please wait.", Severity.Info);
                return;
            }
            gamePlaying = gameSeen = false;
            gameMultiplayer = multiplayerMode;
            gameStarted = gameLastSeen = DateTime.UtcNow;
            if (!GameRunning())
            {
                homePanel.SetGameState(multiplayerMode, "Starting...", multiplayerMode ? "Opening the brain..." : "Starting Psychonauts...", true);
                try
                {
                    if (!start())
                    {
                        ReleaseGameStartLock();
                        homePanel.ClearGameState();
                        return;
                    }
                }
                catch
                {
                    ReleaseGameStartLock();
                    throw;
                }
            }
            WatchGame();
            gameWatch.Start();
        }

        static bool GameRunning()
        {
            bool window;
            return GameRunning(out window);
        }

        static bool GameRunning(out bool window)
        {
            window = false;
            var games = Process.GetProcessesByName("Psychonauts");
            foreach (var game in games)
            {
                try { window |= game.MainWindowHandle != IntPtr.Zero; }
                catch (InvalidOperationException) { } // it just closed
                game.Dispose();
            }
            return games.Length > 0;
        }

        // Keeps the big buttons locked from the moment one is pressed until the game closes or fails to start
        void WatchGame()
        {
            bool window;
            var now = DateTime.UtcNow;
            if (GameRunning(out window))
            {
                ReleaseGameStartLock();
                gameSeen = true;
                gameLastSeen = now;
                if (window && (now - gameStarted).TotalSeconds > 20) ForgetCutLevel(false);
                if (!gamePlaying && (window || (now - gameStarted).TotalSeconds > 20))
                {
                    gamePlaying = true;
                    homePanel.SetGameState(gameMultiplayer, "Running", "Psychonauts is running", false);
                }
                return;
            }
            // Steam can close the game and start it again, so wait a little before giving up
            double wait = gamePlaying ? 2 : gameSeen ? 8 : gameMultiplayer ? 60 : 20;
            if ((now - gameLastSeen).TotalSeconds < wait) return;
            gameWatch.Stop();
            ReleaseGameStartLock();
            ForgetCutLevel();
            homePanel.ClearGameState();
            if (!gamePlaying)
                MessageDialog.Show(this, ProductInfo.Name, gameSeen
                    ? "Psychonauts closed before it opened a window. Try again, or try other settings."
                    : "Psychonauts didn't start. Check the game folder under Choose Game, then try again.", Severity.Warning);
        }

        // Starts single player, in a leftover level if there's one
        bool LaunchGame(string cutLevel = "")
        {
            try
            {
                DisplaySettingsData s; ModernizationFixesData f; ControlSettingsData c; EnhancedGraphicsData eg; GameplayData g;
                Collect(out s, out f, out c, out eg, out g);
                LauncherCore.LaunchGame(s, f, c, eg, g, tbGameDir.Text.Trim(), tbExtraArgs.Text.Trim(), cutLevel);
                statusLabel.Text = "Psychonauts launched.";
                return true;
            }
            catch (Exception ex)
            {
                MessageDialog.Show(this, ProductInfo.Name, ex.Message, Severity.Error);
                return false;
            }
        }

        // Multiplayer applies the settings the launcher saved, so save them before starting it
        bool PlayMultiplayer(bool host = false, bool join = false)
        {
            saveDebounce.Stop();
            SaveImmediate();
            try
            {
                var exe = Multiplayer.FindExe();
                if (exe == null)
                    throw new InvalidOperationException("The multiplayer files are missing. Install " + ProductInfo.Name + " again to put them back.");
                DisplaySettingsData d; ModernizationFixesData f; ControlSettingsData c; EnhancedGraphicsData eg; GameplayData g;
                Collect(out d, out f, out c, out eg, out g);
                string shared = host ? null : ("shared_brain," + (join ? "start_join," : "") + g.TweakList(f)).TrimEnd(',');
                if ((!host || d.FrameLimit != 0) &&
                    !LauncherCore.SyncD3D9Proxy(tbGameDir.Text.Trim(), eg, !c.AutoLevelCameraPitch, shared ?? g.TweakList(f),
                        !host || d.FrameLimit != 0, d.FrameLimit))
                    throw new InvalidOperationException("Could not install the graphics library. Close the game and try again.");
                Multiplayer.Launch(exe, tbGameDir.Text.Trim(), host ? Hosting.FilePath : null, hostingPassword, shared);
                statusLabel.Text = host ? "Opening your room..." : "Opening the brain...";
                return true;
            }
            catch (Exception ex)
            {
                MessageDialog.Show(this, ProductInfo.Name, ex.Message, Severity.Error);
                return false;
            }
        }

        void OnUi(Action action)
        {
            try
            {
                if (IsDisposed || !IsHandleCreated) return;
                BeginInvoke(new Action(() => { if (!IsDisposed) action(); }));
            }
            catch (ObjectDisposedException) { }
            catch (InvalidOperationException) { }
        }

        void SetTestVersions(bool on)
        {
            if (updating) return;
            try { LauncherCore.TestVersions = on; }
            catch (Exception ex)
            {
                MessageDialog.Show(this, ProductInfo.Name, "Your choice couldn't be saved. " + ex.Message, Severity.Error);
                return;
            }
            pendingUpdate = null;
            ShowRow(updateBar, false);
            homePanel.HideUpdate();
            CheckUpdatesAsync(true);
        }

        void CheckUpdatesAsync(bool manual)
        {
            if (updating) return;
            bool tests = LauncherCore.TestVersions;
            if (manual) statusLabel.Text = "Checking for updates...";
            Task.Factory.StartNew(() => LauncherCore.CheckForUpdate(tests)).ContinueWith(t =>
            {
                try
                {
                    if (IsDisposed || !IsHandleCreated) return;
                    BeginInvoke(new Action(() =>
                    {
                        // An answer from before Get Test Versions was switched, or before an update started, is out of date
                        if (updating || tests != LauncherCore.TestVersions) return;
                        if (t.IsFaulted)
                        {
                            if (manual) statusLabel.Text = "Update check failed.";
                            return;
                        }
                        var upd = t.Result;
                        if (upd != null)
                        {
                            pendingUpdate = upd;
                            ShowUpdate(ProductInfo.Name + " " + upd.Label + " is available.", upd.CanSelfInstall ? "Update Now" : "View Release", true);
                            ShowRow(updateBar, true);
                            if (manual)
                            {
                                var ans = MessageDialog.Choose(this, ProductInfo.Name,
                                    ProductInfo.Name + " " + upd.Label + " is available. You have v" + ProductInfo.Version + ".",
                                    Severity.Info, upd.CanSelfInstall ? "Install Update" : "Open Releases", upd.CanSelfInstall ? "View Release" : null);
                                if (ans == DialogResult.OK)
                                    InstallUpdate();
                                else if (ans == DialogResult.No)
                                    OpenReleasePage();
                            }
                        }
                        else
                        {
                            pendingUpdate = null;
                            ShowRow(updateBar, false);
                            homePanel.HideUpdate();
                        }
                        if (upd == null && manual)
                        {
                            statusLabel.Text = "You are up to date (v" + ProductInfo.Version + ").";
                            MessageDialog.Show(this, ProductInfo.Name, ProductInfo.Name + " " + ProductInfo.Version + " is up to date.", Severity.Success);
                        }
                    }));
                }
                catch (ObjectDisposedException) { }
                catch (InvalidOperationException) { }
            });
        }

        // The same notice on the front page and the Launch page
        void ShowUpdate(string message, string button, bool enabled)
        {
            updateBar.Text = message;
            btnInstallUpdate.Text = button;
            btnInstallUpdate.Enabled = enabled;
            updateBar.Invalidate();
            btnInstallUpdate.Invalidate();
            homePanel.SetUpdate(message, button, enabled, pendingUpdate.CanSelfInstall);
        }

        void OpenReleasePage()
        {
            var url = pendingUpdate != null && !string.IsNullOrEmpty(pendingUpdate.HtmlUrl) ? pendingUpdate.HtmlUrl : ProductInfo.RepoUrl + "/releases";
            try { using (Process.Start(new ProcessStartInfo(url) { UseShellExecute = true })) { } }
            catch (Exception) { }
        }

        void InstallUpdate()
        {
            if (pendingUpdate == null || updating) return;
            if (!pendingUpdate.CanSelfInstall)
            {
                OpenReleasePage();
                return;
            }
            // Setup can't replace files that multiplayer is using
            if (Process.GetProcessesByName("BrainTumblerMultiplayer").Length > 0 || Process.GetProcessesByName("Psychonauts").Length > 0)
            {
                MessageDialog.Show(this, ProductInfo.Name, "Close Psychonauts first, then update.", Severity.Info);
                return;
            }
            updating = true;
            ShowUpdate("Downloading " + ProductInfo.Name + " " + pendingUpdate.Tag + ". It restarts when it's done.", "Downloading...", false);
            statusLabel.Text = "Downloading " + pendingUpdate.Tag + " installer...";
            var upd = pendingUpdate;
            Task.Factory.StartNew(() => LauncherCore.DownloadAndRunUpdate(upd)).ContinueWith(t =>
            {
                try
                {
                    if (IsDisposed || !IsHandleCreated) return;
                    BeginInvoke(new Action(() =>
                    {
                        if (t.IsFaulted)
                        {
                            updating = false;
                            ShowUpdate(ProductInfo.Name + " " + upd.Tag + " wasn't installed.", "Retry", true);
                            var msg = t.Exception != null && t.Exception.InnerException != null ? t.Exception.InnerException.Message : "Update failed.";
                            statusLabel.Text = msg;
                            MessageDialog.Show(this, ProductInfo.Name, msg, Severity.Error);
                            return;
                        }
                        Close();
                    }));
                }
                catch (ObjectDisposedException) { }
                catch (InvalidOperationException) { }
            });
        }

        public void SaveSnapshots(string folder)
        {
            Directory.CreateDirectory(folder);
            var mode = Theme.Dark ? "dark" : "light";
            for (int i = 0; i < pages.Count; i++)
            {
                ShowPage(i);
                for (int n = 0; n < 6; n++) { Application.DoEvents(); System.Threading.Thread.Sleep(50); }
                SaveSnapshot(Path.Combine(folder, "launcher-" + pageNames[i] + "-" + mode + ".png"));
            }
            // With levels, which add rows
            ShowPage(CutContentPageIndex);
            WaitForCutLevels();
            ShowCutLevels(SampleCutLevels);
            Application.DoEvents();
            SaveSnapshot(Path.Combine(folder, "launcher-cut-content-levels-" + mode + ".png"));
            ShowCutLevels(new List<CutLevel>());
        }

        void SaveSnapshot(string filePath)
        {
            using (var bmp = new Bitmap(Width, Height))
            {
                DrawToBitmap(bmp, new Rectangle(Point.Empty, Size));
                bmp.Save(filePath, System.Drawing.Imaging.ImageFormat.Png);
            }
        }

        protected override void OnFormClosing(FormClosingEventArgs e)
        {
            if (pcCdPatchBusy && e.CloseReason == CloseReason.UserClosing)
            {
                e.Cancel = true;
                statusLabel.Text = "Wait for the PC CD update to finish.";
                return;
            }
            base.OnFormClosing(e);
        }

        protected override void OnFormClosed(FormClosedEventArgs e)
        {
            if (saveDebounce.Enabled)
            {
                saveDebounce.Stop();
                SaveImmediate();
            }
            if (hostingSave.Enabled) SaveHosting();
            ForgetCutLevel();
            Theme.Changed -= OnThemeChanged;
            saveDebounce.Dispose();
            onlineTimer.Dispose();
            ReleaseGameStartLock();
            gameWatch.Dispose();
            hostingSave.Dispose();
            base.OnFormClosed(e);
        }
    }
}
