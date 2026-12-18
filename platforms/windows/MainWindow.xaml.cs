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

    private bool _loading = true;
    private string? _pendingUpdateJson;
    private bool _canSelfInstallUpdate;
    private string? _pendingUpdateUrl;

    public MainWindow()
    {
        InitializeComponent();
        Loaded += async (_, _) =>
        {
            await LoadAsync();
            _ = CheckUpdatesAsync(manual: false);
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

            if (data.TryGetProperty("fixes", out var f))
            {
                if (f.TryGetProperty("uninvert_camera", out var uc)) UninvertCamCheck.IsChecked = uc.GetBoolean();
                if (f.TryGetProperty("fix_controller_spin", out var cs)) ControllerSpinCheck.IsChecked = cs.GetBoolean();
                if (f.TryGetProperty("disable_smart_camera", out var sc)) SmartCamCheck.IsChecked = sc.GetBoolean();
                if (f.TryGetProperty("windows_high_dpi_fix", out var hd)) WinHighDpiCheck.IsChecked = hd.GetBoolean();
                if (f.TryGetProperty("windows_compat_mode", out var cm)) WinCompatCheck.IsChecked = cm.GetBoolean();
                if (f.TryGetProperty("windows_limit_cpu_cores", out var cc)) WinCpuLimitCheck.IsChecked = cc.GetBoolean();
            }

            var cfg = data.GetProperty("config");
            if (cfg.TryGetProperty("game_dir", out var gd)) GameDirBox.Text = gd.GetString() ?? "";
            if (cfg.TryGetProperty("extra_args", out var ea)) ArgsBox.Text = ea.GetString() ?? "";

            var validGame = data.TryGetProperty("valid_game", out var vg) && vg.GetBoolean();
            var profilesFound = data.TryGetProperty("profiles_found", out var pf) ? pf.GetInt32() : 0;
            UpdateStatusPills(validGame, profilesFound);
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
                uninvert_camera = UninvertCamCheck.IsChecked == true,
                fix_controller_spin = ControllerSpinCheck.IsChecked == true,
                disable_smart_camera = SmartCamCheck.IsChecked == true,
                windows_high_dpi_fix = WinHighDpiCheck.IsChecked == true,
                windows_compat_mode = WinCompatCheck.IsChecked == true,
                windows_limit_cpu_cores = WinCpuLimitCheck.IsChecked == true,
            },
        };
        var res = await RunBridgeAsync("save", JsonSerializer.Serialize(payload));
        var validGame = res.TryGetProperty("valid_game", out var vg) && vg.GetBoolean();
        var profilesFound = res.TryGetProperty("profiles_found", out var pf) ? pf.GetInt32() : 0;
        UpdateStatusPills(validGame, profilesFound);
        StatusText.Text = "";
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
        ResolutionCombo.SelectedIndex = 2; // 1920x1080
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
        UninvertCamCheck.IsChecked = true;
        ControllerSpinCheck.IsChecked = true;
        SmartCamCheck.IsChecked = false;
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
