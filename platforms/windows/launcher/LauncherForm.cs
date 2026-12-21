using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace PsyCoopDX
{
    class LauncherForm : Form
    {
        [System.Runtime.InteropServices.DllImport("user32.dll")]
        static extern IntPtr SendMessage(IntPtr hWnd, int msg, IntPtr wParam, IntPtr lParam);
        const int WM_SETREDRAW = 0x000B;

        public static bool AutomaticChecks = true;
        const int W = 1000, H = 740, NavW = 220, M = 20, CardW = 716;

        readonly Surface nav = new Surface();
        readonly Surface content = new Surface();
        readonly Surface bottom = new Surface();
        readonly List<NavItem> navItems = new List<NavItem>();
        readonly List<Surface> pages = new List<Surface>();
        readonly List<string> pageNames = new List<string>();
        readonly DoubleBufferedPanel hero = new DoubleBufferedPanel();
        InkLabel sidebarGameStatus;
        readonly InkLabel statusLabel = Theme.Label("", Theme.Body, Ink.Secondary);

        // Profile & Game page
        InfoBar updateBar, gameStatusBar;
        FluentButton btnInstallUpdate;
        TextField tbGameDir, tbPlayerName, tbCharSearch;
        CharacterEntry selectedCharacter = PsyCoopData.Characters[0];
        readonly List<CharacterCard> charCards = new List<CharacterCard>();
        readonly Dictionary<string, Image> portraitImages = new Dictionary<string, Image>(StringComparer.OrdinalIgnoreCase);
        readonly ToolTip charTooltips = new ToolTip();
        DoubleBufferedPanel charGridPanel;
        Timer portraitLayoutTimer;

        const int OnlineRefreshSeconds = 5;
        Timer onlineTimer;
        int onlineTicks, onlineQuerySeq, onlineAnsweredSeq, onlineMisses;
        bool onlinePolling, onlineReachable;
        string onlineSpec = "";
        InkLabel lblCharMatchCount, lblCharEmpty, lblPortraitSize;
        FluentSlider slPortraitSize;
        FluentButton btnClearCharSearch;
        ProfileSummaryBar hostProfileBar, joinProfileBar;
        ToggleSwitch tgShowRadar, tgCompactHud;
        string lastExtractedGameDir = "";

        // Host page
        FluentCombo cbMode, cbWorldCategory, cbWorld, cbHostTransport, cbSaveSlot, cbSeekerCategory, cbSeekerMap;
        InfoBar modeSummaryBar;
        TextField tbPort, tbInviteCode, tbRelayHost, tbRoomCode, tbServerName, tbHostPassword;
        InkLabel lblPort;
        Surface netCard;
        Surface hostPage, joinPage;
        bool dpiScaled;
        Surface relayCard, hostAdvancedToggleRow, hostCustomServerCard, advancedCoopCard, partyRulesCard;
        readonly List<Control> hostCommonRules = new List<Control>();
        Control partyRulesHeading;
        Surface joinAdvancedCard, onlineListCard, lanListCard;
        readonly List<Control> onlineJoinControls = new List<Control>();
        readonly List<Control> localJoinControls = new List<Control>();
        NavItem onlineJoinTab, localJoinTab;
        bool joinLocal;
        InkLabel joinTargetLabel;
        InkLabel pageTitle;
        InkLabel seekerCategoryCaption, seekerMapCaption;
        ToggleSwitch tgRelayOnly, tgPublicListing, tgDedicatedHost, tgDedicatedServer, tgShowHostAdvanced, tgShowJoinAdvanced, tgSkipIntro, tgKeepCutscenes, tgShowAdvancedCoop;
        ToggleSwitch tgUnlockPowers, tgUnlockItems, tgFreeRoam, tgShowStoryIntro, tgHubPortal;
        ToggleSwitch tgCoopRevive, tgSharedHealing, tgPlayerCollision, tgFriendlyFire, tgOneHitKo;
        ToggleSwitch tgEnemiesAttack, tgAttackPassive, tgPeacefulAggressive, tgCaughtJoinSeekers;
        FluentSlider slEnemyDmg, slEnemyHp, slEnemySpd, slGravity, slPlayerSpd, slPlayerScale;
        FluentSlider slHideTime, slRoundTime, slInitSeekers, slTagShield, slScoreGoal;
        InkLabel lblEnemyDmg, lblEnemyHp, lblEnemySpd, lblGravity, lblPlayerSpd, lblPlayerScale;
        InkLabel lblHideTime, lblRoundTime, lblInitSeekers, lblTagShield, lblScoreGoal;

        // Join LAN / Invite page
        TextField tbJoinTarget, tbJoinPassword;
        ListBox lanList;
        List<LobbyEntry> lanLobbies = new List<LobbyEntry>();
        InfoBar lanStatusBar;

        // Online Server Browser page
        TextField tbBrowserRelay, tbOnlineSearch;
        InfoBar relayStatusBar;
        InkLabel lHostRelayNote, lJoinRelayNote;
        ListBox onlineList;
        List<LobbyEntry> onlineLobbies = new List<LobbyEntry>();
        List<LobbyEntry> filteredOnlineLobbies = new List<LobbyEntry>();
        List<string> shownRoomCodes = new List<string>();
        FluentButton btnHostLocalRelay, btnBrowserLocalRelay;
        Process localRelayProcess;
        string discoveredDirectory = PsyCoopCore.CommunityDirectoryFallback;
        string startedLocalRelayAddr = "";
        PsyCoopCore.LanLobbyWatcher lanWatcher;

        ReleaseUpdateInfo pendingUpdate;
        int currentPage;
        readonly string initialJoin;
        readonly string overrideGameDir;
        DiscordJoin.Listener discordJoin;

        public LauncherForm(string joinInvite = null, string overrideGameDir = null)
        {
            initialJoin = joinInvite ?? "";
            this.overrideGameDir = overrideGameDir ?? "";

            Text = ProductInfo.Name;
            try { Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath); } catch (Exception) { }
            FormBorderStyle = FormBorderStyle.Sizable;
            MinimumSize = new Size(860, 620);
            StartPosition = FormStartPosition.CenterScreen;
            BackColor = Theme.Window;
            ForeColor = Theme.Text;
            Font = Theme.Body;
            AutoScaleMode = AutoScaleMode.None;
            ClientSize = new Size(W, H);
            DoubleBuffered = true;

            BuildLayout();
            LoadInitialState();
            if (AutomaticChecks) Activated += (o, e) => RefreshSaveSlots();
            ShowPage(0);
            Theme.ScaleToDpi(this);
            dpiScaled = true;
            ReflowHostPage();
            ReflowJoinPage();
            Theme.Changed += OnThemeChanged;
            Shown += (o, e) => StartPortraitExtractionAsync(tbGameDir.Text.Trim());
            if (AutomaticChecks)
                Shown += (o, e) => StartDiscordJoin();
            if (AutomaticChecks)
                Shown += async (o, e) => {
                    StartLanWatcher();
                    onlineTimer = new Timer { Interval = OnlineRefreshSeconds * 1000 };
                    onlineTimer.Tick += (s, t) => PollOnlineLobbies();
                    onlineTimer.Start();
                    System.Threading.ThreadPool.QueueUserWorkItem(_ => PsyCoopCore.RefreshNames());
                    BeginInvoke(new Action(() => CheckUpdatesAsync(false)));
                    var spec = await Task.Run(() => PsyCoopCore.DefaultDirectory());
                    if (IsDisposed) return;
                    if (!string.IsNullOrWhiteSpace(spec))
                        discoveredDirectory = spec;
                    UpdateDirectoryNotes();
                    if (cbHostTransport.SelectedIndex < 0)
                        cbHostTransport.SelectedIndex = 0;
                    RefreshInviteCode();
                    RefreshOnlineLobbiesAsync();
                };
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
            RestyleLists();
            Invalidate(true);
        }

        void RestyleLists()
        {
            if (lanList != null) { lanList.BackColor = Theme.Card; lanList.ForeColor = Theme.Text; }
            if (onlineList != null) { onlineList.BackColor = Theme.Card; onlineList.ForeColor = Theme.Text; }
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
            menu.Items.Add(new ToolStripSeparator());
            menu.Items.Add("Check for Updates", null, (o, e) => CheckUpdatesAsync(true));
            menu.Items.Add("Open Logs Folder", null, (o, e) =>
            {
                var dir = tbGameDir.Text.Trim();
                if (Directory.Exists(dir)) WindowsFiles.OpenFolder(dir);
                else MessageDialog.Show(this, ProductInfo.Name, "Choose a valid Psychonauts folder first.", Severity.Warning);
            });
            menu.Items.Add("Remove Mod", null, (o, e) => RemoveModFromGame());
            menu.Items.Add("Open Network Log", null, (o, e) =>
            {
                var dir = tbGameDir.Text.Trim();
                var log = Path.Combine(dir, "psycoopdx.log");
                if (Directory.Exists(dir) && File.Exists(log))
                    Process.Start(new ProcessStartInfo(log) { UseShellExecute = true });
                else MessageDialog.Show(this, ProductInfo.Name, "No network log found in the selected game folder.", Severity.Info);
            });
            FluentMenu.Apply(menu, this);
            menu.Show(anchor, new Point(0, anchor.Height + Theme.S(2)));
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
            cbSaveSlot.SelectedIndex = 2;
            if (CollectBaseOptions("host").CoopSaveSlot != "slot2" || CollectBaseOptions("client").CoopSaveSlot != "")
                throw new InvalidOperationException("Save slot must only be passed to the co-op host");
            cbMode.SelectedIndex = 1;
            if (cbSaveSlot.Enabled || CollectBaseOptions("host").CoopSaveSlot != "")
                throw new InvalidOperationException("Party mode inherited a campaign save");
            cbMode.SelectedIndex = 0;
            cbSaveSlot.SelectedIndex = 0;
            int original = currentPage;
            var originalSize = Size;
            navigatingBack = true;
            try
            {
                foreach (var size in new[] { originalSize, MinimumSize })
                {
                    Size = size;
                    statusLabel.Text = "Character set to The Phantom (Masked Saboteur).";
                    PerformLayout();
                    bottom.PerformLayout();
                    if (statusLabel.Right > bottom.ClientSize.Width)
                        throw new InvalidOperationException("Status text is clipped.");
                    PerformLayout();
                    PerformLayout();
                    ShowPage(0);
                    SelectJoinTab(true);
                    if (!tbJoinPassword.Parent.Visible) throw new InvalidOperationException("Join password options are hidden on Local.");
                    if (!lanStatusBar.Visible || relayStatusBar.Visible) throw new InvalidOperationException("Local tab shows the wrong lobby browser.");
                    SelectJoinTab(false);
                    if (lanStatusBar.Visible || !relayStatusBar.Visible) throw new InvalidOperationException("Online tab shows the wrong lobby browser.");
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
            }
            finally { Size = originalSize; navigatingBack = false; statusLabel.Text = ""; }
            ShowPage(1);
            int profileIndex = hostPage.Controls.GetChildIndex(hostProfileBar);
            var previousHostSection = hostPage.Controls.Cast<Control>().Take(profileIndex).Last(c => c.Visible);
            if (hostProfileBar.Top - previousHostSection.Bottom > Theme.S(12))
                throw new InvalidOperationException("A hidden host section left a gap in the page.");
            tbRelayHost.Text = "other.example:27780";
            if (ActiveDirectoryServer() != "other.example:27780" || !tbInviteCode.Text.EndsWith("@other.example:27780", StringComparison.Ordinal))
                throw new InvalidOperationException("A custom server only applies while Advanced is open.");
            tbRelayHost.Text = "";
            if (IsCustomDirectoryActive() || tbInviteCode.Text.Contains("@"))
                throw new InvalidOperationException("Clearing the custom server did not restore the default one.");
            foreach (var list in new[] { lanList, onlineList })
            {
                var handle = list.Handle;
                try
                {
                    for (int row = 0; row < 40; row++) list.Items.Add("Test lobby " + row);
                    list.TopIndex = 38;
                    if (list.TopIndex < 1) throw new InvalidOperationException("Lobby list cannot scroll.");
                }
                finally { list.Items.Clear(); }
            }
            navigatingBack = true;
            try { ShowPage(original); }
            finally { navigatingBack = false; }
        }

        void BuildLayout()
        {
            hero.Bounds = new Rectangle(NavW + 24, 10, W - NavW - 40, 48);
            hero.Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right;
            pageTitle = Theme.Label("Join Game", Theme.Title);
            pageTitle.Location = new Point(4, 9);
            hero.Controls.Add(pageTitle);
            Controls.Add(hero);
            var menuButton = Theme.Button("Menu", false, Theme.GlyphChevronDown).Fit(90);
            menuButton.Location = new Point(hero.Width - menuButton.Width - 12, 8);
            menuButton.Anchor = AnchorStyles.Top | AnchorStyles.Right;
            menuButton.AccessibleName = "Launcher menu";
            menuButton.Click += (o, e) => ShowLauncherMenu(menuButton);
            hero.Controls.Add(menuButton);
            var updates = Theme.Button("", false, Theme.GlyphRefresh);
            updates.AccessibleName = "Check for Updates";
            updates.Bounds = new Rectangle(menuButton.Left - 46, 8, 38, 32);
            updates.Anchor = AnchorStyles.Top | AnchorStyles.Right;
            charTooltips.SetToolTip(updates, updates.AccessibleName);
            updates.Click += (o, e) => CheckUpdatesAsync(true);
            hero.Controls.Add(updates);
            var folder = Theme.Button("", false, Theme.GlyphFolder);
            folder.AccessibleName = "Open Game Folder";
            folder.Bounds = new Rectangle(updates.Left - 46, 8, 38, 32);
            folder.Anchor = AnchorStyles.Top | AnchorStyles.Right;
            charTooltips.SetToolTip(folder, folder.AccessibleName);
            folder.Click += (o, e) =>
            {
                var path = tbGameDir.Text.Trim();
                if (Directory.Exists(path)) WindowsFiles.OpenFolder(path);
                else ShowPage(2);
            };
            hero.Controls.Add(folder);


            nav.Bounds = new Rectangle(12, 64, NavW, H - 64 - 36);
            nav.Anchor = AnchorStyles.Top | AnchorStyles.Bottom | AnchorStyles.Left;
            Controls.Add(nav);
            var quickHost = Theme.Button("Quick Host", true, Theme.GlyphPlay);
            quickHost.Bounds = new Rectangle(4, nav.Height - 40, NavW - 8, 34);
            quickHost.Anchor = AnchorStyles.Bottom | AnchorStyles.Left | AnchorStyles.Right;
            quickHost.Click += (o, e) => LaunchHost();
            nav.Controls.Add(quickHost);
            var inGameMenu = Theme.Button("In-Game Menu");
            inGameMenu.Bounds = new Rectangle(4, quickHost.Top - 40, NavW - 8, 34);
            inGameMenu.Anchor = AnchorStyles.Bottom | AnchorStyles.Left | AnchorStyles.Right;
            charTooltips.SetToolTip(inGameMenu, "Start Psychonauts at its main menu, then host or join from there");
            inGameMenu.Click += (o, e) => LaunchHost("menu");
            nav.Controls.Add(inGameMenu);
            sidebarGameStatus = Theme.Label("Checking game", Theme.Caption, Ink.Secondary);
            sidebarGameStatus.Location = new Point(8, inGameMenu.Top - 24);
            sidebarGameStatus.Anchor = AnchorStyles.Bottom | AnchorStyles.Left;
            nav.Controls.Add(sidebarGameStatus);


            content.Bounds = new Rectangle(NavW + 20, 64, W - NavW - 36, H - 64 - 36);
            content.Anchor = AnchorStyles.Top | AnchorStyles.Bottom | AnchorStyles.Left | AnchorStyles.Right;
            Controls.Add(content);

            bottom.Bounds = new Rectangle(0, H - 36, W, 36);
            bottom.Dock = DockStyle.Bottom;
            bottom.Paint += (o, e) =>
            {
                using (var p = new Pen(Theme.Divider))
                    e.Graphics.DrawLine(p, 0, 0, bottom.Width, 0);
            };
            Controls.Add(bottom);

            BuildBottomBar();
            AddPage("Join Game", Theme.GlyphGlobe, "join", BuildJoinPage());
            AddPage("Host Game", Theme.GlyphPlay, "host", BuildHostPage());
            AddPage("Your Profile", Theme.GlyphPeople, "profile", BuildProfilePage());
            AddPage("Controls & Guide", Theme.GlyphBook, "guide", BuildGuidePage());
            tbBrowserRelay.Box.TextChanged += (o, e) =>
            {
                if (tbRelayHost.Text != tbBrowserRelay.Text) tbRelayHost.Text = tbBrowserRelay.Text;
            };
            tbRelayHost.Box.TextChanged += (o, e) =>
            {
                if (tbBrowserRelay.Text != tbRelayHost.Text) tbBrowserRelay.Text = tbRelayHost.Text;
                RefreshInviteCode();
            };
            RestyleLists();
        }

        void BuildBottomBar()
        {
            statusLabel.Bounds = new Rectangle(NavW + 24, 4, W - NavW - 46, 28);
            statusLabel.Anchor = AnchorStyles.Left | AnchorStyles.Top | AnchorStyles.Right;
            statusLabel.AutoSize = false;
            statusLabel.AutoEllipsis = true;
            bottom.Controls.Add(statusLabel);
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
                Bounds = new Rectangle(4, idx * 42, NavW - 8, 36),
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
            pageTitle.Text = navItems[idx].Text;
            if (idx == 0)
            {
                ReflowJoinPage();
                if (AutomaticChecks && IsHandleCreated && !joinLocal) RefreshOnlineLobbiesAsync();
            }
            else if (idx == 1)
            {
                ReflowHostPage();
            }
        }

        Surface NewPage()
        {
            return new Surface
            {
                Size = new Size(content.Width, content.Height),
                Padding = new Padding(0, 0, 12, 16),
            };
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
            var c = new Surface
            {
                IsCard = true,
                Bounds = new Rectangle(4, y, CardW, height),
                Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right,
            };
            page.Controls.Add(c);
            return c;
        }

        int AddToggleRow(Control parent, int y, string title, string subtitle, bool initial, out ToggleSwitch toggle)
        {
            var card = new Surface
            {
                IsCard = true,
                Bounds = new Rectangle(4, y, parent is Surface && ((Surface)parent).IsCard ? parent.Width - 24 : CardW, 56),
                Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right,
            };
            parent.Controls.Add(card);
            var t = Theme.Label(title, Theme.BodyStrong);
            t.Location = new Point(16, 8);
            card.Controls.Add(t);
            var sub = Theme.Label(subtitle, Theme.Caption, Ink.Secondary);
            sub.Location = new Point(16, 30);
            card.Controls.Add(sub);
            toggle = new ToggleSwitch { Checked = initial, Location = new Point(card.Width - 116, 12), Anchor = AnchorStyles.Top | AnchorStyles.Right };
            card.Controls.Add(toggle);
            return y + 62;
        }

        int AddSliderRow(Control parent, int y, string title, string subtitle, int min, int max, int initial, string suffix, out FluentSlider slider, out InkLabel valLbl)
        {
            bool compact = string.IsNullOrWhiteSpace(subtitle);
            var card = new Surface
            {
                IsCard = true,
                Bounds = new Rectangle(4, y, parent is Surface && ((Surface)parent).IsCard ? parent.Width - 24 : CardW, compact ? 44 : 58),
                Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right,
            };
            parent.Controls.Add(card);
            var t = Theme.Label(title, Theme.BodyStrong);
            t.Location = new Point(16, compact ? 13 : 8);
            card.Controls.Add(t);
            if (!compact)
            {
                var sub = Theme.Label(subtitle, Theme.Caption, Ink.Secondary);
                sub.Location = new Point(16, 30);
                card.Controls.Add(sub);
            }

            valLbl = Theme.Label(initial + suffix, Theme.BodyStrong, Ink.Accent);
            valLbl.Location = new Point(card.Width - 76, compact ? 13 : 18);
            valLbl.Anchor = AnchorStyles.Top | AnchorStyles.Right;
            card.Controls.Add(valLbl);

            var capturedLbl = valLbl;
            slider = new FluentSlider
            {
                Minimum = min,
                Maximum = max,
                Value = initial,
                Location = new Point(card.Width - 296, compact ? 6 : 13),
                Width = 210,
                Anchor = AnchorStyles.Top | AnchorStyles.Right,
            };
            slider.ValueChanged += (o, e) => capturedLbl.Text = ((FluentSlider)o).Value + suffix;
            card.Controls.Add(slider);
            return y + card.Height + 6;
        }

        Surface BuildProfilePage()
        {
            var page = NewPage();
            int y = 4;

            y = AddHeading(page, "Player Identity & Installation", y);
            var profCard = AddCard(page, y, 56);
            var ln = Theme.Label("Display Name", Theme.BodyStrong);
            ln.Location = new Point(16, 16);
            profCard.Controls.Add(ln);
            tbPlayerName = new TextField { Bounds = new Rectangle(150, 12, profCard.Width - 166, 32), Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right, Text = PsyCoopData.Characters[new Random().Next(PsyCoopData.Characters.Length)].DisplayName };
            tbPlayerName.Box.TextChanged += (o, e) => UpdateProfileBars();
            profCard.Controls.Add(tbPlayerName);

            y += 64;

            var privacyFile = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
                "PsyCoopDX", "relay-only");
            y = AddToggleRow(page, y, "Keep my IP private from other players", "Use the PsyNet relay for online gameplay",
                !File.Exists(privacyFile + ".direct"), out tgRelayOnly);
            tgRelayOnly.CheckedChanged += (o, e) => {
                try
                {
                    Directory.CreateDirectory(Path.GetDirectoryName(privacyFile));
                    if (tgRelayOnly.Checked) File.Delete(privacyFile + ".direct");
                    else File.WriteAllText(privacyFile + ".direct", "1");
                }
                catch (Exception) { statusLabel.Text = "Relay preference applies to this session only."; }
            };
            var dirCard = AddCard(page, y, 64);
            tbGameDir = new TextField { Bounds = new Rectangle(14, 16, dirCard.Width - 150, 32), Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right };
            tbGameDir.Box.TextChanged += (o, e) => UpdateDirStatus();
            dirCard.Controls.Add(tbGameDir);
            var btnBrowse = Theme.Button("Browse...", false, Theme.GlyphFolder).Fit(116);
            btnBrowse.Location = new Point(dirCard.Width - btnBrowse.Width - 14, 16);
            btnBrowse.Anchor = AnchorStyles.Top | AnchorStyles.Right;
            btnBrowse.Click += (o, e) =>
            {
                var picked = FolderPicker.Select(this, "Choose Psychonauts Folder", tbGameDir.Text.Trim());
                if (!string.IsNullOrEmpty(picked)) tbGameDir.Text = picked;
            };
            dirCard.Controls.Add(btnBrowse);
            y += 72;

            y = AddHeading(page, "In-Game HUD Preferences", y);
            y = AddToggleRow(page, y, "Show Teammate & Objective Radar", "Yaw-rotated HUD radar showing peers, beacons, and Safe Zone", true, out tgShowRadar);
            y = AddToggleRow(page, y, "Compact HUD Mode", "Minimal banner and compact roster overlay", false, out tgCompactHud);
            y += 6;

            var charHdr = new Surface { Bounds = new Rectangle(4, y, CardW, 36), Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right };
            var lCharTitle = Theme.Label("Playable Characters (" + PsyCoopData.Characters.Length + ")", Theme.BodyStrong);
            lCharTitle.Location = new Point(0, 4);
            charHdr.Controls.Add(lCharTitle);

            var btnRandom = Theme.Button("Surprise Me", false).Fit(108);
            btnRandom.Location = new Point(charHdr.Width - btnRandom.Width, 2);
            btnRandom.Anchor = AnchorStyles.Top | AnchorStyles.Right;
            btnRandom.Click += (o, e) => PickRandomCharacter();
            charHdr.Controls.Add(btnRandom);

            lblCharMatchCount = Theme.Label(PsyCoopData.Characters.Length + " of " + PsyCoopData.Characters.Length, Theme.Caption, Ink.Secondary);
            lblCharMatchCount.Location = new Point(btnRandom.Left - 80, 10);
            lblCharMatchCount.Anchor = AnchorStyles.Top | AnchorStyles.Right;
            charHdr.Controls.Add(lblCharMatchCount);
            page.Controls.Add(charHdr);
            y += 42;

            var searchCard = AddCard(page, y, 50);
            var searchLabel = Theme.Label("Search", Theme.BodyStrong);
            searchLabel.Location = new Point(14, 16);
            searchCard.Controls.Add(searchLabel);
            tbCharSearch = new TextField { Bounds = new Rectangle(82, 9, searchCard.Width - 185, 32), Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right };
            tbCharSearch.Box.AccessibleName = "Search by name or role";
            tbCharSearch.Box.TextChanged += (o, e) =>
            {
                btnClearCharSearch.Enabled = tbCharSearch.Text.Length > 0;
                FilterCharacters();
            };
            searchCard.Controls.Add(tbCharSearch);
            btnClearCharSearch = Theme.Button("Clear").Fit(76);
            btnClearCharSearch.Enabled = false;
            btnClearCharSearch.Location = new Point(searchCard.Width - btnClearCharSearch.Width - 14, 9);
            btnClearCharSearch.Anchor = AnchorStyles.Top | AnchorStyles.Right;
            btnClearCharSearch.Click += (o, e) => tbCharSearch.Text = "";
            searchCard.Controls.Add(btnClearCharSearch);
            y += 56;

            y = AddSliderRow(page, y, "Portrait Size", "", 36, 96, 48, " px", out slPortraitSize, out lblPortraitSize);
            portraitLayoutTimer = new Timer { Interval = 25 };
            portraitLayoutTimer.Tick += (o, e) =>
            {
                portraitLayoutTimer.Stop();
                LayoutCharacterGrid();
            };
            slPortraitSize.ValueChanged += (o, e) =>
            {
                lblPortraitSize.Text = slPortraitSize.Value + " px";
                if (portraitLayoutTimer != null)
                {
                    portraitLayoutTimer.Stop();
                    portraitLayoutTimer.Start();
                }
                else
                {
                    LayoutCharacterGrid();
                }
            };

            lblCharEmpty = Theme.Label("No matching characters found. Try clearing your search.", Theme.Body, Ink.Secondary);
            lblCharEmpty.Location = new Point(8, y + 6);
            lblCharEmpty.Visible = false;
            page.Controls.Add(lblCharEmpty);

            charGridPanel = new DoubleBufferedPanel
            {
                Bounds = new Rectangle(4, y, CardW, 400),
                Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right,
                BackColor = Theme.Window,
            };
            charGridPanel.SizeChanged += (o, e) => LayoutCharacterGrid();
            page.Controls.Add(charGridPanel);

            charCards.Clear();
            foreach (var ch in PsyCoopData.Characters)
            {
                var card = new CharacterCard(ch);
                var captured = ch;
                card.Chosen += (o, e) => SelectCharacter(captured);
                card.Selected = ch.Id == selectedCharacter.Id;
                charTooltips.SetToolTip(card, ch.DisplayName + " - " + ch.Role);
                var cached = PortraitExtractor.GetCachedPortraitPath(ch.Id);
                if (cached != null)
                {
                    var img = LoadPortraitBitmap(cached);
                    if (img != null)
                    {
                        portraitImages[ch.Id] = img;
                        card.SetPortrait(img);
                    }
                }
                charCards.Add(card);
                charGridPanel.Controls.Add(card);
            }
            LayoutCharacterGrid();

            return page;
        }

        Surface BuildHostPage()
        {
            var page = NewPage();
            hostPage = page;
            int y = 4;

            var overview = AddCard(page, y, 64);
            var heading = Theme.Label("Host a Lobby", Theme.Subtitle);
            heading.Location = new Point(16, 18);
            overview.Controls.Add(heading);
            var hostLaunch = Theme.Button("Host & Launch", true, Theme.GlyphPlay).Fit(146);
            hostLaunch.Location = new Point(overview.Width - hostLaunch.Width - 16, 16);
            hostLaunch.Anchor = AnchorStyles.Top | AnchorStyles.Right;
            hostLaunch.Click += (o, e) => LaunchHost();
            overview.Controls.Add(hostLaunch);
            y += 72;

            gameStatusBar = new InfoBar
            {
                Bounds = new Rectangle(4, y, CardW, 48),
                Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right,
            };
            page.Controls.Add(gameStatusBar);
            y += 58;

            hostProfileBar = new ProfileSummaryBar("Playing as")
            {
                Bounds = new Rectangle(4, y, CardW, 56),
                Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right,
            };
            hostProfileBar.EditRequested += (o, e) => ShowPage(2);
            page.Controls.Add(hostProfileBar);
            y += 66;

            y = AddHeading(page, "How Friends Join", y);
            netCard = AddCard(page, y, 106);
            var lt = Theme.Label("Connection Type", Theme.BodyStrong);
            lt.Location = new Point(16, 16);
            netCard.Controls.Add(lt);
            tbPort = new TextField { Bounds = new Rectangle(netCard.Width - 104, 12, 88, 32), Anchor = AnchorStyles.Top | AnchorStyles.Right, Text = "27777" };
            tbPort.Box.TextChanged += (o, e) => RefreshInviteCode();
            netCard.Controls.Add(tbPort);
            lblPort = Theme.Label("UDP Port", Theme.BodyStrong);
            lblPort.Location = new Point(tbPort.Left - lblPort.PreferredWidth - 10, 16);
            lblPort.Anchor = AnchorStyles.Top | AnchorStyles.Right;
            netCard.Controls.Add(lblPort);
            cbHostTransport = new FluentCombo
            {
                Bounds = new Rectangle(170, 12, lblPort.Left - 170 - 16, 32),
                Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right
            };
            cbHostTransport.Items.Add("Online (PsyNet)");
            cbHostTransport.Items.Add("LAN / Direct IP");
            cbHostTransport.SelectedIndex = 0;
            cbHostTransport.SelectedIndexChanged += (o, e) => UpdateRelayVisibility();
            netCard.Controls.Add(cbHostTransport);

            var li = Theme.Label("Invite Code", Theme.BodyStrong);
            li.Location = new Point(16, 64);
            netCard.Controls.Add(li);
            var btnCopyCode = Theme.Button("Copy Invite", false, Theme.GlyphCopy).Fit(126);
            btnCopyCode.Location = new Point(netCard.Width - btnCopyCode.Width - 16, 60);
            btnCopyCode.Anchor = AnchorStyles.Top | AnchorStyles.Right;
            btnCopyCode.Click += (o, e) =>
            {
                if (!string.IsNullOrEmpty(tbInviteCode.Text))
                {
                    try
                    {
                        var invite = PsyCoopCore.ResolveOnlineInvite(tbInviteCode.Text, ActiveDirectoryServer());
                        Clipboard.SetText(invite == null ? tbInviteCode.Text :
                            "Join my PsyCoopDX room. Paste this in Join Game: " +
                            "psycoop://" + invite.Host + ":" + invite.Port + "/" + invite.RoomCode);
                        statusLabel.Text = "Invite copied. Share it in Discord or chat.";
                    }
                    catch (Exception) { }
                }
            };
            netCard.Controls.Add(btnCopyCode);
            tbInviteCode = new TextField
            {
                Bounds = new Rectangle(170, 60, btnCopyCode.Left - 170 - 10, 32),
                Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right
            };
            tbInviteCode.Box.ReadOnly = true;
            netCard.Controls.Add(tbInviteCode);

            y += 114;

            y = AddHeading(page, "Game Mode & Lobby", y);
            var modeCard = AddCard(page, y, 156);
            var lm = Theme.Label("Game Mode", Theme.BodyStrong);
            lm.Location = new Point(16, 14);
            modeCard.Controls.Add(lm);
            cbMode = new FluentCombo { Bounds = new Rectangle(220, 10, modeCard.Width - 236, 32), Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right };
            foreach (var m in PsyCoopData.Modes) cbMode.Items.Add(m);
            cbMode.SelectedIndex = 0;
            cbMode.SelectedIndexChanged += (o, e) => UpdateModeSummary();
            modeCard.Controls.Add(cbMode);

            var lwc = Theme.Label("World Category", Theme.BodyStrong);
            lwc.Location = new Point(16, 62);
            modeCard.Controls.Add(lwc);
            cbWorldCategory = new FluentCombo { Bounds = new Rectangle(220, 58, modeCard.Width - 236, 32), Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right };
            foreach (var cat in PsyCoopData.WorldCategories) cbWorldCategory.Items.Add(cat);
            cbWorldCategory.SelectedIndex = 0;
            cbWorldCategory.SelectedIndexChanged += (o, e) => PopulateWorldsForCategory(cbWorldCategory, cbWorld, 0);
            modeCard.Controls.Add(cbWorldCategory);

            var lw = Theme.Label("Starting World", Theme.BodyStrong);
            lw.Location = new Point(16, 110);
            modeCard.Controls.Add(lw);
            cbWorld = new FluentCombo { Bounds = new Rectangle(220, 106, modeCard.Width - 236, 32), Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right };
            PopulateWorldsForCategory(cbWorldCategory, cbWorld, 0);
            modeCard.Controls.Add(cbWorld);
            y += 164;

            modeSummaryBar = new InfoBar
            {
                Bounds = new Rectangle(4, y, CardW, 76),
                Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right,
                Severity = Severity.Info,
                Text = PsyCoopData.Modes[0].Summary,
            };
            page.Controls.Add(modeSummaryBar);
            y += 84;

            y = AddHeading(page, "Lobby Settings", y);
            var lobbyNameCard = AddCard(page, y, 56);
            var lpw = Theme.Label("Lobby Password", Theme.BodyStrong);
            lpw.Location = new Point(16, 16);
            lobbyNameCard.Controls.Add(lpw);
            tbHostPassword = new TextField { Bounds = new Rectangle(170, 12, 200, 32) };
            tbHostPassword.Box.UseSystemPasswordChar = true;
            lobbyNameCard.Controls.Add(tbHostPassword);

            var lsn = Theme.Label("Lobby Name", Theme.BodyStrong);
            lsn.Location = new Point(386, 16);
            lobbyNameCard.Controls.Add(lsn);
            int lsnRight = lsn.Left + lsn.PreferredWidth + 10;
            tbServerName = new TextField
            {
                Bounds = new Rectangle(lsnRight, 12, lobbyNameCard.Width - lsnRight - 16, 32),
                Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right,
                Text = ""
            };
            lobbyNameCard.Controls.Add(tbServerName);
            y += 64;

            relayCard = AddCard(page, y, 106);
            relayCard.Visible = false;
            var lrc = Theme.Label("Room Code", Theme.BodyStrong);
            lrc.Location = new Point(16, 16);
            relayCard.Controls.Add(lrc);
            var btnNewRoom = Theme.Button("Random Code", false, Theme.GlyphRefresh).Fit(136);
            btnNewRoom.Location = new Point(relayCard.Width - btnNewRoom.Width - 16, 12);
            btnNewRoom.Anchor = AnchorStyles.Top | AnchorStyles.Right;
            btnNewRoom.Click += (o, e) => { tbRoomCode.Text = PsyCoopCore.NewRoomCode(); };
            relayCard.Controls.Add(btnNewRoom);
            tbRoomCode = new TextField
            {
                Bounds = new Rectangle(170, 12, btnNewRoom.Left - 170 - 10, 32),
                Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right,
                Text = PsyCoopCore.NewRoomCode()
            };
            tbRoomCode.Box.TextChanged += (o, e) => RefreshInviteCode();
            relayCard.Controls.Add(tbRoomCode);

            var lpub = Theme.Label("List Publicly in Online Browser", Theme.BodyStrong);
            lpub.Location = new Point(16, 66);
            relayCard.Controls.Add(lpub);
            tgPublicListing = new ToggleSwitch
            {
                Checked = true,
                Location = new Point(relayCard.Width - 116, 60),
                Anchor = AnchorStyles.Top | AnchorStyles.Right
            };
            relayCard.Controls.Add(tgPublicListing);
            y += 114;

            y = AddToggleRow(page, y, "Advanced: Custom Server & Local Relay", "Use a custom PsyNet server or start a local relay on UDP 27779", false, out tgShowHostAdvanced);
            hostAdvancedToggleRow = (Surface)page.Controls[page.Controls.Count - 1];
            hostAdvancedToggleRow.Visible = false;
            tgShowHostAdvanced.CheckedChanged += (o, e) => UpdateRelayVisibility();

            hostCustomServerCard = AddCard(page, y, 108);
            hostCustomServerCard.Visible = false;
            var lrh = Theme.Label("PsyNet Server (host:port)", Theme.BodyStrong);
            lrh.Location = new Point(16, 16);
            hostCustomServerCard.Controls.Add(lrh);
            btnHostLocalRelay = Theme.Button("Start Local Relay", false).Fit(156);
            btnHostLocalRelay.Location = new Point(hostCustomServerCard.Width - btnHostLocalRelay.Width - 16, 12);
            btnHostLocalRelay.Anchor = AnchorStyles.Top | AnchorStyles.Right;
            btnHostLocalRelay.Click += (o, e) => ToggleLocalRelay();
            hostCustomServerCard.Controls.Add(btnHostLocalRelay);
            tbRelayHost = new TextField
            {
                Bounds = new Rectangle(206, 12, btnHostLocalRelay.Left - 206 - 10, 32),
                Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right,
                Text = ""
            };
            hostCustomServerCard.Controls.Add(tbRelayHost);

            lHostRelayNote = Theme.Label("Default: " + discoveredDirectory + " (leave blank to use)", Theme.Caption, Ink.Secondary);
            lHostRelayNote.Location = new Point(16, 68);
            hostCustomServerCard.Controls.Add(lHostRelayNote);
            AddUseDefaultButton(hostCustomServerCard);
            y += 116;

            y = AddHeading(page, "Co-op & Session Rules", y);
            y = AddToggleRow(page, y, "Skip Opening Logos & Menu", "Jump straight into the selected starting world", true, out tgSkipIntro);
            y = AddToggleRow(page, y, "Story Co-op (Keep Cutscenes)", "Play through campaign cutscenes instead of skipping them", false, out tgKeepCutscenes);
            y = AddToggleRow(page, y, "Co-op Psychic Revive", "Downed teammates can be revived nearby instead of respawning alone", true, out tgCoopRevive);
            y = AddToggleRow(page, y, "Shared Healing & F4 Psychic Rally", "Quick-chat rally heals nearby teammates (+2 Mental Health)", true, out tgSharedHealing);
            y = AddToggleRow(page, y, "Always-On Host Mode (Dedicated Lobby)", "Auto-rotate party modes and let players vote (/vote) while hosting 24/7", false, out tgDedicatedHost);
            y = AddToggleRow(page, y, "Dedicated Server (Host Doesn't Play)", "This PC runs the world with no character; type host commands in the game's chat", false, out tgDedicatedServer);
            var saveCard = AddCard(page, y, 56);
            var saveLabel = Theme.Label("Co-op Save Slot", Theme.BodyStrong);
            saveLabel.Location = new Point(16, 18);
            saveCard.Controls.Add(saveLabel);
            resetSlot = Theme.Button("Reset", false, Theme.GlyphRefresh).Fit(90);
            resetSlot.Location = new Point(saveCard.Width - resetSlot.Width - 16, 12);
            resetSlot.Anchor = AnchorStyles.Top | AnchorStyles.Right;
            resetSlot.Click += (o, e) => ResetSaveSlot();
            saveCard.Controls.Add(resetSlot);
            cbSaveSlot = new FluentCombo
            {
                Bounds = new Rectangle(164, 12, resetSlot.Left - 164 - 10, 32),
                Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right,
                AccessibleName = "Co-op Save Slot"
            };
            saveCard.Controls.Add(cbSaveSlot);
            cbSaveSlot.SelectedIndexChanged += (o, e) => UpdateSaveControls();
            RefreshSaveSlots();
            y += 66;
            y = AddToggleRow(page, y, "Advanced Co-op", "Show story, player, difficulty, and physics settings", false, out tgShowAdvancedCoop);
            advancedCoopCard = AddCard(page, y, 320);
            advancedCoopCard.Visible = false;
            int ay = 12;
            ay = AddToggleRow(advancedCoopCard, ay, "Unlock All 8 PSI Powers", "Start with Pyrokinesis, Telekinesis, Levitation, Invisibility, Clairvoyance, etc.", false, out tgUnlockPowers);
            ay = AddToggleRow(advancedCoopCard, ay, "Unlock All Key Items & Badges", "Provide Bacon, Cobweb Duster, Smelling Salts, and camp tools", false, out tgUnlockItems);
            ay = AddToggleRow(advancedCoopCard, ay, "Free-Roam Override", "Unlock Collective Unconscious doors in Co-op Campaign", false, out tgFreeRoam);
            tgFreeRoam.CheckedChanged += (o, e) => UpdateModeSummary();
            ay = AddToggleRow(advancedCoopCard, ay, "Show Story Intro Cutscene", "Play Whispering Rock arrival cutscene on new Co-op session", false, out tgShowStoryIntro);
            ay = AddToggleRow(advancedCoopCard, ay, "Hub Warp Portals (/townportal)", "Allow players to drop shared 3D portals back to Campground/CU", true, out tgHubPortal);
            advancedCoopCard.Height = ay + 12;
            y += advancedCoopCard.Height + 8;
            int rulesStart = page.Controls.Count;
            y = AddHeading(page, "Player Interaction", y);
            y = AddToggleRow(page, y, "Player Collision", "Allow players to bump and bounce off each other", false, out tgPlayerCollision);
            y = AddToggleRow(page, y, "Friendly Fire / PvP", "Allow PSI attacks to damage other players", false, out tgFriendlyFire);
            y = AddHeading(page, "Difficulty & Challenge", y);
            y = AddToggleRow(page, y, "One-Hit KO", "Any hit defeats a player immediately (/onehit)", false, out tgOneHitKo);
            y = AddToggleRow(page, y, "Enemies Attack Players", "Turn off for peaceful mode", true, out tgEnemiesAttack);
            y = AddToggleRow(page, y, "Allow Attacking Passive Animals", "Turn off to protect passive wildlife (squirrels, birds, etc.)", true, out tgAttackPassive);
            y = AddToggleRow(page, y, "Peaceful Aggressive Animals", "Make cougars, bears, and wild animals friendly", false, out tgPeacefulAggressive);
            y = AddSliderRow(page, y, "Enemy Damage", "50% to 400%", 50, 400, 100, "%", out slEnemyDmg, out lblEnemyDmg);
            y = AddSliderRow(page, y, "Enemy Health", "50% to 500%", 50, 500, 100, "%", out slEnemyHp, out lblEnemyHp);
            y = AddSliderRow(page, y, "Enemy Speed", "50% to 250%", 50, 250, 100, "%", out slEnemySpd, out lblEnemySpd);
            y = AddHeading(page, "Physics Modifiers", y);
            y = AddSliderRow(page, y, "Server Gravity", "", 25, 200, 100, "%", out slGravity, out lblGravity);
            y = AddSliderRow(page, y, "Player Speed", "", 50, 250, 100, "%", out slPlayerSpd, out lblPlayerSpd);
            y = AddSliderRow(page, y, "Character Scale", "", 50, 175, 100, "%", out slPlayerScale, out lblPlayerScale);
            hostCommonRules.AddRange(page.Controls.Cast<Control>().Skip(rulesStart));

            int partyHeadingIndex = page.Controls.Count;
            y = AddHeading(page, "Match Rules", y);
            partyRulesHeading = page.Controls[partyHeadingIndex];
            partyRulesCard = AddCard(page, y, 434);
            partyRulesCard.Visible = false;
            int py = 12;
            var lsc = Theme.Label("Seeker World Category", Theme.BodyStrong);
            lsc.Location = new Point(16, py + 6);
            partyRulesCard.Controls.Add(lsc);
            seekerCategoryCaption = lsc;
            cbSeekerCategory = new FluentCombo { Bounds = new Rectangle(220, py, partyRulesCard.Width - 236, 32), Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right };
            foreach (var cat in PsyCoopData.WorldCategories) cbSeekerCategory.Items.Add(cat);
            cbSeekerCategory.SelectedIndex = 0;
            cbSeekerCategory.SelectedIndexChanged += (o, e) => PopulateWorldsForCategory(cbSeekerCategory, cbSeekerMap, 0);
            partyRulesCard.Controls.Add(cbSeekerCategory);
            py += 44;
            var lsm = Theme.Label("Seeker Starting Map", Theme.BodyStrong);
            lsm.Location = new Point(16, py + 6);
            partyRulesCard.Controls.Add(lsm);
            seekerMapCaption = lsm;
            cbSeekerMap = new FluentCombo { Bounds = new Rectangle(220, py, partyRulesCard.Width - 236, 32), Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right };
            PopulateWorldsForCategory(cbSeekerCategory, cbSeekerMap, 0);
            partyRulesCard.Controls.Add(cbSeekerMap);
            py += 44;
            py = AddSliderRow(partyRulesCard, py, "Seeker Freeze / Hide Countdown", "5 to 120 seconds", 5, 120, 20, "s", out slHideTime, out lblHideTime);
            py = AddSliderRow(partyRulesCard, py, "Round Length", "30 to 600 seconds", 30, 600, 180, "s", out slRoundTime, out lblRoundTime);
            py = AddSliderRow(partyRulesCard, py, "Starting Seekers / Taggers", "1 to 3 players", 1, 3, 1, "", out slInitSeekers, out lblInitSeekers);
            py = AddToggleRow(partyRulesCard, py, "Caught Hiders Join Seekers", "Caught hiders become seekers", true, out tgCaughtJoinSeekers);
            py = AddSliderRow(partyRulesCard, py, "Tag Immunity Shield", "1 to 10 seconds", 1, 10, 3, "s", out slTagShield, out lblTagShield);
            py = AddSliderRow(partyRulesCard, py, "Target Score Goal", "50 to 1000 points", 50, 1000, 200, " pts", out slScoreGoal, out lblScoreGoal);
            partyRulesCard.Height = py + 12;

            foreach (var slider in new[] { slRoundTime, slScoreGoal, slHideTime, slTagShield })
                slider.ValueChanged += (o, e) => RefreshModeRuleSummary();

            tgShowAdvancedCoop.CheckedChanged += (o, e) =>
            {
                UpdateModeSummary();
            };
            UpdateModeSummary();

            return page;
        }

        void ReflowHostPage()
        {
            if (hostPage == null || !dpiScaled) return;
            var scroll = hostPage.AutoScrollPosition;
            hostPage.SuspendLayout();
            int y = Theme.S(4) + scroll.Y;
            bool first = true;
            foreach (Control c in hostPage.Controls)
            {
                if (!c.Visible) continue;
                bool isHeading = c is InkLabel;
                if (isHeading && !first) y += Theme.S(6);
                c.Top = y;
                y += c.Height + (isHeading ? Theme.S(6) : Theme.S(8));
                first = false;
            }
            hostPage.ResumeLayout(true);
        }

        void ReflowJoinPage()
        {
            if (joinPage == null || !dpiScaled) return;
            var scroll = joinPage.AutoScrollPosition;
            joinPage.SuspendLayout();
            int y = Theme.S(4) + scroll.Y;
            bool first = true;
            foreach (Control c in joinPage.Controls)
            {
                if (!c.Visible) continue;
                bool isHeading = c is InkLabel;
                if (isHeading && !first) y += Theme.S(6);
                c.Top = y;
                y += c.Height + (isHeading ? Theme.S(6) : Theme.S(8));
                first = false;
            }
            joinPage.ResumeLayout(true);
        }

        Surface BuildJoinPage()
        {
            var page = NewPage();
            joinPage = page;
            int y = 4;

            updateBar = new InfoBar
            {
                Bounds = new Rectangle(4, y, CardW, 48),
                Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right,
                Severity = Severity.Info,
                Visible = false,
            };
            btnInstallUpdate = Theme.Button("Update Now", true, Theme.GlyphDownload).Fit(126);
            btnInstallUpdate.Location = new Point(updateBar.Width - btnInstallUpdate.Width - 10, 8);
            btnInstallUpdate.Anchor = AnchorStyles.Top | AnchorStyles.Right;
            btnInstallUpdate.Click += (o, e) => InstallUpdate();
            updateBar.Controls.Add(btnInstallUpdate);
            page.Controls.Add(updateBar);

            joinProfileBar = new ProfileSummaryBar("Joining as")
            {
                Bounds = new Rectangle(4, y, CardW, 72),
                Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right,
            };
            joinProfileBar.EditRequested += (o, e) => ShowPage(2);
            page.Controls.Add(joinProfileBar);
            y += 66;

            var tabs = new Surface
            {
                Bounds = new Rectangle(4, y, CardW, 36),
                Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right,
                AccessibleRole = AccessibleRole.PageTabList,
            };
            onlineJoinTab = new NavItem { Text = "Online", Bounds = new Rectangle(0, 0, 132, 36), AccessibleRole = AccessibleRole.PageTab };
            localJoinTab = new NavItem { Text = "Local", Bounds = new Rectangle(136, 0, 132, 36), AccessibleRole = AccessibleRole.PageTab };
            onlineJoinTab.Click += (o, e) => SelectJoinTab(false);
            localJoinTab.Click += (o, e) => SelectJoinTab(true);
            tabs.Controls.AddRange(new Control[] { onlineJoinTab, localJoinTab });
            page.Controls.Add(tabs);
            y += 46;

            y = AddHeading(page, "Join with an invite", y);
            var joinCard = AddCard(page, y, 78);
            joinTargetLabel = Theme.Label("Invite or room code", Theme.BodyStrong);
            joinTargetLabel.Location = new Point(16, 12);
            joinCard.Controls.Add(joinTargetLabel);
            tbJoinTarget = new TextField { Bounds = new Rectangle(16, 36, joinCard.Width - 170, 32), Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right };
            joinCard.Controls.Add(tbJoinTarget);

            var joinInvite = Theme.Button("Join & Launch", true, Theme.GlyphPlay).Fit(142);
            joinInvite.Location = new Point(joinCard.Width - joinInvite.Width - 16, 36);
            joinInvite.Anchor = AnchorStyles.Top | AnchorStyles.Right;
            joinInvite.Enabled = false;
            joinInvite.Click += (o, e) => JoinFromInput();
            joinCard.Controls.Add(joinInvite);
            tbJoinTarget.Box.TextChanged += (o, e) => joinInvite.Enabled = !string.IsNullOrWhiteSpace(tbJoinTarget.Text);
            var btnPaste = Theme.Button("Paste", false, Theme.GlyphCopy).Fit(90);
            btnPaste.Location = new Point(joinInvite.Left - btnPaste.Width - 8, 36);
            tbJoinTarget.Width = btnPaste.Left - tbJoinTarget.Left - 8;
            btnPaste.Anchor = AnchorStyles.Top | AnchorStyles.Right;
            btnPaste.Click += (o, e) =>
            {
                try
                {
                    if (Clipboard.ContainsText())
                    {
                        tbJoinTarget.Text = PsyCoopCore.ExtractShareInvite(Clipboard.GetText());
                    }
                }
                catch (Exception) { }
            };
            joinCard.Controls.Add(btnPaste);

            tbJoinTarget.Box.KeyDown += (o, e) =>
            {
                if (e.KeyCode != Keys.Enter) return;
                e.SuppressKeyPress = true;
                JoinFromInput();
            };
            var passwordButton = Theme.Button("Lobby Password", false, Theme.GlyphChevronDown).Fit(126);
            passwordButton.Location = new Point(joinCard.Width - passwordButton.Width - 16, 4);
            passwordButton.Anchor = AnchorStyles.Top | AnchorStyles.Right;
            joinCard.Controls.Add(passwordButton);
            tbJoinPassword = new TextField
            {
                Bounds = new Rectangle(16, 76, joinCard.Width - 32, 32),
                Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right,
                Visible = false,
            };
            tbJoinPassword.Box.AccessibleName = "Lobby Password";
            tbJoinPassword.Box.UseSystemPasswordChar = true;
            tbJoinPassword.Box.KeyDown += (o, e) =>
            {
                if (e.KeyCode != Keys.Enter) return;
                e.SuppressKeyPress = true;
                JoinFromInput();
            };
            joinCard.Controls.Add(tbJoinPassword);
            passwordButton.Click += (o, e) =>
            {
                tbJoinPassword.Visible = !tbJoinPassword.Visible;
                joinCard.Height = Theme.S(tbJoinPassword.Visible ? 120 : 78);
                ReflowJoinPage();
                if (tbJoinPassword.Visible) tbJoinPassword.Box.Focus();
            };
            y += 88;

            int onlineStart = page.Controls.Count;
            y = AddHeading(page, "Public Online Lobbies", y);
            var srvCard = AddCard(page, y, 56);
            var lsrch = Theme.Label("Filter Lobbies", Theme.BodyStrong);
            lsrch.Location = new Point(16, 16);
            srvCard.Controls.Add(lsrch);
            var btnRefresh = Theme.Button("Refresh", true, Theme.GlyphRefresh).Fit(108);
            btnRefresh.Location = new Point(srvCard.Width - btnRefresh.Width - 12, 12);
            btnRefresh.Anchor = AnchorStyles.Top | AnchorStyles.Right;
            btnRefresh.Click += (o, e) => RefreshOnlineLobbiesAsync();
            srvCard.Controls.Add(btnRefresh);
            tbOnlineSearch = new TextField
            {
                Bounds = new Rectangle(126, 12, btnRefresh.Left - 126 - 10, 32),
                Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right
            };
            tbOnlineSearch.Box.TextChanged += (o, e) => RenderOnlineLobbies();
            srvCard.Controls.Add(tbOnlineSearch);
            y += 62;

            relayStatusBar = new InfoBar
            {
                Bounds = new Rectangle(4, y, CardW, 48),
                Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right,
                Severity = Severity.Info,
                Text = "Connecting to PsyNet Community Directory...",
            };
            page.Controls.Add(relayStatusBar);
            y += 48;

            onlineListCard = AddCard(page, y, 174);
            onlineList = new ListBox
            {
                BorderStyle = BorderStyle.None,
                Font = Theme.Body,
                IntegralHeight = false,
                Bounds = new Rectangle(12, 12, onlineListCard.Width - 24, onlineListCard.Height - 56),
                Anchor = AnchorStyles.Top | AnchorStyles.Bottom | AnchorStyles.Left | AnchorStyles.Right,
            };
            onlineList.DoubleClick += (o, e) => JoinSelectedOnlineLobby();
            onlineListCard.Controls.Add(onlineList);

            var btnJoinOnline = Theme.Button("Join Selected Lobby", true, Theme.GlyphPlay).Fit(220);
            btnJoinOnline.Location = new Point(onlineListCard.Width - btnJoinOnline.Width - 12, onlineListCard.Height - 40);
            btnJoinOnline.Anchor = AnchorStyles.Bottom | AnchorStyles.Right;
            btnJoinOnline.Click += (o, e) => JoinSelectedOnlineLobby();
            onlineListCard.Controls.Add(btnJoinOnline);
            y += onlineListCard.Height + 16;

            onlineJoinControls.AddRange(page.Controls.Cast<Control>().Skip(onlineStart));

            int localStart = page.Controls.Count;
            y = AddHeading(page, "Local Network Lobbies", y);
            lanStatusBar = new InfoBar
            {
                Bounds = new Rectangle(4, y, CardW, 48),
                Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right,
                Severity = Severity.Info,
                Text = "Looking for games on your local network.",
            };
            page.Controls.Add(lanStatusBar);
            y += 58;

            var listCard = lanListCard = AddCard(page, y, 174);
            lanList = new ListBox
            {
                BorderStyle = BorderStyle.None,
                Font = Theme.Body,
                IntegralHeight = false,
                Bounds = new Rectangle(12, 12, listCard.Width - 24, listCard.Height - 56),
                Anchor = AnchorStyles.Top | AnchorStyles.Bottom | AnchorStyles.Left | AnchorStyles.Right,
            };
            lanList.DoubleClick += (o, e) => JoinSelectedLanLobby();
            listCard.Controls.Add(lanList);

            var btnJoinLan = Theme.Button("Join Selected Lobby", true, Theme.GlyphPlay).Fit(210);
            btnJoinLan.Location = new Point(listCard.Width - btnJoinLan.Width - 12, listCard.Height - 40);
            btnJoinLan.Anchor = AnchorStyles.Bottom | AnchorStyles.Right;
            btnJoinLan.Click += (o, e) => JoinSelectedLanLobby();
            listCard.Controls.Add(btnJoinLan);
            localJoinControls.AddRange(page.Controls.Cast<Control>().Skip(localStart));

            int advancedStart = page.Controls.Count;
            y = AddToggleRow(page, y, "Advanced: Custom Server & Local Relay", "Connect to a custom PsyNet server or start a local relay on UDP 27779", false, out tgShowJoinAdvanced);
            joinAdvancedCard = AddCard(page, y, 108);
            joinAdvancedCard.Visible = false;
            var lr = Theme.Label("Custom PsyNet Server (host:port)", Theme.BodyStrong);
            lr.Location = new Point(16, 16);
            joinAdvancedCard.Controls.Add(lr);
            var btnPing = Theme.Button("Ping").Fit(86);
            btnPing.Location = new Point(joinAdvancedCard.Width - btnPing.Width - 16, 12);
            btnPing.Anchor = AnchorStyles.Top | AnchorStyles.Right;
            btnPing.Click += (o, e) => PingRelayAsync();
            joinAdvancedCard.Controls.Add(btnPing);
            tbBrowserRelay = new TextField
            {
                Bounds = new Rectangle(246, 12, btnPing.Left - 246 - 10, 32),
                Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right
            };
            joinAdvancedCard.Controls.Add(tbBrowserRelay);

            btnBrowserLocalRelay = Theme.Button("Start Local Relay").Fit(156);
            btnBrowserLocalRelay.Location = new Point(16, 60);
            btnBrowserLocalRelay.Click += (o, e) => ToggleLocalRelay();
            joinAdvancedCard.Controls.Add(btnBrowserLocalRelay);
            lJoinRelayNote = Theme.Label("Default: " + discoveredDirectory + " (leave blank to use)", Theme.Caption, Ink.Secondary);
            lJoinRelayNote.Location = new Point(184, 68);
            joinAdvancedCard.Controls.Add(lJoinRelayNote);
            AddUseDefaultButton(joinAdvancedCard);

            onlineJoinControls.AddRange(page.Controls.Cast<Control>().Skip(advancedStart));

            tgShowJoinAdvanced.CheckedChanged += (o, e) =>
            {
                joinAdvancedCard.Visible = !joinLocal && tgShowJoinAdvanced.Checked;
                ReflowJoinPage();
            };

            SelectJoinTab(false);
            return page;
        }

        void SelectJoinTab(bool local)
        {
            joinLocal = local;
            onlineJoinTab.Selected = !local;
            localJoinTab.Selected = local;
            joinTargetLabel.Text = local ? "Invite or IP address" : "Room code or invite";
            foreach (var control in onlineJoinControls)
                control.Visible = !local && (control != joinAdvancedCard || tgShowJoinAdvanced.Checked);
            foreach (var control in localJoinControls) control.Visible = local;
            joinPage.AutoScrollPosition = Point.Empty;
            UpdateJoinResultsVisibility();
        }

        void UpdateJoinResultsVisibility()
        {
            onlineListCard.Visible = !joinLocal && onlineList.Items.Count > 0;
            lanListCard.Visible = joinLocal && lanList.Items.Count > 0;
            ReflowJoinPage();
        }

        int AddGuideRow(Surface page, int y, string title, string description, string shortcut = "")
        {
            var card = AddCard(page, y, 56);
            int badgeWidth = string.IsNullOrEmpty(shortcut) ? 0 : 110;
            var heading = Theme.Label(title, Theme.BodyStrong);
            heading.Location = new Point(14, 8);
            card.Controls.Add(heading);
            var detail = Theme.Label(description, Theme.Caption, Ink.Secondary);
            detail.AutoSize = false;
            detail.AutoEllipsis = true;
            detail.Bounds = new Rectangle(14, 30, card.Width - 28 - badgeWidth, 20);
            detail.Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right;
            card.Controls.Add(detail);
            if (badgeWidth > 0)
            {
                var badge = Theme.Label(shortcut, Theme.Mono);
                badge.AutoSize = false;
                badge.TextAlign = ContentAlignment.MiddleRight;
                badge.Bounds = new Rectangle(card.Width - badgeWidth - 14, 10, badgeWidth, 34);
                badge.Anchor = AnchorStyles.Top | AnchorStyles.Right;
                card.Controls.Add(badge);
            }
            return y + 59;
        }

        Surface BuildGuidePage()
        {
            var page = NewPage();
            int y = 4;

            y = AddHeading(page, "In-Game Multiplayer Hotkeys", y);
            var hotkeys = new[]
            {
                new[] { "F2", "Interactive Quick-Action Menu", "Browse characters and access in-game actions." },
                new[] { "F3 / /", "In-Game Chat & Slash Console", "Type chat or commands and use Tab to autocomplete." },
                new[] { "B", "Emote Wheel", "Point with the mouse and click, or use the arrow keys and Enter. Your character stays still until you pick." },
                new[] { "F4", "Quick Emote & Co-op Psychic Rally", "Send a callout and restore 2 health to nearby teammates in Co-op." },
                new[] { "F5", "Drop Psychic Waypoint Ping", "Place a temporary beacon and radar marker." },
                new[] { "F6", "Cycle Playable Character", "Switch characters live or browse the roster from F2." },
                new[] { "F7", "Teleport / Warp to Teammate", "Cycle through connected teammates and warp to them." },
                new[] { "F8", "Summon All Players (Host)", "Bring connected teammates to your current level." },
                new[] { "TAB / F9", "Roster, Ping & Scores", "Open the live player list, latency, scores, and roles." },
                new[] { "F10", "Start / Restart Match Round (Host)", "Start or restart the active competitive round." },
                new[] { "F11", "Switch Game Mode Live (Host)", "Cycle through the game modes without restarting the game." },
                new[] { "F12 × 2", "Leave Multiplayer", "Press twice within five seconds to return to the main menu." },
            };
            foreach (var row in hotkeys) y = AddGuideRow(page, y, row[1], row[2], row[0]);

            y = AddHeading(page, "How to Play Together", y + 12);
            y = AddGuideRow(page, y, "Online (PsyNet)", "Browse public lobbies or share your room invite.");
            y = AddGuideRow(page, y, "LAN / Direct IP", "Use the Local tab on the same network or paste a direct invite.");
            y = AddGuideRow(page, y, "Always-On Host Mode", "Keep a dedicated lobby running with rotating party modes.");
            y = AddHeading(page, "Slash Commands", y + 12);
            y = AddGuideRow(page, y, "/firstto · /modeset · /lastround", "Play a match, change mode settings, or see the last results.");
            y = AddGuideRow(page, y, "/readycheck · /merits · /chaos · /vote", "Check readiness, view merits, toggle mutators, or vote.");
            y = AddGuideRow(page, y, "/duel · /townportal · /photo · /spectate", "Duel, create a portal, take a photo, or spectate a teammate.");
            y = AddGuideRow(page, y, "/mods · /reloadmods", "List or reload Lua mods.");

            var btnModsFolder = Theme.Button("Open Lua Mods Folder", false, Theme.GlyphFolder).Fit(200);
            btnModsFolder.Location = new Point(4, y);
            btnModsFolder.Click += (o, e) =>
            {
                var modsDir = Path.Combine(PsyCoopCore.AppDir, "mods");
                if (Directory.Exists(modsDir)) WindowsFiles.OpenFolder(modsDir);
            };
            page.Controls.Add(btnModsFolder);

            return page;
        }

        void LoadInitialState()
        {
            var prefs = AutomaticChecks ? PsyCoopCore.LoadLauncherPrefs() : new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            Func<string, string> get = key =>
            {
                string v;
                return prefs.TryGetValue(key, out v) ? v : "";
            };

            var savedDir = get("game_dir");
            var found = !string.IsNullOrWhiteSpace(overrideGameDir)
                ? overrideGameDir
                : (!string.IsNullOrWhiteSpace(savedDir) && PsyCoopCore.IsValidGameDir(savedDir)
                    ? savedDir
                    : PsyCoopCore.FindPsychonautsDir());
            tbGameDir.Text = found;

            var savedName = get("player_name");
            if (!string.IsNullOrWhiteSpace(savedName) &&
                !string.Equals(savedName.Trim(), Environment.UserName, StringComparison.OrdinalIgnoreCase))
                tbPlayerName.Text = savedName;

            var savedChar = get("character");
            if (!string.IsNullOrWhiteSpace(savedChar))
            {
                var foundChar = PsyCoopData.Characters.FirstOrDefault(c => string.Equals(c.Id, savedChar, StringComparison.OrdinalIgnoreCase));
                if (foundChar != null) SelectCharacter(foundChar);
            }

            int pSize;
            if (int.TryParse(get("portrait_size"), out pSize) && pSize >= 36 && pSize <= 96)
            {
                slPortraitSize.Value = pSize;
                lblPortraitSize.Text = pSize + " px";
            }

            if (get("show_radar") == "0") tgShowRadar.Checked = false;
            if (get("compact_hud") == "1") tgCompactHud.Checked = true;
            if (get("skip_intro") == "0") tgSkipIntro.Checked = false;
            if (get("keep_cutscenes") == "1") tgKeepCutscenes.Checked = true;
            if (get("free_roam_override") == "1") tgFreeRoam.Checked = true;
            if (get("public_listing") == "0") tgPublicListing.Checked = false;
            if (get("dedicated_host") == "1") tgDedicatedHost.Checked = true;
            if (get("dedicated_server") == "1") tgDedicatedServer.Checked = true;

            var savedMode = get("gamemode");
            if (!string.IsNullOrWhiteSpace(savedMode))
            {
                int mi = Array.FindIndex(PsyCoopData.Modes, m => string.Equals(m.Id, savedMode, StringComparison.OrdinalIgnoreCase));
                if (mi >= 0) cbMode.SelectedIndex = mi;
            }
            UpdateModeSummary();

            var savedLevel = get("start_level");
            if (!string.IsNullOrWhiteSpace(savedLevel) && cbWorld.Enabled)
                SelectWorldCode(cbWorldCategory, cbWorld, savedLevel);

            var savedSeeker = get("seeker_start_map");
            if (!string.IsNullOrWhiteSpace(savedSeeker))
                SelectWorldCode(cbSeekerCategory, cbSeekerMap, savedSeeker);

            var savedTransport = get("host_transport");
            if (string.Equals(savedTransport, "lan", StringComparison.OrdinalIgnoreCase))
                cbHostTransport.SelectedIndex = 1;
            else
                cbHostTransport.SelectedIndex = 0;

            var savedPort = get("port");
            if (!string.IsNullOrWhiteSpace(savedPort)) tbPort.Text = savedPort;

            var savedRelay = get("relay_host");
            if (!string.IsNullOrWhiteSpace(savedRelay))
            {
                tbRelayHost.Text = savedRelay;
                tbBrowserRelay.Text = savedRelay;
                tgShowJoinAdvanced.Checked = true;
                tgShowHostAdvanced.Checked = true;
            }

            var savedRoom = get("room_code");
            if (!string.IsNullOrWhiteSpace(savedRoom) && PsyCoopCore.IsRoomCode(savedRoom))
                tbRoomCode.Text = savedRoom;

            var savedServer = get("server_name");
            if (!string.IsNullOrWhiteSpace(savedServer)) tbServerName.Text = savedServer;

            if (!string.IsNullOrWhiteSpace(initialJoin))
                tbJoinTarget.Text = PsyCoopCore.SanitizeIniValue(initialJoin, 160);
            else if (!string.IsNullOrWhiteSpace(get("join_target")))
                tbJoinTarget.Text = get("join_target");

            UpdateDirStatus();
            UpdateRelayVisibility();
            RefreshInviteCode();
        }

        void SaveCurrentPrefs()
        {
            if (!AutomaticChecks) return;
            var gm = cbMode.SelectedItem as ModeEntry ?? PsyCoopData.Modes[0];
            var wr = cbWorld.SelectedItem as WorldEntry ?? PsyCoopData.Worlds[0];
            var sm = cbSeekerMap.SelectedItem as WorldEntry ?? PsyCoopData.Worlds[0];
            var prefs = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase)
            {
                { "game_dir", tbGameDir.Text.Trim() },
                { "player_name", tbPlayerName.Text.Trim() },
                { "character", selectedCharacter != null ? selectedCharacter.Id : "raz" },
                { "portrait_size", slPortraitSize.Value.ToString(System.Globalization.CultureInfo.InvariantCulture) },
                { "show_radar", tgShowRadar.Checked ? "1" : "0" },
                { "compact_hud", tgCompactHud.Checked ? "1" : "0" },
                { "skip_intro", tgSkipIntro.Checked ? "1" : "0" },
                { "keep_cutscenes", tgKeepCutscenes.Checked ? "1" : "0" },
                { "free_roam_override", tgFreeRoam.Checked ? "1" : "0" },
                { "public_listing", tgPublicListing.Checked ? "1" : "0" },
                { "dedicated_host", tgDedicatedHost.Checked ? "1" : "0" },
                { "dedicated_server", tgDedicatedServer.Checked ? "1" : "0" },
                { "gamemode", gm.Id },
                { "start_level", wr.Code },
                { "seeker_start_map", sm.Code },
                { "host_transport", cbHostTransport.SelectedIndex == 1 ? "lan" : "online" },
                { "port", tbPort.Text.Trim() },
                { "relay_host", CustomServer() },
                { "room_code", tbRoomCode.Text.Trim() },
                { "server_name", tbServerName.Text.Trim() },
                { "join_target", tbJoinTarget.Text.Trim() },
            };
            PsyCoopCore.SaveLauncherPrefs(prefs);
        }

        void UpdateDirStatus()
        {
            var d = tbGameDir.Text.Trim();
            bool ready = PsyCoopCore.IsValidGameDir(d);
            sidebarGameStatus.Text = ready ? "Game Ready" : "Game Not Found";
            gameStatusBar.Visible = !ready;
            if (ready)
            {
                bool hasDll = File.Exists(Path.Combine(d, "dinput8.dll"));
                gameStatusBar.Severity = Severity.Success;
                gameStatusBar.Text = "Psychonauts ready: " + d + (hasDll ? " (dinput8.dll staged)" : " (dinput8.dll will stage on launch)");
                StartPortraitExtractionAsync(d);
            }
            else
            {
                gameStatusBar.Severity = Severity.Warning;
                gameStatusBar.Text = "Psychonauts.exe not found yet. Click Browse to locate your Steam or GOG install.";
            }
            UpdateProfileBars();
            ReflowHostPage();
        }

        static Image LoadPortraitBitmap(string path)
        {
            try
            {
                var bytes = File.ReadAllBytes(path);
                using (var ms = new MemoryStream(bytes))
                using (var tmp = Image.FromStream(ms))
                    return new Bitmap(tmp);
            }
            catch (Exception) { return null; }
        }

        void StartPortraitExtractionAsync(string gameDir)
        {
            if (string.IsNullOrWhiteSpace(gameDir) || !IsHandleCreated) return;
            if (string.Equals(lastExtractedGameDir, gameDir, StringComparison.OrdinalIgnoreCase)) return;
            lastExtractedGameDir = gameDir;

            Task.Factory.StartNew(() => PortraitExtractor.ExtractAll(gameDir)).ContinueWith(t =>
            {
                if (IsDisposed || t.IsFaulted || t.Result == null || t.Result.Count == 0) return;
                var loaded = new Dictionary<string, Image>(StringComparer.OrdinalIgnoreCase);
                foreach (var kv in t.Result)
                {
                    var img = LoadPortraitBitmap(kv.Value);
                    if (img != null) loaded[kv.Key] = img;
                }
                if (loaded.Count == 0 || IsDisposed) return;
                try
                {
                    BeginInvoke(new Action(() =>
                    {
                        if (IsDisposed) return;
                        foreach (var kv in loaded)
                            portraitImages[kv.Key] = kv.Value;
                        foreach (var card in charCards)
                        {
                            Image img;
                            if (portraitImages.TryGetValue(card.Entry.Id, out img))
                                card.SetPortrait(img);
                        }
                        UpdateProfileBars();
                    }));
                }
                catch (Exception) { }
            });
        }

        void SelectCharacter(CharacterEntry ch)
        {
            if (ch == null) return;
            selectedCharacter = ch;
            foreach (var card in charCards)
                card.Selected = card.Entry.Id == ch.Id;
            UpdateProfileBars();
            statusLabel.Text = "Character set to " + ch.DisplayName + " (" + ch.Role + ").";
        }

        void PickRandomCharacter()
        {
            var rng = new Random();
            var pool = PsyCoopData.Characters.Where(c => c.Id != selectedCharacter.Id).ToArray();
            var pick = pool.Length > 0 ? pool[rng.Next(pool.Length)] : PsyCoopData.Characters[0];
            SelectCharacter(pick);
        }

        void UpdateProfileBars()
        {
            Image img = null;
            if (selectedCharacter != null) portraitImages.TryGetValue(selectedCharacter.Id, out img);
            var pname = tbPlayerName != null ? tbPlayerName.Text : "Raz";
            if (hostProfileBar != null) hostProfileBar.UpdateProfile(pname, selectedCharacter, img);
            if (joinProfileBar != null) joinProfileBar.UpdateProfile(pname, selectedCharacter, img);
        }

        void FilterCharacters()
        {
            LayoutCharacterGrid();
        }

        void LayoutCharacterGrid()
        {
            if (charGridPanel == null) return;
            charGridPanel.BackColor = Theme.Window;
            var q = tbCharSearch != null ? (tbCharSearch.Text ?? "").Trim().ToLowerInvariant() : "";
            int pSize = slPortraitSize != null ? slPortraitSize.Value : 48;
            int availW = Math.Max(Theme.S(420), charGridPanel.Width);
            int gap = Theme.S(10);
            bool vertical = pSize >= 64;
            int minCardW = vertical ? Theme.S(Math.Max(156, pSize + 84)) : Theme.S(Math.Max(180, pSize + 150));
            int cols = Math.Max(2, Math.Min(4, (availW + gap) / (minCardW + gap)));
            int cardW = (availW - gap * (cols - 1)) / cols;
            int cardH = vertical ? Theme.S(pSize + 68) : Theme.S(Math.Max(60, pSize + 20));

            bool lockRedraw = charGridPanel.IsHandleCreated;
            if (lockRedraw)
                SendMessage(charGridPanel.Handle, WM_SETREDRAW, IntPtr.Zero, IntPtr.Zero);
            try
            {
                charGridPanel.SuspendLayout();
                int shown = 0;
                foreach (var card in charCards)
                {
                    card.BackColor = Theme.Window;
                    card.PortraitSize = pSize;
                    bool match = string.IsNullOrEmpty(q) || card.SearchKey.Contains(q);
                    card.Visible = match;
                    if (match)
                    {
                        int col = shown % cols;
                        int row = shown / cols;
                        card.Bounds = new Rectangle(col * (cardW + gap), row * (cardH + gap), cardW, cardH);
                        shown++;
                    }
                }
                int rows = shown > 0 ? (shown + cols - 1) / cols : 0;
                charGridPanel.Height = rows > 0 ? rows * (cardH + gap) + Theme.S(12) : Theme.S(12);
                charGridPanel.ResumeLayout(true);

                if (lblCharMatchCount != null)
                {
                    lblCharMatchCount.Text = shown + " of " + PsyCoopData.Characters.Length;
                    lblCharMatchCount.Visible = q.Length > 0;
                }
                if (lblCharEmpty != null)
                    lblCharEmpty.Visible = shown == 0;
            }
            finally
            {
                if (lockRedraw)
                {
                    SendMessage(charGridPanel.Handle, WM_SETREDRAW, (IntPtr)1, IntPtr.Zero);
                    charGridPanel.Invalidate(true);
                    charGridPanel.Update();
                }
            }
        }

        FluentButton resetSlot;

        static string SavePath(int index)
        {
            return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
                "psycoopdx", "saves", "slot" + index + ".psycoop");
        }

        internal static string SaveSummary(string path)
        {
            if (!File.Exists(path)) return "New Save";
            try
            {
                using (var reader = new StreamReader(path))
                {
                    if (reader.ReadLine() != "PSYCOOPSAVE1") return "Unknown save format";
                    string level = "CAMA";
                    int rank = 0;
                    for (int line = 0; line < 19; line++)
                    {
                        string text = reader.ReadLine();
                        if (text == null || !text.Contains("=")) break;
                        if (text.StartsWith("last_level=")) level = text.Substring(11).Trim();
                        if (text.StartsWith("psi_rank=")) int.TryParse(text.Substring(9), out rank);
                    }
                    var world = PsyCoopData.Worlds.FirstOrDefault(w => w.Code == level);
                    return (world == null ? level : world.Name) + " (Rank " + rank + ")";
                }
            }
            catch (IOException) { return "Save unavailable"; }
            catch (UnauthorizedAccessException) { return "Save unavailable"; }
        }

        void RefreshSaveSlots()
        {
            int selected = Math.Max(0, cbSaveSlot.SelectedIndex);
            cbSaveSlot.Items.Clear();
            cbSaveSlot.Items.Add("New Co-op Adventure (No Save Slot)");
            for (int i = 1; i <= 3; i++)
                cbSaveSlot.Items.Add("Slot " + i + " - " + (AutomaticChecks ? SaveSummary(SavePath(i)) : "New Save"));
            cbSaveSlot.SelectedIndex = selected;
            cbSaveSlot.Invalidate();
            UpdateSaveControls();
        }

        void UpdateSaveControls()
        {
            var mode = cbMode.SelectedItem as ModeEntry;
            cbSaveSlot.Enabled = mode != null && mode.Id == "coop";
            cbSaveSlot.Parent.Visible = cbSaveSlot.Enabled;
            resetSlot.Enabled = AutomaticChecks && cbSaveSlot.Enabled && cbSaveSlot.SelectedIndex > 0 &&
                File.Exists(SavePath(cbSaveSlot.SelectedIndex));
        }

        void ResetSaveSlot()
        {
            int index = cbSaveSlot.SelectedIndex;
            if (index < 1 || index > 3 || !resetSlot.Enabled) return;
            string path = SavePath(index);
            if (MessageBox.Show(this, "Reset slot " + index + "? The previous save will be kept as a backup in the saves folder.",
                "Reset Co-op Save", MessageBoxButtons.YesNo, MessageBoxIcon.Question, MessageBoxDefaultButton.Button2) != DialogResult.Yes) return;
            try
            {
                File.Move(path, path + "." + Guid.NewGuid().ToString("N") + ".bak");
            }
            catch (Exception ex) when (ex is IOException || ex is UnauthorizedAccessException)
            {
                MessageDialog.Show(this, ProductInfo.Name, ex.Message, Severity.Error);
            }
            RefreshSaveSlots();
        }

        static void PopulateWorldsForCategory(FluentCombo catCombo, FluentCombo worldCombo, int selectIndex)
        {
            if (catCombo == null || worldCombo == null) return;
            var cat = catCombo.SelectedItem as WorldCategory ?? PsyCoopData.WorldCategories[0];
            worldCombo.Items.Clear();
            foreach (var w in cat.Levels) worldCombo.Items.Add(w);
            worldCombo.SelectedIndex = Math.Max(0, Math.Min(cat.Levels.Length - 1, selectIndex));
            worldCombo.Invalidate();
        }

        static void SelectWorldCode(FluentCombo catCombo, FluentCombo worldCombo, string code)
        {
            var ci = PsyCoopData.FindWorldCategoryAndIndex(code);
            if (catCombo != null) catCombo.SelectedIndex = ci.Item1;
            PopulateWorldsForCategory(catCombo, worldCombo, ci.Item2);
        }

        void RefreshModeRuleSummary()
        {
            var mode = cbMode.SelectedItem as ModeEntry;
            if (mode == null || modeSummaryBar == null) return;
            string rules = PsyCoopData.ModeRulesPreview(mode.Id, slRoundTime?.Value ?? 180,
                slScoreGoal?.Value ?? 200, slHideTime?.Value ?? 20, slTagShield?.Value ?? 3);
            modeSummaryBar.Text = rules.Length == 0 ? mode.Summary : mode.Summary + "  " + rules;
        }

        void UpdatePartyRuleRows()
        {
            var mode = cbMode.SelectedItem as ModeEntry;
            if (mode == null || slScoreGoal == null) return;
            bool hide = mode.Id == "hide_and_seek";
            int gap = dpiScaled ? Theme.S(4) : 4;
            int y = gap * 3;
            Action<Control, bool> row = (control, visible) => {
                control.Visible = visible;
                if (!visible) return;
                control.Top = y;
                y += control.Height + gap;
            };
            Action<Control, Control> map = (caption, field) => {
                caption.Visible = hide;
                if (hide) caption.Top = y + gap;
                row(field, hide);
            };
            map(seekerCategoryCaption, cbSeekerCategory);
            map(seekerMapCaption, cbSeekerMap);
            row(slHideTime.Parent, hide);
            row(slRoundTime.Parent, PsyCoopData.UsesSharedRoundLength(mode.Id));
            row(slInitSeekers.Parent, hide || mode.Id == "infection" || mode.Id == "freeze_tag");
            row(tgCaughtJoinSeekers.Parent, hide);
            row(slTagShield.Parent, mode.Id == "tag");
            row(slScoreGoal.Parent, PsyCoopData.UsesSharedScoreGoal(mode.Id));
            partyRulesCard.Height = y + gap * 2;
            partyRulesCard.Visible = y > gap * 3;
            partyRulesHeading.Visible = y > gap * 3;
        }

        void UpdateModeSummary()
        {
            var m = cbMode.SelectedItem as ModeEntry;
            RefreshModeRuleSummary();
            UpdatePartyRuleRows();
            if (m != null && advancedCoopCard != null)
            {
                bool story = m.Id == "coop";
                tgShowAdvancedCoop.Parent.Visible = story;
                advancedCoopCard.Visible = story && tgShowAdvancedCoop.Checked;
                foreach (var rule in hostCommonRules) rule.Visible = !story || tgShowAdvancedCoop.Checked;
            }
            if (resetSlot != null) UpdateSaveControls();
            ReflowHostPage();
            if (cbWorldCategory != null && cbWorld != null && m != null)
            {
                bool isCoop = m.Id == "coop";
                bool freeRoam = tgFreeRoam != null && tgFreeRoam.Checked;
                if (m.Id == "boss_rush")
                {
                    SelectWorldCode(cbWorldCategory, cbWorld, "LLLL");
                    cbWorldCategory.Enabled = false;
                    cbWorld.Enabled = false;
                }
                else if (isCoop && !freeRoam)
                {
                    SelectWorldCode(cbWorldCategory, cbWorld, "CAMA");
                    cbWorldCategory.Enabled = false;
                    cbWorld.Enabled = false;
                }
                else
                {
                    cbWorldCategory.Enabled = true;
                    cbWorld.Enabled = true;
                }
            }
        }

        void UpdateRelayVisibility()
        {
            bool online = cbHostTransport.SelectedIndex == 0;
            if (lblPort != null) lblPort.Visible = !online;
            if (tbPort != null) tbPort.Visible = !online;
            if (cbHostTransport != null && netCard != null && lblPort != null)
            {
                int rightEdge = online
                    ? (netCard.Width - Theme.S(16))
                    : (lblPort.Left - Theme.S(16));
                cbHostTransport.Width = Math.Max(Theme.S(160), rightEdge - cbHostTransport.Left);
            }
            relayCard.Visible = online;
            if (hostAdvancedToggleRow != null) hostAdvancedToggleRow.Visible = online;
            if (hostCustomServerCard != null) hostCustomServerCard.Visible = online && tgShowHostAdvanced != null && tgShowHostAdvanced.Checked;
            ReflowHostPage();
            RefreshInviteCode();
        }

        bool IsLocalRelayRunning()
        {
            try { return localRelayProcess != null && !localRelayProcess.HasExited; }
            catch (Exception) { return false; }
        }

        // The server the player chose, or "" for the default one. The host and join boxes stay in sync.
        string CustomServer()
        {
            return tbBrowserRelay == null ? "" : tbBrowserRelay.Text.Trim();
        }

        bool IsCustomDirectoryActive()
        {
            return IsLocalRelayRunning() || CustomServer().Length > 0;
        }

        void AddUseDefaultButton(Surface card)
        {
            var reset = Theme.Button("Use Default").Fit(120);
            reset.Location = new Point(card.Width - reset.Width - 16, 60);
            reset.Anchor = AnchorStyles.Top | AnchorStyles.Right;
            reset.Click += (o, e) =>
            {
                tbRelayHost.Text = "";
                tbBrowserRelay.Text = "";
                SaveCurrentPrefs();
                statusLabel.Text = "Using the default PsyNet server.";
                RefreshOnlineLobbiesAsync();
            };
            card.Controls.Add(reset);
        }

        string ActiveDirectoryServer()
        {
            if (IsLocalRelayRunning()) return startedLocalRelayAddr;
            if (CustomServer().Length > 0) return CustomServer();
            return string.IsNullOrWhiteSpace(discoveredDirectory)
                ? PsyCoopCore.CommunityDirectoryFallback
                : discoveredDirectory;
        }

        void UpdateDirectoryNotes()
        {
            var dir = string.IsNullOrWhiteSpace(discoveredDirectory)
                ? PsyCoopCore.CommunityDirectoryFallback
                : discoveredDirectory;
            if (lHostRelayNote != null && !lHostRelayNote.IsDisposed)
                lHostRelayNote.Text = "Default: " + dir + " (leave blank to use)";
            if (lJoinRelayNote != null && !lJoinRelayNote.IsDisposed)
                lJoinRelayNote.Text = "Default: " + dir + " (leave blank to use)";
        }

        void RefreshInviteCode()
        {
            int port = PsyCoopCore.GetValidPort(tbPort.Text, 27777);
            if (cbHostTransport.SelectedIndex == 0)
            {
                var rc = (tbRoomCode.Text ?? "").Trim();
                if (!PsyCoopCore.IsRoomCode(rc))
                {
                    tbInviteCode.Text = "(enter valid Room Code)";
                }
                else if (IsCustomDirectoryActive())
                {
                    var hp = PsyCoopCore.ParseRelayHostPort(ActiveDirectoryServer(), 27779);
                    tbInviteCode.Text = hp != null ? (rc + "@" + hp.Item1 + ":" + hp.Item2) : rc;
                }
                else
                {
                    tbInviteCode.Text = rc;
                }
            }
            else
            {
                tbInviteCode.Text = PsyCoopCore.EncodeInviteCode(PsyCoopCore.GetLocalLanIp(), port);
            }
        }

        LaunchOptions CollectBaseOptions(string mode)
        {
            var ch = selectedCharacter ?? PsyCoopData.Characters[0];
            var gm = cbMode.SelectedItem as ModeEntry ?? PsyCoopData.Modes[0];
            var wr = cbWorld.SelectedItem as WorldEntry ?? PsyCoopData.Worlds[0];
            var sm = cbSeekerMap.SelectedItem as WorldEntry ?? PsyCoopData.Worlds[0];
            var startLvl = mode == "client"
                ? ""
                : (gm.Id == "boss_rush" ? "LLLL" : (gm.Id == "coop" && !tgFreeRoam.Checked ? "CAMA" : wr.Code));
            var slot = mode == "host" && gm.Id == "coop" && cbSaveSlot.SelectedIndex > 0
                ? "slot" + cbSaveSlot.SelectedIndex : "";
            return new LaunchOptions
            {
                GameDir = tbGameDir.Text.Trim(),
                Mode = mode,
                Port = PsyCoopCore.GetValidPort(tbPort.Text, 27777),
                PlayerName = tbPlayerName.Text.Trim(),
                Character = ch.Id,
                Gamemode = gm.Id,
                StartLevel = startLvl,
                SkipIntro = tgSkipIntro.Checked,
                KeepCutscenes = tgKeepCutscenes.Checked,
                ServerName = tbServerName.Text.Trim(),
                RelayOnly = tgRelayOnly.Checked,
                DedicatedHost = mode == "host" && (tgDedicatedHost.Checked || tgDedicatedServer.Checked),
                DedicatedServer = mode == "host" && tgDedicatedServer.Checked,
                PublicListing = tgPublicListing.Checked,
                UnlockAllPowers = tgUnlockPowers.Checked,
                UnlockAllItems = tgUnlockItems.Checked,
                PlayerCollision = tgPlayerCollision.Checked,
                FriendlyFire = tgFriendlyFire.Checked,
                EnemyDamagePct = slEnemyDmg.Value,
                EnemyHealthPct = slEnemyHp.Value,
                EnemySpeedPct = slEnemySpd.Value,
                GravityPct = slGravity.Value,
                PlayerSpeedPct = slPlayerSpd.Value,
                PlayerScalePct = slPlayerScale.Value,
                OneHitKo = tgOneHitKo.Checked,
                EnemiesAttack = tgEnemiesAttack.Checked,
                AttackPassiveAnimals = tgAttackPassive.Checked,
                PeacefulAggressiveAnimals = tgPeacefulAggressive.Checked,
                CoopRevive = tgCoopRevive.Checked,
                SharedHealing = tgSharedHealing.Checked,
                ShowRadar = tgShowRadar.Checked,
                CompactHud = tgCompactHud.Checked,
                HubWarpPortal = tgHubPortal.Checked,
                ShowStoryIntro = tgShowStoryIntro.Checked,
                FreeRoamOverride = tgFreeRoam.Checked,
                CoopSaveSlot = slot,
                HideTimeSec = slHideTime.Value,
                RoundTimeSec = slRoundTime.Value,
                CaughtJoinSeekers = tgCaughtJoinSeekers.Checked,
                InitialSeekers = slInitSeekers.Value,
                SeekerStartMap = sm.Code,
                TagShieldSec = slTagShield.Value,
                ScoreGoal = slScoreGoal.Value,
            };
        }

        // The starter's way in: start the game on its own multiplayer menu with the saved settings,
        // without showing this window. Returns why it couldn't, or null once the game is starting.
        // `joinInvite` is a psycoop:// link or invite from --join. The game joins it once its menu loads.
        public string StartInGameMenu(string joinInvite = null)
        {
            try
            {
                var discover = Task.Run(() => PsyCoopCore.DefaultDirectory());
                if (discover.Wait(TimeSpan.FromSeconds(6)) && !string.IsNullOrWhiteSpace(discover.Result))
                    discoveredDirectory = discover.Result;
            }
            catch (Exception) { }
            var opts = CollectBaseOptions("host");
            opts.Mode = "menu";
            opts.Password = tbHostPassword.Text;
            opts.JoinInvite = joinInvite ?? "";
            var hp = PsyCoopCore.ParseRelayHostPort(ActiveDirectoryServer(), 27779);
            if (hp != null)
            {
                opts.RelayHost = hp.Item1;
                opts.RelayPort = hp.Item2;
            }
            try
            {
                PsyCoopCore.Launch(opts);
                return null;
            }
            catch (Exception ex)
            {
                return ex.Message;
            }
        }

        // "menu" opens the game's brain menu instead, where the Host door uses these settings
        void LaunchHost(string mode = "host")
        {
            SaveCurrentPrefs();
            var opts = CollectBaseOptions("host");
            opts.Mode = mode;
            opts.Password = tbHostPassword.Text;
            if (cbHostTransport.SelectedIndex == 0)
            {
                var dirSpec = ActiveDirectoryServer();
                var hp = PsyCoopCore.ParseRelayHostPort(dirSpec, 27779);
                if (hp == null)
                {
                    MessageDialog.Show(this, ProductInfo.Name, PsyCoopCore.GetRelayError(dirSpec), Severity.Warning);
                    return;
                }
                opts.RelayHost = hp.Item1;
                opts.RelayPort = hp.Item2;
                opts.RoomCode = tbRoomCode.Text.Trim();
                if (!PsyCoopCore.IsRoomCode(opts.RoomCode))
                {
                    MessageDialog.Show(this, ProductInfo.Name, "Use 2-32 letters, digits, underscores or hyphens. Room codes cannot be all digits.", Severity.Warning);
                    return;
                }
            }
            else if (mode == "menu")
            {
                // No room, so the Host door starts as a local game. The Join door still needs the server.
                var hp = PsyCoopCore.ParseRelayHostPort(ActiveDirectoryServer(), 27779);
                if (hp != null)
                {
                    opts.RelayHost = hp.Item1;
                    opts.RelayPort = hp.Item2;
                }
            }
            TryLaunch(opts);
        }

        void JoinFromInput()
        {
            var raw = PsyCoopCore.SanitizeIniValue(PsyCoopCore.ExtractShareInvite(tbJoinTarget.Text), 160);
            if (string.IsNullOrWhiteSpace(raw))
            {
                MessageDialog.Show(this, ProductInfo.Name, "Enter a Room Code (e.g. CAMP-571), Invite Code (PSY-...), or Direct IP:Port.", Severity.Warning);
                return;
            }
            var opts = CollectBaseOptions("client");
            opts.Password = tbJoinPassword.Text;

            var online = PsyCoopCore.ResolveOnlineInvite(raw, ActiveDirectoryServer());
            if (online != null)
            {
                opts.RelayHost = online.Host;
                opts.RelayPort = online.Port;
                opts.RoomCode = online.RoomCode;
                opts.HostFingerprint = online.HostFingerprint;
                var lobby = onlineLobbies.Find(l =>
                    string.Equals(l.RoomCode, online.RoomCode, StringComparison.OrdinalIgnoreCase) &&
                    string.Equals(l.RelayHost, online.Host, StringComparison.OrdinalIgnoreCase) &&
                    l.RelayPort == online.Port);
                if (CanJoin(lobby) && ReadJoinPassword(opts, lobby)) TryLaunch(opts);
                return;
            }

            var direct = PsyCoopCore.DecodeInviteCode(raw) ?? PsyCoopCore.ParseRelayHostPort(raw, 27777);
            if (direct != null)
            {
                opts.HostIp = direct.Item1;
                opts.Port = direct.Item2;
                var lobby = lanLobbies.Find(l => l.HasPassword && l.Port == opts.Port &&
                    string.Equals(l.Ip, opts.HostIp, StringComparison.OrdinalIgnoreCase));
                if (ReadJoinPassword(opts, lobby)) TryLaunch(opts);
                return;
            }

            MessageDialog.Show(this, ProductInfo.Name, "Could not parse invite or host address: " + raw, Severity.Warning);
        }

        void JoinSelectedLanLobby()
        {
            if (lanList.SelectedIndex < 0 || lanList.SelectedIndex >= lanLobbies.Count) return;
            var lob = lanLobbies[lanList.SelectedIndex];
            var opts = CollectBaseOptions("client");
            opts.HostIp = lob.Ip;
            opts.Port = lob.Port;
            if (ReadJoinPassword(opts, lob)) TryLaunch(opts);
        }

        void JoinSelectedOnlineLobby()
        {
            if (onlineList.SelectedIndex < 0 || onlineList.SelectedIndex >= filteredOnlineLobbies.Count) return;
            var lob = filteredOnlineLobbies[onlineList.SelectedIndex];
            var opts = CollectBaseOptions("client");
            opts.RelayHost = lob.RelayHost;
            opts.RelayPort = lob.RelayPort;
            if (string.IsNullOrWhiteSpace(opts.RelayHost))
            {
                var hp = PsyCoopCore.ParseRelayHostPort(ActiveDirectoryServer(), 27779);
                if (hp != null)
                {
                    opts.RelayHost = hp.Item1;
                    opts.RelayPort = hp.Item2;
                }
            }
            opts.RoomCode = lob.RoomCode;
            if (CanJoin(lob) && ReadJoinPassword(opts, lob)) TryLaunch(opts);
        }

        bool CanJoin(LobbyEntry lobby)
        {
            if (lobby == null || lobby.Joinable) return true;
            MessageDialog.Show(this, ProductInfo.Name, "This room uses a different version of PsyCoopDX. You and the host both need the latest one.", Severity.Warning);
            return false;
        }

        bool ReadJoinPassword(LaunchOptions opts, LobbyEntry lobby)
        {
            if (lobby == null || !lobby.HasPassword || !string.IsNullOrWhiteSpace(opts.Password))
                return true;
            opts.Password = PromptPassword(lobby.ServerName);
            return !string.IsNullOrWhiteSpace(opts.Password);
        }

        string PromptPassword(string serverName)
        {
            using (var dlg = new Form
            {
                Text = "Lobby Password",
                FormBorderStyle = FormBorderStyle.FixedDialog,
                MaximizeBox = false,
                MinimizeBox = false,
                StartPosition = FormStartPosition.CenterParent,
                BackColor = Theme.Window,
                ForeColor = Theme.Text,
                Font = Theme.Body,
                ClientSize = new Size(Theme.S(380), Theme.S(155)),
            })
            {
                dlg.HandleCreated += (o, e) => Theme.StyleFrame(dlg);
                var lbl = Theme.Label("Enter password for " + serverName + ":", Theme.BodyStrong);
                lbl.Location = new Point(Theme.S(18), Theme.S(18));
                dlg.Controls.Add(lbl);
                var box = new TextField { Bounds = new Rectangle(Theme.S(18), Theme.S(48), Theme.S(344), Theme.S(32)) };
                box.Box.UseSystemPasswordChar = true;
                dlg.Controls.Add(box);
                var ok = Theme.Button("Join", true).Fit(96);
                ok.Size = new Size(Theme.S(ok.Width), Theme.S(ok.Height));
                ok.Location = new Point(Theme.S(362) - ok.Width, Theme.S(102));
                ok.Enabled = false;
                box.Box.TextChanged += (o, e) => ok.Enabled = !string.IsNullOrWhiteSpace(box.Text);
                ok.Click += (o, e) => dlg.DialogResult = DialogResult.OK;
                var cancel = Theme.Button("Cancel").Fit(96);
                cancel.Size = new Size(Theme.S(cancel.Width), Theme.S(cancel.Height));
                cancel.Location = new Point(ok.Left - Theme.S(8) - cancel.Width, Theme.S(102));
                cancel.Click += (o, e) => dlg.DialogResult = DialogResult.Cancel;
                dlg.Controls.AddRange(new Control[] { cancel, ok });
                dlg.KeyPreview = true;
                dlg.KeyDown += (o, e) =>
                {
                    if (e.KeyCode == Keys.Escape) cancel.PerformClick();
                    else if (e.KeyCode == Keys.Enter && box.Box.Focused) ok.PerformClick();
                    else return;
                    e.SuppressKeyPress = true;
                };
                dlg.Shown += (o, e) => box.Box.Focus();
                return dlg.ShowDialog(this) == DialogResult.OK ? box.Text : null;
            }
        }

        void TryLaunch(LaunchOptions opts)
        {
            try
            {
                PsyCoopCore.Launch(opts);
                statusLabel.Text = opts.Mode == "menu"
                    ? "Launched Psychonauts. Walk to a door in the main menu to host or join."
                    : "Launched Psychonauts (" + opts.Mode + ").";
                UpdateDirStatus();
            }
            catch (Exception ex)
            {
                MessageDialog.Show(this, ProductInfo.Name, ex.Message, Severity.Error);
            }
        }

        void StartLanWatcher()
        {
            if (lanWatcher != null) return;
            lanStatusBar.Severity = Severity.Info;
            lanStatusBar.Text = "Listening automatically for LAN games on UDP 27778...";
            lanWatcher = new PsyCoopCore.LanLobbyWatcher(list =>
            {
                if (IsDisposed) return;
                try { BeginInvoke(new Action(() => ApplyLanLobbies(list))); }
                catch (Exception) { }
            });
            lanWatcher.Start();
        }

        void ApplyLanLobbies(List<LobbyEntry> list)
        {
            if (IsDisposed) return;
            string prevKey = null;
            if (lanList.SelectedIndex >= 0 && lanList.SelectedIndex < lanLobbies.Count)
            {
                var sel = lanLobbies[lanList.SelectedIndex];
                prevKey = sel.Ip + ":" + sel.Port;
            }
            lanLobbies = list ?? new List<LobbyEntry>();
            var rendered = new List<string>(lanLobbies.Count);
            int restoreIdx = -1;
            for (int i = 0; i < lanLobbies.Count; i++)
            {
                var l = lanLobbies[i];
                var lockTag = l.HasPassword ? " [Locked]" : "";
                rendered.Add(l.ServerName + lockTag + "  |  " + l.Mode + " (" + l.Level + ")  |  " + l.Players + "  |  " + l.Ip + ":" + l.Port);
                if (prevKey != null && (l.Ip + ":" + l.Port) == prevKey) restoreIdx = i;
            }
            bool diff = lanList.Items.Count != rendered.Count;
            if (!diff)
            {
                for (int i = 0; i < rendered.Count; i++)
                {
                    if (!string.Equals(lanList.Items[i] as string, rendered[i], StringComparison.Ordinal))
                    {
                        diff = true;
                        break;
                    }
                }
            }
            if (diff)
            {
                lanList.BeginUpdate();
                lanList.Items.Clear();
                foreach (var row in rendered) lanList.Items.Add(row);
                if (restoreIdx >= 0 && restoreIdx < lanList.Items.Count) lanList.SelectedIndex = restoreIdx;
                lanList.EndUpdate();
            }
            lanStatusBar.Severity = lanLobbies.Count > 0 ? Severity.Success : Severity.Info;
            lanStatusBar.Text = lanLobbies.Count > 0
                ? "Choose a lobby to join."
                : "No local lobbies found. Ask a friend to host on your network.";
            UpdateJoinResultsVisibility();
        }

        void PingRelayAsync()
        {
            var spec = ActiveDirectoryServer();
            bool isCustom = IsCustomDirectoryActive();
            relayStatusBar.Severity = Severity.Info;
            relayStatusBar.Text = isCustom
                ? "Pinging custom PsyNet server (" + spec + ")..."
                : "Pinging PsyNet Community Directory (" + spec + ")...";
            Task.Factory.StartNew(() => PsyCoopCore.PingRelayServer(spec)).ContinueWith(t =>
            {
                if (IsDisposed) return;
                BeginInvoke(new Action(() =>
                {
                    var res = t.IsFaulted ? new RelayQueryResult { Message = "Ping failed." } : t.Result;
                    relayStatusBar.Severity = res.Reachable ? Severity.Success : Severity.Warning;
                    if (res.Reachable)
                        relayStatusBar.Text = res.Message;
                    else if (!isCustom)
                        relayStatusBar.Text = "Could not reach PsyNet Community Directory (" + spec + "). Click Refresh to retry.";
                    else if (PsyCoopCore.ParseRelayHostPort(spec, 27779) == null)
                        relayStatusBar.Text = res.Message;
                    else
                        relayStatusBar.Text = "Could not reach custom PsyNet server (" + spec + "). Check the address or click Refresh to retry.";
                }));
            });
        }

        void RefreshOnlineLobbiesAsync()
        {
            var spec = ActiveDirectoryServer();
            bool isCustom = IsCustomDirectoryActive();
            int seq = ++onlineQuerySeq;
            onlineSpec = spec;
            relayStatusBar.Severity = Severity.Info;
            relayStatusBar.Text = isCustom
                ? "Loading lobbies from custom PsyNet server (" + spec + ")..."
                : "Connecting to PsyNet Community Directory (" + spec + ")...";
            Task.Factory.StartNew(() => PsyCoopCore.QueryRelayLobbies(spec)).ContinueWith(t =>
            {
                if (IsDisposed) return;
                BeginInvoke(new Action(() =>
                {
                    if (seq != onlineQuerySeq) return;
                    onlineAnsweredSeq = seq;
                    if (ActiveDirectoryServer() != spec) return;
                    ApplyOnlineLobbies(t.IsFaulted ? new RelayQueryResult { Message = "Query failed." } : t.Result, spec, isCustom);
                }));
            });
        }

        void ApplyOnlineLobbies(RelayQueryResult res, string spec, bool isCustom)
        {
            onlineReachable = res.Reachable;
            onlineMisses = 0;
            relayStatusBar.Severity = res.Reachable ? Severity.Success : Severity.Warning;
            if (res.Reachable)
                relayStatusBar.Text = res.Message;
            else if (!isCustom)
                relayStatusBar.Text = "Could not reach PsyNet Community Directory (" + spec + "). Click Refresh to retry.";
            else if (PsyCoopCore.ParseRelayHostPort(spec, 27779) == null)
                relayStatusBar.Text = res.Message;
            else
                relayStatusBar.Text = "Could not reach custom PsyNet server (" + spec + "). Check the address or click Refresh to retry.";
            onlineLobbies = res.Lobbies;
            RenderOnlineLobbies();
        }

        // Keeps the open Online list current, without touching anything that hasn't changed.
        void PollOnlineLobbies()
        {
            onlineTicks++;
            if (onlinePolling || onlineAnsweredSeq != onlineQuerySeq || joinLocal || currentPage != 0 || !Visible || WindowState == FormWindowState.Minimized) return;
            // Slower while another window is in front
            if (ActiveForm != this && onlineTicks % 3 != 0) return;
            var spec = ActiveDirectoryServer();
            // A different address may still be half typed. It's used once the player refreshes.
            if (spec != onlineSpec || PsyCoopCore.ParseRelayHostPort(spec, 27779) == null) return;
            bool isCustom = IsCustomDirectoryActive();
            int seq = onlineQuerySeq;
            onlinePolling = true;
            Task.Factory.StartNew(() => PsyCoopCore.QueryRelayLobbies(spec)).ContinueWith(t =>
            {
                if (IsDisposed) return;
                BeginInvoke(new Action(() =>
                {
                    onlinePolling = false;
                    if (t.IsFaulted || seq != onlineQuerySeq || ActiveDirectoryServer() != spec) return;
                    var res = t.Result;
                    if (res.Reachable)
                    {
                        onlineMisses = 0;
                        if (onlineReachable && res.Lobbies.Select(LobbyKey).SequenceEqual(onlineLobbies.Select(LobbyKey))) return;
                    }
                    else if (!onlineReachable || ++onlineMisses < 3)
                        return; // one lost reply doesn't mean the server is down
                    ApplyOnlineLobbies(res, spec, isCustom);
                }));
            });
        }

        static string LobbyKey(LobbyEntry l)
        {
            return string.Join("|", l.RoomCode, l.ServerName, l.Host, l.Mode, l.Level, l.Players, l.HasPassword, l.Joinable, l.Ip, l.Port);
        }

        void RenderOnlineLobbies()
        {
            var q = (tbOnlineSearch.Text ?? "").Trim().ToLowerInvariant();
            filteredOnlineLobbies = onlineLobbies
                .Where(l => string.IsNullOrEmpty(q) || l.ServerName.ToLowerInvariant().Contains(q) ||
                            l.Host.ToLowerInvariant().Contains(q) || l.Mode.ToLowerInvariant().Contains(q) ||
                            l.RoomCode.ToLowerInvariant().Contains(q) || l.Level.ToLowerInvariant().Contains(q))
                .ToList();
            var selected = onlineList.SelectedIndex >= 0 && onlineList.SelectedIndex < shownRoomCodes.Count ? shownRoomCodes[onlineList.SelectedIndex] : null;
            int top = onlineList.TopIndex;
            shownRoomCodes = filteredOnlineLobbies.Select(l => l.RoomCode).ToList();
            onlineList.BeginUpdate();
            onlineList.Items.Clear();
            foreach (var l in filteredOnlineLobbies)
            {
                var lockTag = l.HasPassword ? " [Locked]" : "";
                onlineList.Items.Add(l.ServerName + lockTag + "  |  " + l.RoomCode + "  |  " + l.Mode + " (" + l.Level + ")  |  " + l.Players + "  |  Host: " + l.Host + (l.Joinable ? "" : "  |  Other Version"));
            }
            onlineList.SelectedIndex = selected == null ? -1 : shownRoomCodes.IndexOf(selected);
            if (top > 0 && onlineList.Items.Count > 0) onlineList.TopIndex = Math.Min(top, onlineList.Items.Count - 1);
            onlineList.EndUpdate();
            if (q.Length > 0 && onlineLobbies.Count > 0)
                relayStatusBar.Text = filteredOnlineLobbies.Count == 0 ? "No lobbies match the filter." : "Choose a lobby to join.";
            UpdateJoinResultsVisibility();
        }

        void UpdateLocalRelayButtons()
        {
            bool running = false;
            try { running = localRelayProcess != null && !localRelayProcess.HasExited; }
            catch (Exception) { running = false; }
            var label = running ? "Stop Local Relay" : "Start Local Relay";
            if (btnHostLocalRelay != null && !btnHostLocalRelay.IsDisposed) btnHostLocalRelay.Text = label;
            if (btnBrowserLocalRelay != null && !btnBrowserLocalRelay.IsDisposed) btnBrowserLocalRelay.Text = label;
        }

        void StopLocalRelay(bool updateUi = true)
        {
            if (localRelayProcess != null)
            {
                try
                {
                    if (!localRelayProcess.HasExited) localRelayProcess.Kill();
                }
                catch (Exception) { }
                try { localRelayProcess.Dispose(); } catch (Exception) { }
                localRelayProcess = null;
            }
            if (updateUi && !IsDisposed)
            {
                UpdateLocalRelayButtons();
                RefreshInviteCode();
                statusLabel.Text = "Stopped local PsyNet relay.";
            }
        }

        void ToggleLocalRelay()
        {
            bool running = false;
            try { running = localRelayProcess != null && !localRelayProcess.HasExited; }
            catch (Exception) { running = false; }
            if (running)
            {
                StopLocalRelay(true);
                return;
            }

            var exe = Path.Combine(PsyCoopCore.AppDir, "psycoop_relay.exe");
            if (!File.Exists(exe))
            {
                MessageDialog.Show(this, ProductInfo.Name, "psycoop_relay.exe was not found next to PsyCoopDX.exe.", Severity.Error);
                return;
            }
            try
            {
                var proc = new Process();
                proc.StartInfo = new ProcessStartInfo(exe, "27779")
                {
                    WorkingDirectory = PsyCoopCore.AppDir,
                    UseShellExecute = false,
                    CreateNoWindow = true,
                };
                proc.EnableRaisingEvents = true;
                proc.Exited += (o, e) =>
                {
                    if (!IsDisposed)
                    {
                        try { BeginInvoke(new Action(() => { UpdateLocalRelayButtons(); RefreshInviteCode(); })); }
                        catch (Exception) { }
                    }
                };
                proc.Start();
                localRelayProcess = proc;

                var ip = PsyCoopCore.GetLocalLanIp();
                if (string.IsNullOrWhiteSpace(ip)) ip = "127.0.0.1";
                var addr = ip + ":27779";
                startedLocalRelayAddr = addr;
                if (tgShowJoinAdvanced != null && !tgShowJoinAdvanced.Checked)
                    tgShowJoinAdvanced.Checked = true;
                if (tgShowHostAdvanced != null && !tgShowHostAdvanced.Checked)
                    tgShowHostAdvanced.Checked = true;
                RefreshInviteCode();
                UpdateLocalRelayButtons();
                statusLabel.Text = "Local PsyNet relay running on " + addr + " (UDP 27779).";
            }
            catch (Exception ex)
            {
                MessageDialog.Show(this, ProductInfo.Name, "Could not start psycoop_relay.exe: " + ex.Message, Severity.Error);
            }
        }

        void RemoveModFromGame()
        {
            var d = tbGameDir.Text.Trim();
            if (!Directory.Exists(d))
            {
                MessageDialog.Show(this, ProductInfo.Name, "Choose your Psychonauts folder first.", Severity.Warning);
                return;
            }
            if (!MessageDialog.Ask(this, ProductInfo.Name, "Remove dinput8.dll, psycoopdx.ini, and psycoopdx.log from:\n" + d + "\n\nThis restores vanilla single-player Psychonauts without uninstalling PsyCoopDX.", Severity.Info, "Remove Mod"))
                return;
            try
            {
                int count = PsyCoopCore.RemoveModFromGameDir(d);
                UpdateDirStatus();
                statusLabel.Text = "Removed " + count + " mod file(s) from game folder.";
                MessageDialog.Show(this, ProductInfo.Name, "Removed " + count + " mod file(s) from the Psychonauts folder.", Severity.Success);
            }
            catch (Exception ex)
            {
                MessageDialog.Show(this, ProductInfo.Name, ex.Message, Severity.Error);
            }
        }

        void CheckUpdatesAsync(bool manual)
        {
            if (manual) statusLabel.Text = "Checking for updates...";
            Task.Factory.StartNew(() => PsyCoopCore.CheckForUpdate()).ContinueWith(t =>
            {
                if (IsDisposed) return;
                BeginInvoke(new Action(() =>
                {
                    if (t.IsFaulted)
                    {
                        if (manual) statusLabel.Text = "Update check failed.";
                        return;
                    }
                    var upd = t.Result;
                    if (upd != null)
                    {
                        pendingUpdate = upd;
                        updateBar.Text = ProductInfo.Name + " " + upd.Tag + " is available.";
                        btnInstallUpdate.Text = upd.CanSelfInstall ? "Update Now" : "View Release";
                        updateBar.Visible = true;
                        ReflowJoinPage();
                        if (manual)
                        {
                            var ans = MessageDialog.Choose(this, ProductInfo.Name,
                                ProductInfo.Name + " " + upd.Tag + " is available (current: v" + ProductInfo.Version + ").",
                                Severity.Info, upd.CanSelfInstall ? "Install Update" : "Open Releases", upd.CanSelfInstall ? "View Release" : null);
                            if (ans == DialogResult.OK) InstallUpdate();
                            else if (ans == DialogResult.No) OpenReleasePage();
                        }
                    }
                    else if (manual)
                    {
                        statusLabel.Text = "You are up to date (v" + ProductInfo.Version + ").";
                        MessageDialog.Show(this, ProductInfo.Name, "PsyCoopDX v" + ProductInfo.Version + " is up to date.", Severity.Success);
                    }
                }));
            });
        }

        void OpenReleasePage()
        {
            var url = pendingUpdate != null && !string.IsNullOrEmpty(pendingUpdate.HtmlUrl) ? pendingUpdate.HtmlUrl : ProductInfo.RepoUrl + "/releases";
            if (url.StartsWith("https://github.com/coreydwillis/psycoopdx/releases", StringComparison.OrdinalIgnoreCase))
            {
                try { using (Process.Start(new ProcessStartInfo(url) { UseShellExecute = true })) { } }
                catch (Exception) { }
            }
        }

        void InstallUpdate()
        {
            if (pendingUpdate == null) return;
            if (!pendingUpdate.CanSelfInstall) { OpenReleasePage(); return; }
            btnInstallUpdate.Enabled = false;
            btnInstallUpdate.Text = "Downloading...";
            statusLabel.Text = "Downloading " + pendingUpdate.Tag + " installer...";
            var upd = pendingUpdate;
            Task.Factory.StartNew(() => PsyCoopCore.DownloadAndRunUpdate(upd)).ContinueWith(t =>
            {
                if (IsDisposed) return;
                BeginInvoke(new Action(() =>
                {
                    if (t.IsFaulted)
                    {
                        btnInstallUpdate.Enabled = true;
                        btnInstallUpdate.Text = "Retry";
                        var msg = t.Exception != null && t.Exception.InnerException != null ? t.Exception.InnerException.Message : "Update failed.";
                        statusLabel.Text = msg;
                        MessageDialog.Show(this, ProductInfo.Name, msg, Severity.Error);
                        return;
                    }
                    Close();
                }));
            });
        }

        public void SaveSnapshots(string folder)
        {
            Directory.CreateDirectory(folder);
            var mode = Theme.Dark ? "dark" : "light";
            relayStatusBar.Text = "No public lobbies are active. Enter a room code or host a game.";
            lanStatusBar.Text = "No local lobbies found. Ask a friend to host on your network.";
            for (int i = 0; i < pages.Count; i++)
            {
                ShowPage(i);
                SavePageSnapshot(folder, pageNames[i], mode);
                if (i == 2)
                {
                    var profile = pages[i];
                    profile.AutoScrollPosition = new Point(0, profile.DisplayRectangle.Height);
                    SavePageSnapshot(folder, "roster-end", mode);
                    profile.AutoScrollPosition = Point.Empty;
                }
                if (i != 0) continue;
                SelectJoinTab(true);
                SavePageSnapshot(folder, "join-local", mode);
                SelectJoinTab(false);
            }
        }

        void SavePageSnapshot(string folder, string pageName, string mode)
        {
            for (int n = 0; n < 6; n++) { Application.DoEvents(); System.Threading.Thread.Sleep(50); }
            using (var bmp = new Bitmap(Width, Height))
            {
                DrawToBitmap(bmp, new Rectangle(Point.Empty, Size));
                bmp.Save(Path.Combine(folder, "launcher-" + pageName + "-" + mode + ".png"), System.Drawing.Imaging.ImageFormat.Png);
            }
        }

        // A friend's Discord Join or Invite to Join button opens their room here
        void StartDiscordJoin()
        {
            DiscordJoin.RegisterLaunchHandler();
            discordJoin = DiscordJoin.Start(invite =>
            {
                if (IsDisposed) return;
                try { BeginInvoke((Action)(() => OnDiscordJoin(invite))); }
                catch (InvalidOperationException) { }
            });
        }

        void OnDiscordJoin(string invite)
        {
            if (WindowState == FormWindowState.Minimized) WindowState = FormWindowState.Normal;
            Activate();
            ShowPage(0);
            tbJoinTarget.Text = PsyCoopCore.SanitizeIniValue(invite, 160);
            statusLabel.Text = "Joining your friend's room from Discord…";
            JoinFromInput();
        }

        protected override void OnFormClosed(FormClosedEventArgs e)
        {
            if (discordJoin != null) { discordJoin.Stop(); discordJoin = null; }
            if (AutomaticChecks) SaveCurrentPrefs();
            if (onlineTimer != null) { onlineTimer.Stop(); onlineTimer.Dispose(); onlineTimer = null; }
            if (portraitLayoutTimer != null)
            {
                portraitLayoutTimer.Stop();
                portraitLayoutTimer.Dispose();
                portraitLayoutTimer = null;
            }
            if (lanWatcher != null) { lanWatcher.Stop(); lanWatcher = null; }
            StopLocalRelay(false);
            Theme.Changed -= OnThemeChanged;
            base.OnFormClosed(e);
        }
    }
}
