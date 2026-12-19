using Microsoft.Win32;
using System.Diagnostics;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
using System.Windows.Threading;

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

    private static readonly string[] FogModes = ["default", "far", "minimal", "off"];
    private static readonly int[] AfLevels = [0, 2, 4, 8, 16];
    private static readonly int[] MsaaLevels = [0, 2, 4, 8];
    private static readonly double[] SharpnessLevels = [0.0, -0.5, -1.0];
    private static readonly int[] BlurLevels = [1, 2, 4, 8];
    private static readonly int[] ShadowResLevels = [1, 2, 4, 8];

    private bool _loading = true;
    private ReleaseUpdateInfo? _pendingUpdate;
    private readonly DispatcherTimer _saveDebounceTimer;

    private readonly Dictionary<string, string> _kbBindings = new(WindowsLauncherCore.ClassicKbPreset);
    private readonly Dictionary<string, string> _gpBindings = new(WindowsLauncherCore.ModernGpPreset);
    private readonly Dictionary<string, ComboBox> _kbCombos = new();
    private readonly Dictionary<string, ComboBox> _gpCombos = new();

    public MainWindow()
    {
        InitializeComponent();

        _saveDebounceTimer = new DispatcherTimer { Interval = TimeSpan.FromMilliseconds(150) };
        _saveDebounceTimer.Tick += (_, _) =>
        {
            _saveDebounceTimer.Stop();
            SaveImmediate();
        };

        Loaded += (_, _) =>
        {
            LoadState();
            _ = CheckUpdatesAsync(manual: false);
        };
        Activated += (_, _) =>
        {
            if (!_loading)
            {
                SyncProfiles(showStatus: false);
            }
        };
    }

    private void BuildBindingRowsIfNeeded()
    {
        if (_kbCombos.Count > 0) return;

        KeyboardBindingsPanel.Children.Clear();
        GamepadBindingsPanel.Children.Clear();

        foreach (var (actKey, actLabel) in WindowsLauncherCore.InputActions)
        {
            var kbRow = new DockPanel { Margin = new Thickness(0, 0, 0, 6) };
            var kbCombo = new ComboBox { Width = 230, Tag = actKey };
            foreach (var (_, lbl) in WindowsLauncherCore.KeyboardOptions) kbCombo.Items.Add(lbl);
            kbCombo.SelectionChanged += KbBindingCombo_SelectionChanged;
            DockPanel.SetDock(kbCombo, Dock.Right);
            kbRow.Children.Add(kbCombo);
            kbRow.Children.Add(new TextBlock { Text = actLabel, VerticalAlignment = VerticalAlignment.Center });
            KeyboardBindingsPanel.Children.Add(kbRow);
            _kbCombos[actKey] = kbCombo;

            var gpRow = new DockPanel { Margin = new Thickness(0, 0, 0, 6) };
            var gpCombo = new ComboBox { Width = 230, Tag = actKey };
            foreach (var (_, lbl) in WindowsLauncherCore.GamepadOptions) gpCombo.Items.Add(lbl);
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
            var idx = Array.FindIndex(WindowsLauncherCore.KeyboardOptions, o =>
                string.Equals(o.Token, tok, StringComparison.OrdinalIgnoreCase));
            combo.SelectedIndex = idx >= 0 ? idx : 0;
        }
        foreach (var (actKey, combo) in _gpCombos)
        {
            var tok = _gpBindings.TryGetValue(actKey, out var v) ? v : "";
            var idx = Array.FindIndex(WindowsLauncherCore.GamepadOptions, o =>
                string.Equals(o.Token, tok, StringComparison.OrdinalIgnoreCase));
            combo.SelectedIndex = idx >= 0 ? idx : 0;
        }
    }

    private void KbBindingCombo_SelectionChanged(object sender, SelectionChangedEventArgs e)
    {
        if (_loading || sender is not ComboBox combo || combo.Tag is not string actKey) return;
        var idx = combo.SelectedIndex;
        if (idx < 0 || idx >= WindowsLauncherCore.KeyboardOptions.Length) return;
        ApplyBindingWithSwap(actKey, WindowsLauncherCore.KeyboardOptions[idx].Token, isGamepad: false);
    }

    private void GpBindingCombo_SelectionChanged(object sender, SelectionChangedEventArgs e)
    {
        if (_loading || sender is not ComboBox combo || combo.Tag is not string actKey) return;
        var idx = combo.SelectedIndex;
        if (idx < 0 || idx >= WindowsLauncherCore.GamepadOptions.Length) return;
        ApplyBindingWithSwap(actKey, WindowsLauncherCore.GamepadOptions[idx].Token, isGamepad: true);
    }

    private void ApplyBindingWithSwap(string action, string newToken, bool isGamepad)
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

        SaveImmediate();
        if (swappedWith != null)
        {
            var otherLbl = WindowsLauncherCore.InputActions.FirstOrDefault(a => a.Key == swappedWith).Label ?? swappedWith;
            StatusText.Text = $"Swapped binding with {otherLbl}.";
        }
    }

    private void LoadState()
    {
        _loading = true;
        try
        {
            BuildBindingRowsIfNeeded();
            var loaded = WindowsLauncherCore.LoadAll();
            var s = loaded.Settings;

            WidthBox.Text = s.ScreenWidth.ToString();
            HeightBox.Text = s.ScreenHeight.ToString();
            var presetIdx = Presets.Length;
            for (var i = 0; i < Presets.Length; i++)
            {
                if (Presets[i].Width == s.ScreenWidth && Presets[i].Height == s.ScreenHeight)
                {
                    presetIdx = i;
                    break;
                }
            }
            ResolutionCombo.SelectedIndex = presetIdx;
            CustomResolutionPanel.Visibility = presetIdx == Presets.Length ? Visibility.Visible : Visibility.Collapsed;

            FullscreenCheck.IsChecked = s.Fullscreen;
            VSyncCheck.IsChecked = s.VSync;
            FsaaCheck.IsChecked = s.Fsaa;
            FsfxCheck.IsChecked = s.Fsfx;
            ShadingCheck.IsChecked = s.AdvancedShading;
            ShadowsCheck.IsChecked = s.Shadows;
            GammaSlider.Value = s.GammaCorrection;
            GammaValueText.Text = $"{GammaSlider.Value:0.00}";

            var eg = loaded.EnhancedGraphics;
            DrawDistSlider.Value = eg.DrawDistanceScale;
            DrawDistValueText.Text = $"{eg.DrawDistanceScale:0.0}x";
            FogCombo.SelectedIndex = Math.Max(0, Array.IndexOf(FogModes, eg.FogMode));
            AfCombo.SelectedIndex = Math.Max(0, Array.IndexOf(AfLevels, eg.AnisotropicFiltering));
            MsaaCombo.SelectedIndex = Math.Max(0, Array.IndexOf(MsaaLevels, eg.MsaaSamples));
            SharpnessCombo.SelectedIndex = Enumerable.Range(0, SharpnessLevels.Length)
                .MinBy(i => Math.Abs(SharpnessLevels[i] - eg.TextureLodBias));
            FovSlider.Value = eg.FovOverride == 0 ? 74 : Math.Clamp(eg.FovOverride, 75, 120);
            FovValueText.Text = eg.FovOverride == 0 ? "Default" : $"{eg.FovOverride}°";
            BlurQualityCombo.SelectedIndex = Math.Max(0, Array.IndexOf(BlurLevels, eg.BlurQuality));
            ShadowResCombo.SelectedIndex = Math.Max(0, Array.IndexOf(ShadowResLevels, eg.ShadowResolution));
            AlphaToCovCheck.IsChecked = eg.AlphaToCoverage;
            TrilinearCheck.IsChecked = eg.TrilinearFiltering;

            var f = loaded.Fixes;
            ControllerSpinCheck.IsChecked = f.FixControllerSpin;
            WinHighDpiCheck.IsChecked = f.WindowsHighDpiFix;
            WinCompatCheck.IsChecked = f.WindowsCompatMode;
            WinCpuLimitCheck.IsChecked = f.WindowsLimitCpuCores;

            var c = loaded.Controls;
            CamHorizCombo.SelectedIndex = c.ModernCamHoriz ? 0 : 1;
            CamVertCombo.SelectedIndex = c.ModernCamVert ? 0 : 1;
            FpVertCombo.SelectedIndex = c.InvertFpVert ? 1 : 0;
            AutoCenterCamCheck.IsChecked = c.AutoCenterCamera;
            AutoLevelCamCheck.IsChecked = c.AutoLevelCameraPitch;
            RumbleCheck.IsChecked = c.EnableRumble;
            MouseSensSlider.Value = c.MouseSensitivity;
            MouseSensValueText.Text = $"{MouseSensSlider.Value:0.00}";
            DeadzoneSlider.Value = c.JoystickDeadzone;
            DeadzoneValueText.Text = $"{DeadzoneSlider.Value:0.00}";

            foreach (var kv in c.KeyboardBindings) _kbBindings[kv.Key] = kv.Value;
            foreach (var kv in c.GamepadBindings) _gpBindings[kv.Key] = kv.Value;
            SyncBindingCombos();

            GameDirBox.Text = loaded.GameDir;
            ArgsBox.Text = loaded.ExtraArgs;

            UpdateStatusPills(loaded.ValidGame, loaded.ProfilesFound, !eg.IsDefault);
            UpdateProfilesSummary(loaded.ProfileNames, loaded.ProfilesFound);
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

    private (DisplaySettingsData Settings, ModernizationFixesData Fixes, ControlSettingsData Controls, EnhancedGraphicsData Enh) ReadUiState()
    {
        var modernHoriz = CamHorizCombo.SelectedIndex != 1;
        var modernVert = CamVertCombo.SelectedIndex != 1;
        var invertFp = FpVertCombo.SelectedIndex == 1;
        var autoCenter = AutoCenterCamCheck.IsChecked == true;
        var fovRaw = (int)Math.Round(FovSlider.Value);

        var settings = new DisplaySettingsData
        {
            ScreenWidth = int.TryParse(WidthBox.Text, out var w) ? Math.Clamp(w, 640, 7680) : 1920,
            ScreenHeight = int.TryParse(HeightBox.Text, out var h) ? Math.Clamp(h, 480, 4320) : 1080,
            Fullscreen = FullscreenCheck.IsChecked == true,
            VSync = VSyncCheck.IsChecked == true,
            Fsaa = FsaaCheck.IsChecked == true,
            Fsfx = FsfxCheck.IsChecked == true,
            AdvancedShading = ShadingCheck.IsChecked == true,
            Shadows = ShadowsCheck.IsChecked == true,
            GammaCorrection = GammaSlider.Value,
        };

        var fixes = new ModernizationFixesData
        {
            UninvertCamera = modernHoriz && modernVert && !invertFp,
            FixControllerSpin = ControllerSpinCheck.IsChecked == true,
            DisableSmartCamera = !autoCenter,
            WindowsHighDpiFix = WinHighDpiCheck.IsChecked == true,
            WindowsCompatMode = WinCompatCheck.IsChecked == true,
            WindowsLimitCpuCores = WinCpuLimitCheck.IsChecked == true,
        };

        var controls = new ControlSettingsData
        {
            ModernCamHoriz = modernHoriz,
            ModernCamVert = modernVert,
            InvertFpVert = invertFp,
            AutoCenterCamera = autoCenter,
            AutoLevelCameraPitch = AutoLevelCamCheck.IsChecked == true,
            EnableRumble = RumbleCheck.IsChecked == true,
            MouseSensitivity = MouseSensSlider.Value,
            JoystickDeadzone = DeadzoneSlider.Value,
            KeyboardBindings = new Dictionary<string, string>(_kbBindings),
            GamepadBindings = new Dictionary<string, string>(_gpBindings),
        };

        var enh = new EnhancedGraphicsData
        {
            DrawDistanceScale = Math.Round(DrawDistSlider.Value * 2.0) / 2.0,
            FogMode = FogModes[Math.Clamp(FogCombo.SelectedIndex, 0, FogModes.Length - 1)],
            AnisotropicFiltering = AfLevels[Math.Clamp(AfCombo.SelectedIndex, 0, AfLevels.Length - 1)],
            MsaaSamples = MsaaLevels[Math.Clamp(MsaaCombo.SelectedIndex, 0, MsaaLevels.Length - 1)],
            TextureLodBias = SharpnessLevels[Math.Clamp(SharpnessCombo.SelectedIndex, 0, SharpnessLevels.Length - 1)],
            FovOverride = fovRaw <= 74 ? 0 : fovRaw,
            BlurQuality = BlurLevels[Math.Clamp(BlurQualityCombo.SelectedIndex, 0, BlurLevels.Length - 1)],
            ShadowResolution = ShadowResLevels[Math.Clamp(ShadowResCombo.SelectedIndex, 0, ShadowResLevels.Length - 1)],
            AlphaToCoverage = AlphaToCovCheck.IsChecked == true,
            TrilinearFiltering = TrilinearCheck.IsChecked == true,
        };

        return (settings, fixes, controls, enh);
    }

    private void ScheduleDebouncedSave()
    {
        if (_loading) return;
        _saveDebounceTimer.Stop();
        _saveDebounceTimer.Start();
    }

    private void SaveImmediate()
    {
        if (_loading) return;
        _saveDebounceTimer.Stop();
        try
        {
            var (settings, fixes, controls, enh) = ReadUiState();
            var (validGame, profilesFound, names) = WindowsLauncherCore.SaveAll(
                settings, fixes, controls, enh, GameDirBox.Text, ArgsBox.Text);
            UpdateStatusPills(validGame, profilesFound, !enh.IsDefault);
            UpdateProfilesSummary(names, profilesFound);
            StatusText.Text = "";
        }
        catch (Exception ex)
        {
            StatusText.Text = ex.Message;
        }
    }

    private void UpdateProfilesSummary(List<string> names, int profilesFound)
    {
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

    private void SyncProfiles(bool showStatus)
    {
        try
        {
            var (_, fixes, controls, _) = ReadUiState();
            var (modified, total) = WindowsLauncherCore.ApplyProfileFixes(
                controls, fixes.FixControllerSpin, GameDirBox.Text);
            var names = WindowsLauncherCore.ListProfileNames(GameDirBox.Text);
            ProfilesPillText.Text = total > 0
                ? $"{total} Profile{(total == 1 ? "" : "s")} Synced"
                : "Auto-Sync Ready";
            UpdateProfilesSummary(names, total);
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

    private void SyncProfiles_Click(object sender, RoutedEventArgs e) => SyncProfiles(showStatus: true);

    private void UpdateStatusPills(bool validGame, int profilesFound, bool enhancedActive)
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
        EnhancedGfxPillBorder.Visibility = enhancedActive ? Visibility.Visible : Visibility.Collapsed;
    }

    private void ResolutionCombo_SelectionChanged(object sender, SelectionChangedEventArgs e)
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
        SaveImmediate();
    }

    private void ControlSelectionChanged(object sender, SelectionChangedEventArgs e) => SaveImmediate();
    private void SettingChanged(object sender, RoutedEventArgs e) => SaveImmediate();

    private void GammaSlider_ValueChanged(object sender, RoutedPropertyChangedEventArgs<double> e)
    {
        if (GammaValueText != null) GammaValueText.Text = $"{GammaSlider.Value:0.00}";
        ScheduleDebouncedSave();
    }

    private void DrawDistSlider_ValueChanged(object sender, RoutedPropertyChangedEventArgs<double> e)
    {
        if (DrawDistValueText != null) DrawDistValueText.Text = $"{DrawDistSlider.Value:0.0}x";
        ScheduleDebouncedSave();
    }

    private void FovSlider_ValueChanged(object sender, RoutedPropertyChangedEventArgs<double> e)
    {
        if (FovValueText != null)
        {
            var v = (int)Math.Round(FovSlider.Value);
            FovValueText.Text = v <= 74 ? "Default" : $"{v}°";
        }
        ScheduleDebouncedSave();
    }

    private void MouseSensSlider_ValueChanged(object sender, RoutedPropertyChangedEventArgs<double> e)
    {
        if (MouseSensValueText != null) MouseSensValueText.Text = $"{MouseSensSlider.Value:0.00}";
        ScheduleDebouncedSave();
    }

    private void DeadzoneSlider_ValueChanged(object sender, RoutedPropertyChangedEventArgs<double> e)
    {
        if (DeadzoneValueText != null) DeadzoneValueText.Text = $"{DeadzoneSlider.Value:0.00}";
        ScheduleDebouncedSave();
    }

    private void ApplyPresetDict(Dictionary<string, string> preset, bool isGamepad, string label)
    {
        var target = isGamepad ? _gpBindings : _kbBindings;
        foreach (var kv in preset) target[kv.Key] = kv.Value;
        _loading = true;
        try { SyncBindingCombos(); }
        finally { _loading = false; }
        SaveImmediate();
        StatusText.Text = label;
    }

    private void KbPresetModern_Click(object sender, RoutedEventArgs e) =>
        ApplyPresetDict(WindowsLauncherCore.ModernKbPreset, false, "Applied Modern PC preset.");

    private void KbPresetClassic_Click(object sender, RoutedEventArgs e) =>
        ApplyPresetDict(WindowsLauncherCore.ClassicKbPreset, false, "Applied Classic PC preset.");

    private void KbPresetEsdf_Click(object sender, RoutedEventArgs e) =>
        ApplyPresetDict(WindowsLauncherCore.EsdfKbPreset, false, "Applied ESDF preset.");

    private void GpPresetModern_Click(object sender, RoutedEventArgs e) =>
        ApplyPresetDict(WindowsLauncherCore.ModernGpPreset, true, "Applied Modern Controller preset.");

    private void GpPresetClassic_Click(object sender, RoutedEventArgs e) =>
        ApplyPresetDict(WindowsLauncherCore.ClassicGpPreset, true, "Applied Classic Gamepad preset.");

    private void PlayButton_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            var (settings, fixes, controls, enh) = ReadUiState();
            WindowsLauncherCore.LaunchGame(settings, fixes, controls, enh, GameDirBox.Text, ArgsBox.Text);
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
            SaveImmediate();
        }
    }

    private void DefaultsButton_Click(object sender, RoutedEventArgs e)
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

        DrawDistSlider.Value = 1.0;
        DrawDistValueText.Text = "1.0x";
        FogCombo.SelectedIndex = 0;
        AfCombo.SelectedIndex = 0;
        MsaaCombo.SelectedIndex = 0;
        SharpnessCombo.SelectedIndex = 0;
        FovSlider.Value = 74;
        FovValueText.Text = "Default";
        BlurQualityCombo.SelectedIndex = 0;
        ShadowResCombo.SelectedIndex = 0;
        AlphaToCovCheck.IsChecked = false;
        TrilinearCheck.IsChecked = false;

        CamHorizCombo.SelectedIndex = 0;
        CamVertCombo.SelectedIndex = 0;
        FpVertCombo.SelectedIndex = 0;
        AutoCenterCamCheck.IsChecked = false;
        AutoLevelCamCheck.IsChecked = false;
        RumbleCheck.IsChecked = true;
        ControllerSpinCheck.IsChecked = true;
        MouseSensSlider.Value = 0.50;
        MouseSensValueText.Text = "0.50";
        DeadzoneSlider.Value = 0.15;
        DeadzoneValueText.Text = "0.15";
        foreach (var kv in WindowsLauncherCore.ModernKbPreset) _kbBindings[kv.Key] = kv.Value;
        foreach (var kv in WindowsLauncherCore.ModernGpPreset) _gpBindings[kv.Key] = kv.Value;
        SyncBindingCombos();

        WinHighDpiCheck.IsChecked = true;
        WinCompatCheck.IsChecked = false;
        WinCpuLimitCheck.IsChecked = false;
        _loading = false;

        SaveImmediate();
        StatusText.Text = "Restored recommended defaults.";
    }

    private void GameDefaultsButton_Click(object sender, RoutedEventArgs e)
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

        DrawDistSlider.Value = 1.0;
        DrawDistValueText.Text = "1.0x";
        FogCombo.SelectedIndex = 0;
        AfCombo.SelectedIndex = 0;
        MsaaCombo.SelectedIndex = 0;
        SharpnessCombo.SelectedIndex = 0;
        FovSlider.Value = 74;
        FovValueText.Text = "Default";
        BlurQualityCombo.SelectedIndex = 0;
        ShadowResCombo.SelectedIndex = 0;
        AlphaToCovCheck.IsChecked = false;
        TrilinearCheck.IsChecked = false;

        CamHorizCombo.SelectedIndex = 1;
        CamVertCombo.SelectedIndex = 1;
        FpVertCombo.SelectedIndex = 0;
        AutoCenterCamCheck.IsChecked = true;
        AutoLevelCamCheck.IsChecked = true;
        RumbleCheck.IsChecked = true;
        ControllerSpinCheck.IsChecked = false;
        MouseSensSlider.Value = 0.50;
        MouseSensValueText.Text = "0.50";
        DeadzoneSlider.Value = 0.15;
        DeadzoneValueText.Text = "0.15";
        foreach (var kv in WindowsLauncherCore.ClassicKbPreset) _kbBindings[kv.Key] = kv.Value;
        foreach (var kv in WindowsLauncherCore.ClassicGpPreset) _gpBindings[kv.Key] = kv.Value;
        SyncBindingCombos();

        WinHighDpiCheck.IsChecked = false;
        WinCompatCheck.IsChecked = false;
        WinCpuLimitCheck.IsChecked = false;
        ArgsBox.Text = "";
        _loading = false;

        SaveImmediate();
        StatusText.Text = "Reset to original Psychonauts (2005) defaults.";
    }

    private void ResetGraphicsButton_Click(object sender, RoutedEventArgs e)
    {
        _loading = true;
        DrawDistSlider.Value = 1.0;
        DrawDistValueText.Text = "1.0x";
        FogCombo.SelectedIndex = 0;
        AfCombo.SelectedIndex = 0;
        MsaaCombo.SelectedIndex = 0;
        SharpnessCombo.SelectedIndex = 0;
        FovSlider.Value = 74;
        FovValueText.Text = "Default";
        BlurQualityCombo.SelectedIndex = 0;
        ShadowResCombo.SelectedIndex = 0;
        AlphaToCovCheck.IsChecked = false;
        TrilinearCheck.IsChecked = false;
        _loading = false;

        SaveImmediate();
        StatusText.Text = "Reset Enhanced Graphics to original game defaults.";
    }

    private async Task CheckUpdatesAsync(bool manual)
    {
        try
        {
            var upd = await WindowsLauncherCore.CheckForUpdateAsync();
            if (upd != null)
            {
                _pendingUpdate = upd;
                UpdateBannerText.Text = $"Psychonauts Launcher {upd.Tag} is available.";
                UpdateButton.Content = upd.CanSelfInstall ? "Update Now" : "View Release";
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

    private async void CheckUpdatesButton_Click(object sender, RoutedEventArgs e) =>
        await CheckUpdatesAsync(manual: true);

    private async void UpdateButton_Click(object sender, RoutedEventArgs e)
    {
        if (_pendingUpdate == null) return;
        if (!_pendingUpdate.CanSelfInstall)
        {
            if (!string.IsNullOrEmpty(_pendingUpdate.HtmlUrl))
                Process.Start(new ProcessStartInfo(_pendingUpdate.HtmlUrl) { UseShellExecute = true });
            return;
        }
        try
        {
            UpdateButton.IsEnabled = false;
            UpdateButton.Content = "Updating…";
            StatusText.Text = "Downloading and installing update…";
            await WindowsLauncherCore.InstallUpdateAsync(_pendingUpdate);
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
