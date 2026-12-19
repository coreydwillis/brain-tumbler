using Microsoft.Win32;
using System.Diagnostics;
using System.IO;
using System.Text.Json;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;

namespace PsychonautsLauncher;

public partial class MainWindow : Window
{
    private static readonly (int Width, int Height)[] Presets =
    [
        (1280, 720),
        (1280, 800),
        (1920, 1080),
        (2560, 1440),
        (3840, 2160),
    ];

    private static readonly Dictionary<string, string> ModernKbPreset = new()
    {
        ["MoveForward"] = "W", ["MoveBackward"] = "S", ["MoveLeft"] = "A", ["MoveRight"] = "D",
        ["Jump"] = "Spacebar", ["Attack"] = "LeftMouse", ["Use"] = "E", ["Cancel"] = "C",
        ["LockOn/Float"] = "LShift", ["FirstPerson"] = "V",
        ["PsiPower1"] = "RightMouse", ["PsiPower2"] = "Q", ["PsiPower3"] = "F",
        ["InventoryMenu"] = "1", ["PsiPowersMenu"] = "2", ["Stats"] = "Tab", ["Journal"] = "Escape",
    };

    private static readonly Dictionary<string, string> ClassicKbPreset = new()
    {
        ["MoveForward"] = "W", ["MoveBackward"] = "S", ["MoveLeft"] = "A", ["MoveRight"] = "D",
        ["Jump"] = "Spacebar", ["Attack"] = "LeftMouse", ["Use"] = "F", ["Cancel"] = "X",
        ["LockOn/Float"] = "LShift", ["FirstPerson"] = "Z",
        ["PsiPower1"] = "RightMouse", ["PsiPower2"] = "Q", ["PsiPower3"] = "E",
        ["InventoryMenu"] = "1", ["PsiPowersMenu"] = "2", ["Stats"] = "Tab", ["Journal"] = "Escape",
    };

    private static readonly Dictionary<string, string> EsdfKbPreset = new()
    {
        ["MoveForward"] = "E", ["MoveBackward"] = "D", ["MoveLeft"] = "S", ["MoveRight"] = "F",
        ["Jump"] = "Spacebar", ["Attack"] = "LeftMouse", ["Use"] = "R", ["Cancel"] = "C",
        ["LockOn/Float"] = "LShift", ["FirstPerson"] = "V",
        ["PsiPower1"] = "RightMouse", ["PsiPower2"] = "W", ["PsiPower3"] = "G",
        ["InventoryMenu"] = "1", ["PsiPowersMenu"] = "2", ["Stats"] = "Tab", ["Journal"] = "Escape",
    };

    private static readonly Dictionary<string, string> ModernGpPreset = new()
    {
        ["MoveForward"] = "Up", ["MoveBackward"] = "Down", ["MoveLeft"] = "Left", ["MoveRight"] = "Right",
        ["Jump"] = "Joy1", ["Attack"] = "Joy3", ["Use"] = "Joy4", ["Cancel"] = "Joy2",
        ["LockOn/Float"] = "Joy5", ["FirstPerson"] = "Joy10",
        ["PsiPower1"] = "Joy6", ["PsiPower2"] = "DPadUp", ["PsiPower3"] = "DPadDown",
        ["InventoryMenu"] = "DPadLeft", ["PsiPowersMenu"] = "DPadRight",
        ["Stats"] = "Joy7", ["Journal"] = "Joy8",
    };

    private static readonly Dictionary<string, string> ClassicGpPreset = new()
    {
        ["MoveForward"] = "Up", ["MoveBackward"] = "Down", ["MoveLeft"] = "Left", ["MoveRight"] = "Right",
        ["Jump"] = "Joy2", ["Attack"] = "Joy1", ["Use"] = "Joy4", ["Cancel"] = "Joy3",
        ["LockOn/Float"] = "Joy5", ["FirstPerson"] = "Joy12",
        ["PsiPower1"] = "Joy6", ["PsiPower2"] = "Joy7", ["PsiPower3"] = "Joy8",
        ["InventoryMenu"] = "DPadLeft", ["PsiPowersMenu"] = "DPadRight",
        ["Stats"] = "Joy11", ["Journal"] = "Joy9",
    };

    private bool _loading = true;
    private string? _pendingUpdateJson;
    private bool _canSelfInstallUpdate;
    private string? _pendingUpdateUrl;

    private readonly List<(string Key, string Label)> _actions = [];
    private readonly List<(string Token, string Label)> _kbOptions = [];
    private readonly List<(string Token, string Label)> _gpOptions = [];
    private readonly Dictionary<string, string> _kbBindings = new(ClassicKbPreset);
    private readonly Dictionary<string, string> _gpBindings = new(ModernGpPreset);
    private readonly Dictionary<string, ComboBox> _kbCombos = new();
    private readonly Dictionary<string, ComboBox> _gpCombos = new();

    public MainWindow()
    {
        InitializeComponent();
        Loaded += async (_, _) =>
        {
            await LoadAsync();
            _ = CheckUpdatesAsync(manual: false);
        };
        Activated += async (_, _) =>
        {
            if (!_loading)
            {
                await SyncProfilesAsync(showStatus: false);
            }
        };
    }

    private static string ResolveCorePath()
    {
        var bundled = Path.Combine(AppContext.BaseDirectory, "core");
        if (Directory.Exists(bundled)) return bundled;
        return Path.GetFullPath(Path.Combine(AppContext.BaseDirectory, "..", "..", "..", "..", ".."));
    }

    private static async Task<JsonElement> RunBridgeAsync(params string[] args)
    {
        var psi = new ProcessStartInfo
        {
            FileName = "python",
            RedirectStandardOutput = true,
            RedirectStandardError = true,
            UseShellExecute = false,
            CreateNoWindow = true,
        };
        psi.ArgumentList.Add("-m");
        psi.ArgumentList.Add("psychonauts_launcher.core.cli_bridge");
        foreach (var a in args) psi.ArgumentList.Add(a);
        psi.Environment["PYTHONPATH"] = ResolveCorePath();
        psi.Environment["PSYCHONAUTS_LAUNCHER_APP_DIR"] = AppContext.BaseDirectory;

        using var proc = Process.Start(psi) ?? throw new InvalidOperationException("Python not found.");
        var stdout = await proc.StandardOutput.ReadToEndAsync();
        await proc.WaitForExitAsync();

        var doc = JsonDocument.Parse(stdout);
        if (!doc.RootElement.GetProperty("ok").GetBoolean())
            throw new InvalidOperationException(doc.RootElement.GetProperty("error").GetString() ?? "Bridge failed");
        return doc.RootElement.GetProperty("data").Clone();
    }

    private void BuildBindingRowsIfNeeded()
    {
        if (_kbCombos.Count > 0 || _actions.Count == 0) return;

        KeyboardBindingsPanel.Children.Clear();
        GamepadBindingsPanel.Children.Clear();

        foreach (var (actKey, actLabel) in _actions)
        {
            var kbRow = new DockPanel { Margin = new Thickness(0, 0, 0, 6) };
            var kbCombo = new ComboBox { Width = 230, Tag = actKey };
            foreach (var (_, lbl) in _kbOptions) kbCombo.Items.Add(lbl);
            kbCombo.SelectionChanged += KbBindingCombo_SelectionChanged;
            DockPanel.SetDock(kbCombo, Dock.Right);
            kbRow.Children.Add(kbCombo);
            kbRow.Children.Add(new TextBlock { Text = actLabel, VerticalAlignment = VerticalAlignment.Center });
            KeyboardBindingsPanel.Children.Add(kbRow);
            _kbCombos[actKey] = kbCombo;

            var gpRow = new DockPanel { Margin = new Thickness(0, 0, 0, 6) };
            var gpCombo = new ComboBox { Width = 230, Tag = actKey };
            foreach (var (_, lbl) in _gpOptions) gpCombo.Items.Add(lbl);
            gpCombo.SelectionChanged += GpBindingCombo_SelectionChanged;
            DockPanel.SetDock(gpCombo, Dock.Right);
            gpRow.Children.Add(gpCombo);
            gpRow.Children.Add(new TextBlock { Text = actLabel, VerticalAlignment = VerticalAlignment.Center });
            GamepadBindingsPanel.Children.Add(gpRow);
            _gpCombos[actKey] = gpCombo;
        }
    }

    private void SyncBindingCombos()
    {
        foreach (var (actKey, combo) in _kbCombos)
        {
            var tok = _kbBindings.TryGetValue(actKey, out var v) ? v : "";
            var idx = _kbOptions.FindIndex(o => string.Equals(o.Token, tok, StringComparison.OrdinalIgnoreCase));
            combo.SelectedIndex = idx >= 0 ? idx : 0;
        }
        foreach (var (actKey, combo) in _gpCombos)
        {
            var tok = _gpBindings.TryGetValue(actKey, out var v) ? v : "";
            var idx = _gpOptions.FindIndex(o => string.Equals(o.Token, tok, StringComparison.OrdinalIgnoreCase));
            combo.SelectedIndex = idx >= 0 ? idx : 0;
        }
    }

    private async void KbBindingCombo_SelectionChanged(object sender, SelectionChangedEventArgs e)
    {
        if (_loading || sender is not ComboBox combo || combo.Tag is not string actKey) return;
        var idx = combo.SelectedIndex;
        if (idx < 0 || idx >= _kbOptions.Count) return;
        await ApplyBindingWithSwapAsync(actKey, _kbOptions[idx].Token, isGamepad: false);
    }

    private async void GpBindingCombo_SelectionChanged(object sender, SelectionChangedEventArgs e)
    {
        if (_loading || sender is not ComboBox combo || combo.Tag is not string actKey) return;
        var idx = combo.SelectedIndex;
        if (idx < 0 || idx >= _gpOptions.Count) return;
        await ApplyBindingWithSwapAsync(actKey, _gpOptions[idx].Token, isGamepad: true);
    }

    private async Task ApplyBindingWithSwapAsync(string action, string newToken, bool isGamepad)
    {
        var map = isGamepad ? _gpBindings : _kbBindings;
        var oldToken = map.TryGetValue(action, out var cur) ? cur : "";
        if (string.Equals(oldToken, newToken, StringComparison.OrdinalIgnoreCase)) return;

        string? swappedWith = null;
        foreach (var kv in map.ToList())
        {
            if (kv.Key != action && string.Equals(kv.Value, newToken, StringComparison.OrdinalIgnoreCase))
            {
                map[kv.Key] = oldToken;
                swappedWith = kv.Key;
                break;
            }
        }
        map[action] = newToken;

        _loading = true;
        try { SyncBindingCombos(); }
        finally { _loading = false; }

        try
        {
            await SaveAsync();
            if (swappedWith != null)
            {
                var otherLbl = _actions.FirstOrDefault(a => a.Key == swappedWith).Label ?? swappedWith;
                StatusText.Text = $"Swapped binding with {otherLbl}.";
            }
        }
        catch (Exception ex) { StatusText.Text = ex.Message; }
    }

    private async Task LoadAsync()
    {
        _loading = true;
        try
        {
            var data = await RunBridgeAsync("load");
            var s = data.GetProperty("settings");
            var w = s.GetProperty("screen_width").GetInt32();
            var h = s.GetProperty("screen_height").GetInt32();
            WidthBox.Text = w.ToString();
            HeightBox.Text = h.ToString();

            var presetIdx = Presets.Length;
            for (var i = 0; i < Presets.Length; i++)
            {
                if (Presets[i].Width == w && Presets[i].Height == h)
                {
                    presetIdx = i;
                    break;
                }
            }
            ResolutionCombo.SelectedIndex = presetIdx;
            CustomResolutionPanel.Visibility = presetIdx == Presets.Length ? Visibility.Visible : Visibility.Collapsed;

            FullscreenCheck.IsChecked = s.GetProperty("fullscreen").GetBoolean();
            VSyncCheck.IsChecked = s.GetProperty("vsync").GetBoolean();
            FsaaCheck.IsChecked = s.GetProperty("fsaa").GetBoolean();
            FsfxCheck.IsChecked = s.GetProperty("fsfx").GetBoolean();
            ShadingCheck.IsChecked = s.GetProperty("advanced_shading").GetBoolean();
            ShadowsCheck.IsChecked = s.GetProperty("shadows").GetBoolean();
            GammaSlider.Value = s.GetProperty("gamma_correction").GetDouble();
            GammaValueText.Text = $"{GammaSlider.Value:0.00}";

            if (data.TryGetProperty("control_catalog", out var cat))
            {
                _actions.Clear();
                foreach (var item in cat.GetProperty("actions").EnumerateArray())
                    _actions.Add((item.GetProperty("key").GetString() ?? "", item.GetProperty("label").GetString() ?? ""));
                _kbOptions.Clear();
                foreach (var item in cat.GetProperty("keyboard_options").EnumerateArray())
                    _kbOptions.Add((item.GetProperty("token").GetString() ?? "", item.GetProperty("label").GetString() ?? ""));
                _gpOptions.Clear();
                foreach (var item in cat.GetProperty("gamepad_options").EnumerateArray())
                    _gpOptions.Add((item.GetProperty("token").GetString() ?? "", item.GetProperty("label").GetString() ?? ""));
                BuildBindingRowsIfNeeded();
            }

            if (data.TryGetProperty("fixes", out var f))
            {
                if (f.TryGetProperty("fix_controller_spin", out var cs)) ControllerSpinCheck.IsChecked = cs.GetBoolean();
                if (f.TryGetProperty("windows_high_dpi_fix", out var hd)) WinHighDpiCheck.IsChecked = hd.GetBoolean();
                if (f.TryGetProperty("windows_compat_mode", out var cm)) WinCompatCheck.IsChecked = cm.GetBoolean();
                if (f.TryGetProperty("windows_limit_cpu_cores", out var cc)) WinCpuLimitCheck.IsChecked = cc.GetBoolean();
            }

            if (data.TryGetProperty("controls", out var c))
            {
                CamHorizCombo.SelectedIndex = c.GetProperty("modern_cam_horiz").GetBoolean() ? 0 : 1;
                CamVertCombo.SelectedIndex = c.GetProperty("modern_cam_vert").GetBoolean() ? 0 : 1;
                FpVertCombo.SelectedIndex = c.GetProperty("invert_fp_vert").GetBoolean() ? 1 : 0;
                AutoCenterCamCheck.IsChecked = c.GetProperty("auto_center_camera").GetBoolean();
                AutoLevelCamCheck.IsChecked = c.GetProperty("auto_level_camera_pitch").GetBoolean();
                RumbleCheck.IsChecked = c.GetProperty("enable_rumble").GetBoolean();
                MouseSensSlider.Value = c.GetProperty("mouse_sensitivity").GetDouble();
                MouseSensValueText.Text = $"{MouseSensSlider.Value:0.00}";
                DeadzoneSlider.Value = c.GetProperty("joystick_deadzone").GetDouble();
                DeadzoneValueText.Text = $"{DeadzoneSlider.Value:0.00}";

                if (c.TryGetProperty("keyboard_bindings", out var kbb))
                {
                    foreach (var prop in kbb.EnumerateObject())
                        _kbBindings[prop.Name] = prop.Value.GetString() ?? "";
                }
                if (c.TryGetProperty("gamepad_bindings", out var gpb))
                {
                    foreach (var prop in gpb.EnumerateObject())
                        _gpBindings[prop.Name] = prop.Value.GetString() ?? "";
                }
                SyncBindingCombos();
            }

            var cfg = data.GetProperty("config");
            if (cfg.TryGetProperty("game_dir", out var gd)) GameDirBox.Text = gd.GetString() ?? "";
            if (cfg.TryGetProperty("extra_args", out var ea)) ArgsBox.Text = ea.GetString() ?? "";

            var validGame = data.TryGetProperty("valid_game", out var vg) && vg.GetBoolean();
            var profilesFound = data.TryGetProperty("profiles_found", out var pf) ? pf.GetInt32() : 0;
            UpdateStatusPills(validGame, profilesFound);
            UpdateProfilesSummary(data, profilesFound);
        }
        catch (Exception ex)
        {
            StatusText.Text = ex.Message;
        }
        finally
        {
            _loading = false;
        }
    }

    private async Task SaveAsync()
    {
        var modernHoriz = CamHorizCombo.SelectedIndex != 1;
        var modernVert = CamVertCombo.SelectedIndex != 1;
        var invertFp = FpVertCombo.SelectedIndex == 1;
        var autoCenter = AutoCenterCamCheck.IsChecked == true;

        var payload = new
        {
            screen_width = int.TryParse(WidthBox.Text, out var w) ? w : 1920,
            screen_height = int.TryParse(HeightBox.Text, out var h) ? h : 1080,
            fullscreen = FullscreenCheck.IsChecked == true,
            vsync = VSyncCheck.IsChecked == true,
            fsaa = FsaaCheck.IsChecked == true,
            fsfx = FsfxCheck.IsChecked == true,
            advanced_shading = ShadingCheck.IsChecked == true,
            shadows = ShadowsCheck.IsChecked == true,
            gamma_correction = GammaSlider.Value,
            game_dir = GameDirBox.Text,
            extra_args = ArgsBox.Text,
            fixes = new
            {
                uninvert_camera = modernHoriz && modernVert && !invertFp,
                fix_controller_spin = ControllerSpinCheck.IsChecked == true,
                disable_smart_camera = !autoCenter,
                windows_high_dpi_fix = WinHighDpiCheck.IsChecked == true,
                windows_compat_mode = WinCompatCheck.IsChecked == true,
                windows_limit_cpu_cores = WinCpuLimitCheck.IsChecked == true,
            },
            controls = new
            {
                modern_cam_horiz = modernHoriz,
                modern_cam_vert = modernVert,
                invert_fp_vert = invertFp,
                auto_center_camera = autoCenter,
                auto_level_camera_pitch = AutoLevelCamCheck.IsChecked == true,
                enable_rumble = RumbleCheck.IsChecked == true,
                mouse_sensitivity = MouseSensSlider.Value,
                joystick_deadzone = DeadzoneSlider.Value,
                keyboard_bindings = _kbBindings,
                gamepad_bindings = _gpBindings,
            },
        };
        var res = await RunBridgeAsync("save", JsonSerializer.Serialize(payload));
        var validGame = res.TryGetProperty("valid_game", out var vg) && vg.GetBoolean();
        var profilesFound = res.TryGetProperty("profiles_found", out var pf) ? pf.GetInt32() : 0;
        UpdateStatusPills(validGame, profilesFound);
        UpdateProfilesSummary(res, profilesFound);
        StatusText.Text = "";
    }

    private void UpdateProfilesSummary(JsonElement payload, int profilesFound)
    {
        var names = new List<string>();
        if (payload.TryGetProperty("profile_names", out var arr) && arr.ValueKind == JsonValueKind.Array)
        {
            foreach (var item in arr.EnumerateArray())
            {
                var s = item.GetString();
                if (!string.IsNullOrWhiteSpace(s)) names.Add(s);
            }
        }
        if (names.Count == 0 && profilesFound == 0)
        {
            ProfilesTitleText.Text = "No save profiles found yet";
            ProfilesListText.Text = "Create a profile in-game and the launcher will auto-sync your controls to it.";
        }
        else
        {
            var count = names.Count > 0 ? names.Count : profilesFound;
            ProfilesTitleText.Text = $"Auto-synced to {count} profile{(count == 1 ? "" : "s")}";
            ProfilesListText.Text = names.Count > 0
                ? string.Join(", ", names)
                : $"{count} profile file{(count == 1 ? "" : "s")} detected.";
        }
    }

    private async Task SyncProfilesAsync(bool showStatus)
    {
        try
        {
            var res = await RunBridgeAsync("apply-fixes");
            var total = res.TryGetProperty("total", out var t) ? t.GetInt32() : 0;
            var modified = res.TryGetProperty("modified", out var m) ? m.GetInt32() : 0;
            ProfilesPillText.Text = total > 0
                ? $"{total} Profile{(total == 1 ? "" : "s")} Synced"
                : "Auto-Sync Ready";
            UpdateProfilesSummary(res, total);
            if (showStatus)
            {
                if (total == 0)
                    StatusText.Text = "No save profiles found yet. Launch Psychonauts and create a profile first.";
                else if (modified > 0)
                    StatusText.Text = $"Synced controls to {modified} of {total} profile{(total == 1 ? "" : "s")}.";
                else
                    StatusText.Text = $"All {total} profile{(total == 1 ? "" : "s")} are already up to date.";
            }
        }
        catch (Exception ex)
        {
            if (showStatus) StatusText.Text = ex.Message;
        }
    }

    private async void SyncProfiles_Click(object sender, RoutedEventArgs e)
    {
        await SyncProfilesAsync(showStatus: true);
    }

    private void UpdateStatusPills(bool validGame, int profilesFound)
    {
        PlayButton.IsEnabled = validGame;
        if (validGame)
        {
            GamePillText.Text = "Game Ready";
            GamePillText.Foreground = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#1E7E34"));
            GamePillBorder.Background = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#E6F4EA"));
        }
        else
        {
            GamePillText.Text = "Select Game Folder";
            GamePillText.Foreground = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#9A5B00"));
            GamePillBorder.Background = new SolidColorBrush((Color)ColorConverter.ConvertFromString("#FFF4E5"));
        }
        ProfilesPillText.Text = profilesFound > 0
            ? $"{profilesFound} Profile{(profilesFound == 1 ? "" : "s")} Synced"
            : "Auto-Sync Ready";
    }

    private async void ResolutionCombo_SelectionChanged(object sender, SelectionChangedEventArgs e)
    {
        if (_loading) return;
        var idx = ResolutionCombo.SelectedIndex;
        var isCustom = idx < 0 || idx >= Presets.Length;
        CustomResolutionPanel.Visibility = isCustom ? Visibility.Visible : Visibility.Collapsed;
        if (!isCustom)
        {
            _loading = true;
            WidthBox.Text = Presets[idx].Width.ToString();
            HeightBox.Text = Presets[idx].Height.ToString();
            _loading = false;
        }
        try { await SaveAsync(); }
        catch (Exception ex) { StatusText.Text = ex.Message; }
    }

    private async void ControlSelectionChanged(object sender, SelectionChangedEventArgs e)
    {
        if (_loading) return;
        try { await SaveAsync(); }
        catch (Exception ex) { StatusText.Text = ex.Message; }
    }

    private async void SettingChanged(object sender, RoutedEventArgs e)
    {
        if (_loading) return;
        try { await SaveAsync(); }
        catch (Exception ex) { StatusText.Text = ex.Message; }
    }

    private async void GammaSlider_ValueChanged(object sender, RoutedPropertyChangedEventArgs<double> e)
    {
        if (GammaValueText != null) GammaValueText.Text = $"{GammaSlider.Value:0.00}";
        if (_loading) return;
        try { await SaveAsync(); }
        catch (Exception ex) { StatusText.Text = ex.Message; }
    }

    private async void MouseSensSlider_ValueChanged(object sender, RoutedPropertyChangedEventArgs<double> e)
    {
        if (MouseSensValueText != null) MouseSensValueText.Text = $"{MouseSensSlider.Value:0.00}";
        if (_loading) return;
        try { await SaveAsync(); }
        catch (Exception ex) { StatusText.Text = ex.Message; }
    }

    private async void DeadzoneSlider_ValueChanged(object sender, RoutedPropertyChangedEventArgs<double> e)
    {
        if (DeadzoneValueText != null) DeadzoneValueText.Text = $"{DeadzoneSlider.Value:0.00}";
        if (_loading) return;
        try { await SaveAsync(); }
        catch (Exception ex) { StatusText.Text = ex.Message; }
    }

    private async Task ApplyPresetDictAsync(Dictionary<string, string> preset, bool isGamepad, string label)
    {
        var target = isGamepad ? _gpBindings : _kbBindings;
        foreach (var kv in preset) target[kv.Key] = kv.Value;
        _loading = true;
        try { SyncBindingCombos(); }
        finally { _loading = false; }
        try
        {
            await SaveAsync();
            StatusText.Text = label;
        }
        catch (Exception ex) { StatusText.Text = ex.Message; }
    }

    private async void KbPresetModern_Click(object sender, RoutedEventArgs e) =>
        await ApplyPresetDictAsync(ModernKbPreset, false, "Applied Modern PC preset.");

    private async void KbPresetClassic_Click(object sender, RoutedEventArgs e) =>
        await ApplyPresetDictAsync(ClassicKbPreset, false, "Applied Classic PC preset.");

    private async void KbPresetEsdf_Click(object sender, RoutedEventArgs e) =>
        await ApplyPresetDictAsync(EsdfKbPreset, false, "Applied ESDF preset.");

    private async void GpPresetModern_Click(object sender, RoutedEventArgs e) =>
        await ApplyPresetDictAsync(ModernGpPreset, true, "Applied Modern Controller preset.");

    private async void GpPresetClassic_Click(object sender, RoutedEventArgs e) =>
        await ApplyPresetDictAsync(ClassicGpPreset, true, "Applied Classic Gamepad preset.");

    private async void PlayButton_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            await SaveAsync();
            await RunBridgeAsync("play");
            StatusText.Text = "Launching Psychonauts…";
        }
        catch (Exception ex)
        {
            MessageBox.Show(ex.Message, "Could Not Launch", MessageBoxButton.OK, MessageBoxImage.Warning);
        }
    }

    private void BrowseGameDir_Click(object sender, RoutedEventArgs e)
    {
        var dlg = new OpenFolderDialog { Title = "Choose Psychonauts Install Folder" };
        if (dlg.ShowDialog() == true && !string.IsNullOrEmpty(dlg.FolderName))
        {
            GameDirBox.Text = dlg.FolderName;
        }
    }

    private async void DefaultsButton_Click(object sender, RoutedEventArgs e)
    {
        _loading = true;
        ResolutionCombo.SelectedIndex = 2;
        CustomResolutionPanel.Visibility = Visibility.Collapsed;
        WidthBox.Text = "1920";
        HeightBox.Text = "1080";
        FullscreenCheck.IsChecked = true;
        VSyncCheck.IsChecked = false;
        ShadowsCheck.IsChecked = true;
        FsaaCheck.IsChecked = true;
        FsfxCheck.IsChecked = true;
        ShadingCheck.IsChecked = true;
        GammaSlider.Value = 1.0;
        GammaValueText.Text = "1.00";

        CamHorizCombo.SelectedIndex = 0;
        CamVertCombo.SelectedIndex = 0;
        FpVertCombo.SelectedIndex = 0;
        AutoCenterCamCheck.IsChecked = false;
        AutoLevelCamCheck.IsChecked = true;
        RumbleCheck.IsChecked = true;
        ControllerSpinCheck.IsChecked = true;
        MouseSensSlider.Value = 0.50;
        MouseSensValueText.Text = "0.50";
        DeadzoneSlider.Value = 0.15;
        DeadzoneValueText.Text = "0.15";
        foreach (var kv in ModernKbPreset) _kbBindings[kv.Key] = kv.Value;
        foreach (var kv in ModernGpPreset) _gpBindings[kv.Key] = kv.Value;
        SyncBindingCombos();

        WinHighDpiCheck.IsChecked = true;
        WinCompatCheck.IsChecked = false;
        WinCpuLimitCheck.IsChecked = false;
        _loading = false;
        try
        {
            await SaveAsync();
            StatusText.Text = "Restored recommended defaults.";
        }
        catch (Exception ex)
        {
            StatusText.Text = ex.Message;
        }
    }

    private async Task CheckUpdatesAsync(bool manual)
    {
        try
        {
            var data = await RunBridgeAsync("check-update");
            if (data.TryGetProperty("available", out var avail) && avail.GetBoolean())
            {
                var tag = data.TryGetProperty("tag", out var t) ? t.GetString() ?? "" : "";
                _pendingUpdateJson = data.GetRawText();
                _canSelfInstallUpdate = data.TryGetProperty("can_self_install", out var c) && c.GetBoolean();
                _pendingUpdateUrl = data.TryGetProperty("html_url", out var u) ? u.GetString() : null;
                UpdateBannerText.Text = $"Psychonauts Launcher {tag} is available.";
                UpdateButton.Content = _canSelfInstallUpdate ? "Update Now" : "View Release";
                UpdateBanner.Visibility = Visibility.Visible;
            }
            else
            {
                UpdateBanner.Visibility = Visibility.Collapsed;
                if (manual) StatusText.Text = "Psychonauts Launcher is up to date.";
            }
        }
        catch (Exception ex)
        {
            if (manual) StatusText.Text = $"Update check failed: {ex.Message}";
        }
    }

    private async void CheckUpdatesButton_Click(object sender, RoutedEventArgs e)
    {
        await CheckUpdatesAsync(manual: true);
    }

    private async void UpdateButton_Click(object sender, RoutedEventArgs e)
    {
        if (string.IsNullOrEmpty(_pendingUpdateJson)) return;
        if (!_canSelfInstallUpdate)
        {
            if (!string.IsNullOrEmpty(_pendingUpdateUrl))
                Process.Start(new ProcessStartInfo(_pendingUpdateUrl) { UseShellExecute = true });
            return;
        }
        try
        {
            UpdateButton.IsEnabled = false;
            UpdateButton.Content = "Updating…";
            StatusText.Text = "Downloading and installing update…";
            var res = await RunBridgeAsync("install-update", _pendingUpdateJson);
            StatusText.Text = res.TryGetProperty("message", out var m) ? m.GetString() ?? "Updated." : "Updated.";
            Application.Current.Shutdown();
        }
        catch (Exception ex)
        {
            UpdateButton.IsEnabled = true;
            UpdateButton.Content = "Retry";
            StatusText.Text = $"Update failed: {ex.Message}";
        }
    }
}
