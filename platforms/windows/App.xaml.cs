using System.Windows;
using System.Windows.Interop;
using System.Windows.Media;

namespace PsychonautsLauncher;

public partial class App : Application
{
    protected override void OnStartup(StartupEventArgs e)
    {
        // Avoid blank/black WPF window bugs on Windows 11 GPU/HDR drivers
        RenderOptions.ProcessRenderMode = RenderMode.SoftwareOnly;

        DispatcherUnhandledException += (_, args) =>
        {
            MessageBox.Show(
                $"Unexpected launcher error:\n\n{args.Exception.Message}",
                "Psychonauts Launcher",
                MessageBoxButton.OK,
                MessageBoxImage.Error
            );
            args.Handled = true;
        };

        base.OnStartup(e);
    }
}
