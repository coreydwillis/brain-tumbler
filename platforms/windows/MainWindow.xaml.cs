using System.Diagnostics;
using System.IO;
using System.Text.Json;
using System.Windows;

namespace PsychonautsLauncher;

public partial class MainWindow : Window
{
    public MainWindow()
    {
        InitializeComponent();
        Loaded += async (_, _) => await LoadAsync();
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
        try
        {
            var data = await RunBridgeAsync("load");
            var s = data.GetProperty("settings");
            WidthBox.Text = s.GetProperty("screen_width").GetInt32().ToString();
            HeightBox.Text = s.GetProperty("screen_height").GetInt32().ToString();
            FullscreenCheck.IsChecked = s.GetProperty("fullscreen").GetBoolean();
            VSyncCheck.IsChecked = s.GetProperty("vsync").GetBoolean();
            FsaaCheck.IsChecked = s.GetProperty("fsaa").GetBoolean();
            FsfxCheck.IsChecked = s.GetProperty("fsfx").GetBoolean();
            ShadingCheck.IsChecked = s.GetProperty("advanced_shading").GetBoolean();
            ShadowsCheck.IsChecked = s.GetProperty("shadows").GetBoolean();
            GammaSlider.Value = s.GetProperty("gamma_correction").GetDouble();

            var cfg = data.GetProperty("config");
            if (cfg.TryGetProperty("game_dir", out var gd)) GameDirBox.Text = gd.GetString() ?? "";
            if (cfg.TryGetProperty("extra_args", out var ea)) ArgsBox.Text = ea.GetString() ?? "";
        }
        catch (Exception ex)
        {
            StatusText.Text = ex.Message;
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
        };
        await RunBridgeAsync("save", JsonSerializer.Serialize(payload));
        StatusText.Text = "Settings saved.";
    }

    private async void SaveButton_Click(object sender, RoutedEventArgs e)
    {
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
}
