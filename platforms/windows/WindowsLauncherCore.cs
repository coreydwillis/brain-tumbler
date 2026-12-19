using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.IO.Compression;
using System.Net.Http;
using System.Reflection;
using System.Text;
using System.Text.Json;
using System.Text.RegularExpressions;

namespace PsychonautsLauncher;

public sealed class DisplaySettingsData
{
    public int ScreenWidth { get; set; } = 1920;
    public int ScreenHeight { get; set; } = 1080;
    public bool Fullscreen { get; set; } = true;
    public bool VSync { get; set; } = false;
    public bool Fsaa { get; set; } = true;
    public bool Fsfx { get; set; } = true;
    public bool AdvancedShading { get; set; } = true;
    public bool Shadows { get; set; } = true;
    public double GammaCorrection { get; set; } = 1.0;
}

public sealed class ModernizationFixesData
{
    public bool UninvertCamera { get; set; } = true;
    public bool DisableSmartCamera { get; set; } = true;
    public bool FixControllerSpin { get; set; } = true;
    public bool WindowsHighDpiFix { get; set; } = true;
    public bool WindowsCompatMode { get; set; } = false;
    public bool WindowsLimitCpuCores { get; set; } = false;
}

public sealed class ControlSettingsData
{
    public bool ModernCamHoriz { get; set; } = true;
    public bool ModernCamVert { get; set; } = true;
    public bool InvertFpVert { get; set; } = false;
    public bool AutoCenterCamera { get; set; } = false;
    public bool AutoLevelCameraPitch { get; set; } = false;
    public bool EnableRumble { get; set; } = true;
    public double MouseSensitivity { get; set; } = 0.50;
    public double JoystickDeadzone { get; set; } = 0.15;
    public Dictionary<string, string> KeyboardBindings { get; set; } = new(WindowsLauncherCore.ModernKbPreset);
    public Dictionary<string, string> GamepadBindings { get; set; } = new(WindowsLauncherCore.ModernGpPreset);
}

public sealed class EnhancedGraphicsData
{
    public double DrawDistanceScale { get; set; } = 1.0;
    public string FogMode { get; set; } = "default";
    public int AnisotropicFiltering { get; set; } = 0;
    public int MsaaSamples { get; set; } = 0;
    public double TextureLodBias { get; set; } = 0.0;
    public int FovOverride { get; set; } = 0;
    public int BlurQuality { get; set; } = 1;
    public int ShadowResolution { get; set; } = 1;
    public bool AlphaToCoverage { get; set; } = false;
    public bool TrilinearFiltering { get; set; } = false;

    public bool IsDefault =>
        Math.Abs(DrawDistanceScale - 1.0) < 0.01
        && FogMode == "default"
        && AnisotropicFiltering == 0
        && MsaaSamples == 0
        && Math.Abs(TextureLodBias) < 0.01
        && FovOverride == 0
        && BlurQuality == 1
        && ShadowResolution == 1
        && !AlphaToCoverage
        && !TrilinearFiltering;

    public Dictionary<string, string> BuildEnvVars() => new()
    {
        ["PSY_GFX_DRAW_DIST"] = DrawDistanceScale.ToString("0.00", CultureInfo.InvariantCulture),
        ["PSY_GFX_FOG"] = FogMode,
        ["PSY_GFX_AF"] = AnisotropicFiltering.ToString(CultureInfo.InvariantCulture),
        ["PSY_GFX_MSAA"] = MsaaSamples.ToString(CultureInfo.InvariantCulture),
        ["PSY_GFX_MIP_BIAS"] = TextureLodBias.ToString("0.00", CultureInfo.InvariantCulture),
        ["PSY_GFX_FOV"] = FovOverride.ToString(CultureInfo.InvariantCulture),
        ["PSY_GFX_BLUR_QUALITY"] = BlurQuality.ToString(CultureInfo.InvariantCulture),
        ["PSY_GFX_SHADOW_RES"] = ShadowResolution.ToString(CultureInfo.InvariantCulture),
        ["PSY_GFX_ALPHA_TO_COV"] = AlphaToCoverage ? "1" : "0",
        ["PSY_GFX_TRILINEAR"] = TrilinearFiltering ? "1" : "0",
    };
}

public sealed class ReleaseUpdateInfo
{
    public string Tag { get; init; } = "";
    public string HtmlUrl { get; init; } = "";
    public string AssetUrl { get; init; } = "";
    public string AssetName { get; init; } = "";
    public bool CanSelfInstall => !string.IsNullOrEmpty(AssetUrl);
}

public sealed class LoadedState
{
    public DisplaySettingsData Settings { get; init; } = new();
    public ModernizationFixesData Fixes { get; init; } = new();
    public ControlSettingsData Controls { get; init; } = new();
    public EnhancedGraphicsData EnhancedGraphics { get; init; } = new();
    public string GameDir { get; init; } = "";
    public string ExtraArgs { get; init; } = "";
    public bool ValidGame { get; init; }
    public int ProfilesFound { get; init; }
    public List<string> ProfileNames { get; init; } = [];
}

public static class WindowsLauncherCore
{
    public const string Repo = "coreydwillis/psychonauts-launcher";
    private static readonly byte[] ProxyMarker = Encoding.ASCII.GetBytes("PSYGRAPHICS_D3D9_PROXY_V1");

    public static string CurrentVersion
    {
        get
        {
            var v = Assembly.GetExecutingAssembly().GetName().Version;
            return v != null ? $"{v.Major}.{v.Minor}.{v.Build}" : "0.8.0";
        }
    }

    public static readonly (string Key, string Label)[] InputActions =
    [
        ("MoveForward", "Move Forward"),
        ("MoveBackward", "Move Backward"),
        ("MoveLeft", "Strafe Left"),
        ("MoveRight", "Strafe Right"),
        ("Jump", "Jump / Double Jump / Glide"),
        ("Attack", "Melee Attack / PSI-Punch"),
        ("Use", "Interact / Talk / Pick Up"),
        ("Cancel", "Cancel / Put Away"),
        ("LockOn/Float", "Lock-On / Levitation Ball"),
        ("FirstPerson", "First-Person Look / Aim"),
        ("PsiPower1", "PSI Power Slot 1"),
        ("PsiPower2", "PSI Power Slot 2"),
        ("PsiPower3", "PSI Power Slot 3"),
        ("InventoryMenu", "Inventory Ring"),
        ("PsiPowersMenu", "PSI Powers Ring"),
        ("Stats", "Cadet Stats"),
        ("Journal", "Pause / Journal"),
    ];

    public static readonly (string Token, string Label)[] KeyboardOptions =
    [
        ("LeftMouse", "Left Mouse"), ("RightMouse", "Right Mouse"), ("MiddleMouse", "Middle Mouse"),
        ("W", "W"), ("A", "A"), ("S", "S"), ("D", "D"),
        ("E", "E"), ("F", "F"), ("Q", "Q"), ("R", "R"),
        ("C", "C"), ("V", "V"), ("X", "X"), ("Z", "Z"),
        ("G", "G"), ("T", "T"), ("B", "B"),
        ("Spacebar", "Spacebar"), ("LShift", "Left Shift"), ("LCtrl", "Left Ctrl"), ("LAlt", "Left Alt"),
        ("Tab", "Tab"), ("Escape", "Escape"), ("Enter", "Enter"), ("Backspace", "Backspace"),
        ("1", "1"), ("2", "2"), ("3", "3"), ("4", "4"), ("5", "5"),
        ("6", "6"), ("7", "7"), ("8", "8"), ("9", "9"), ("0", "0"),
        ("RShift", "Right Shift"), ("RCtrl", "Right Ctrl"), ("RAlt", "Right Alt"),
        ("Up", "Arrow Up"), ("Down", "Arrow Down"), ("Left", "Arrow Left"), ("Right", "Arrow Right"),
        ("H", "H"), ("I", "I"), ("J", "J"), ("K", "K"), ("L", "L"),
        ("M", "M"), ("N", "N"), ("O", "O"), ("P", "P"), ("U", "U"), ("Y", "Y"),
        ("F1", "F1"), ("F2", "F2"), ("F3", "F3"), ("F4", "F4"), ("F5", "F5"), ("F6", "F6"),
    ];

    public static readonly (string Token, string Label)[] GamepadOptions =
    [
        ("Joy1", "A / Cross (Joy1)"), ("Joy2", "B / Circle (Joy2)"),
        ("Joy3", "X / Square (Joy3)"), ("Joy4", "Y / Triangle (Joy4)"),
        ("Joy5", "LB / L1 (Joy5)"), ("Joy6", "RB / R1 (Joy6)"),
        ("Joy7", "Back / Select (Joy7)"), ("Joy8", "Start / Menu (Joy8)"),
        ("Joy9", "Left Stick Click (Joy9)"), ("Joy10", "Right Stick Click (Joy10)"),
        ("Joy11", "Left Trigger / L2 (Joy11)"), ("Joy12", "Right Trigger / R2 (Joy12)"),
        ("DPadUp", "D-Pad Up"), ("DPadDown", "D-Pad Down"),
        ("DPadLeft", "D-Pad Left"), ("DPadRight", "D-Pad Right"),
        ("Up", "Left Stick Up"), ("Down", "Left Stick Down"),
        ("Left", "Left Stick Left"), ("Right", "Left Stick Right"),
    ];

    public static readonly Dictionary<string, string> ModernKbPreset = new()
    {
        ["MoveForward"] = "W", ["MoveBackward"] = "S", ["MoveLeft"] = "A", ["MoveRight"] = "D",
        ["Jump"] = "Spacebar", ["Attack"] = "LeftMouse", ["Use"] = "E", ["Cancel"] = "C",
        ["LockOn/Float"] = "LShift", ["FirstPerson"] = "V",
        ["PsiPower1"] = "RightMouse", ["PsiPower2"] = "Q", ["PsiPower3"] = "F",
        ["InventoryMenu"] = "1", ["PsiPowersMenu"] = "2", ["Stats"] = "Tab", ["Journal"] = "Escape",
    };

    public static readonly Dictionary<string, string> ClassicKbPreset = new()
    {
        ["MoveForward"] = "W", ["MoveBackward"] = "S", ["MoveLeft"] = "A", ["MoveRight"] = "D",
        ["Jump"] = "Spacebar", ["Attack"] = "LeftMouse", ["Use"] = "F", ["Cancel"] = "X",
        ["LockOn/Float"] = "LShift", ["FirstPerson"] = "Z",
        ["PsiPower1"] = "RightMouse", ["PsiPower2"] = "Q", ["PsiPower3"] = "E",
        ["InventoryMenu"] = "1", ["PsiPowersMenu"] = "2", ["Stats"] = "Tab", ["Journal"] = "Escape",
    };

    public static readonly Dictionary<string, string> EsdfKbPreset = new()
    {
        ["MoveForward"] = "E", ["MoveBackward"] = "D", ["MoveLeft"] = "S", ["MoveRight"] = "F",
        ["Jump"] = "Spacebar", ["Attack"] = "LeftMouse", ["Use"] = "R", ["Cancel"] = "C",
        ["LockOn/Float"] = "LShift", ["FirstPerson"] = "V",
        ["PsiPower1"] = "RightMouse", ["PsiPower2"] = "W", ["PsiPower3"] = "G",
        ["InventoryMenu"] = "1", ["PsiPowersMenu"] = "2", ["Stats"] = "Tab", ["Journal"] = "Escape",
    };

    public static readonly Dictionary<string, string> ModernGpPreset = new()
    {
        ["MoveForward"] = "Up", ["MoveBackward"] = "Down", ["MoveLeft"] = "Left", ["MoveRight"] = "Right",
        ["Jump"] = "Joy1", ["Attack"] = "Joy3", ["Use"] = "Joy4", ["Cancel"] = "Joy2",
        ["LockOn/Float"] = "Joy5", ["FirstPerson"] = "Joy10",
        ["PsiPower1"] = "Joy6", ["PsiPower2"] = "DPadUp", ["PsiPower3"] = "DPadDown",
        ["InventoryMenu"] = "DPadLeft", ["PsiPowersMenu"] = "DPadRight",
        ["Stats"] = "Joy7", ["Journal"] = "Joy8",
    };

    public static readonly Dictionary<string, string> ClassicGpPreset = new()
    {
        ["MoveForward"] = "Up", ["MoveBackward"] = "Down", ["MoveLeft"] = "Left", ["MoveRight"] = "Right",
        ["Jump"] = "Joy2", ["Attack"] = "Joy1", ["Use"] = "Joy4", ["Cancel"] = "Joy3",
        ["LockOn/Float"] = "Joy5", ["FirstPerson"] = "Joy12",
        ["PsiPower1"] = "Joy6", ["PsiPower2"] = "Joy7", ["PsiPower3"] = "Joy8",
        ["InventoryMenu"] = "DPadLeft", ["PsiPowersMenu"] = "DPadRight",
        ["Stats"] = "Joy11", ["Journal"] = "Joy9",
    };

    public static string ConfigPath
    {
        get
        {
            var appData = Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData);
            var dir = Path.Combine(appData, "Psychonauts Launcher");
            Directory.CreateDirectory(dir);
            return Path.Combine(dir, "config.json");
        }
    }

    public static string AppDataPsychonautsDir =>
        Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "Psychonauts");

    public static bool IsValidGameDir(string? path) =>
        !string.IsNullOrWhiteSpace(path) && File.Exists(Path.Combine(path, "Psychonauts.exe"));

    public static string FindGameDir()
    {
        var candidates = new List<string>
        {
            @"C:\GOG Games\Psychonauts",
            @"C:\Program Files (x86)\GOG Galaxy\Games\Psychonauts",
            @"C:\Program Files\GOG Galaxy\Games\Psychonauts",
            @"C:\Program Files (x86)\Steam\steamapps\common\Psychonauts",
            @"C:\Program Files\Steam\steamapps\common\Psychonauts",
            @"C:\Program Files\Epic Games\Psychonauts",
            @"C:\XboxGames\Psychonauts\Content",
        };

        // Parse Steam libraryfolders.vdf for additional drives
        var vdfPath = @"C:\Program Files (x86)\Steam\steamapps\libraryfolders.vdf";
        if (File.Exists(vdfPath))
        {
            try
            {
                var text = File.ReadAllText(vdfPath);
                foreach (Match m in Regex.Matches(text, "\"path\"\\s+\"([^\"]+)\""))
                {
                    var lib = m.Groups[1].Value.Replace(@"\\", @"\");
                    candidates.Add(Path.Combine(lib, "steamapps", "common", "Psychonauts"));
                }
            }
            catch { }
        }

        foreach (var c in candidates)
        {
            if (IsValidGameDir(c)) return c;
        }
        return "";
    }

    public static string DisplaySettingsPath(string? gameDir)
    {
        if (IsValidGameDir(gameDir))
            return Path.Combine(gameDir!, "DisplaySettings.ini");
        return Path.Combine(AppDataPsychonautsDir, "DisplaySettings.ini");
    }

    public static DisplaySettingsData LoadDisplaySettings(string? gameDir)
    {
        var s = new DisplaySettingsData();
        var path = DisplaySettingsPath(gameDir);
        if (!File.Exists(path)) return s;
        try
        {
            foreach (var raw in File.ReadAllLines(path))
            {
                var line = raw.Trim().TrimStart('\uFEFF');
                var eq = line.IndexOf('=');
                if (eq <= 0) continue;
                var k = line[..eq].Trim();
                var v = line[(eq + 1)..].Trim();
                switch (k.ToLowerInvariant())
                {
                    case "screenwidth": if (int.TryParse(v, out var w)) s.ScreenWidth = Math.Clamp(w, 640, 7680); break;
                    case "screenheight": if (int.TryParse(v, out var h)) s.ScreenHeight = Math.Clamp(h, 480, 4320); break;
                    case "fullscreen": s.Fullscreen = v.Equals("true", StringComparison.OrdinalIgnoreCase) || v == "1"; break;
                    case "vsync": s.VSync = v.Equals("true", StringComparison.OrdinalIgnoreCase) || v == "1"; break;
                    case "fsaa": s.Fsaa = v.Equals("true", StringComparison.OrdinalIgnoreCase) || v == "1"; break;
                    case "fsfx": s.Fsfx = v.Equals("true", StringComparison.OrdinalIgnoreCase) || v == "1"; break;
                    case "advancedshading": s.AdvancedShading = v.Equals("true", StringComparison.OrdinalIgnoreCase) || v == "1"; break;
                    case "shadows": s.Shadows = v.Equals("true", StringComparison.OrdinalIgnoreCase) || v == "1"; break;
                    case "gammacorrection":
                        if (double.TryParse(v, NumberStyles.Float, CultureInfo.InvariantCulture, out var g))
                            s.GammaCorrection = Math.Clamp(g, 0.5, 2.0);
                        break;
                }
            }
        }
        catch { }
        return s;
    }

    public static void SaveDisplaySettings(DisplaySettingsData s, string? gameDir)
    {
        var path = DisplaySettingsPath(gameDir);
        Directory.CreateDirectory(Path.GetDirectoryName(path)!);
        var sb = new StringBuilder();
        sb.AppendLine("[DisplaySettings]");
        sb.AppendLine($"ScreenWidth={s.ScreenWidth}");
        sb.AppendLine($"ScreenHeight={s.ScreenHeight}");
        sb.AppendLine($"FullScreen={(s.Fullscreen ? "true" : "false")}");
        sb.AppendLine($"VSync={(s.VSync ? "true" : "false")}");
        sb.AppendLine($"FSAA={(s.Fsaa ? "true" : "false")}");
        sb.AppendLine($"FSFX={(s.Fsfx ? "true" : "false")}");
        sb.AppendLine($"AdvancedShading={(s.AdvancedShading ? "true" : "false")}");
        sb.AppendLine($"Shadows={(s.Shadows ? "true" : "false")}");
        sb.AppendLine($"GammaCorrection={s.GammaCorrection.ToString("0.000000", CultureInfo.InvariantCulture)}");
        File.WriteAllText(path, sb.ToString(), new UTF8Encoding(false));
    }

    public static List<string> FindProfileInis(string? gameDir)
    {
        var roots = new List<string>();
        if (!string.IsNullOrWhiteSpace(gameDir))
        {
            roots.Add(Path.Combine(gameDir, "Profiles"));
            roots.Add(Path.Combine(gameDir, "WorkResource", "SAVEDGAMES"));
        }
        roots.Add(Path.Combine(AppDataPsychonautsDir, "Profiles"));

        var seen = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        var result = new List<string>();
        foreach (var root in roots)
        {
            if (!Directory.Exists(root)) continue;
            try
            {
                foreach (var ini in Directory.EnumerateFiles(root, "*.ini", SearchOption.AllDirectories))
                {
                    var name = Path.GetFileName(ini);
                    if (name.Equals("DisplaySettings.ini", StringComparison.OrdinalIgnoreCase) ||
                        name.Equals("psygraphics.ini", StringComparison.OrdinalIgnoreCase))
                        continue;
                    if (seen.Add(Path.GetFullPath(ini)))
                        result.Add(ini);
                }
            }
            catch { }
        }
        return result;
    }

    public static List<string> ListProfileNames(string? gameDir)
    {
        var names = new List<string>();
        foreach (var ini in FindProfileInis(gameDir))
        {
            var stem = Path.GetFileNameWithoutExtension(ini);
            if (!string.IsNullOrWhiteSpace(stem) && !names.Contains(stem))
                names.Add(stem);
        }
        return names;
    }

    public static (int Modified, int Total) ApplyProfileFixes(
        ControlSettingsData controls, bool fixControllerSpin, string? gameDir)
    {
        var inis = FindProfileInis(gameDir);
        var modified = 0;
        foreach (var ini in inis)
        {
            if (PatchProfileIni(ini, controls, fixControllerSpin))
                modified++;
        }
        return (modified, inis.Count);
    }

    private static bool PatchProfileIni(string path, ControlSettingsData c, bool fixControllerSpin)
    {
        string raw;
        try { raw = File.ReadAllText(path); }
        catch { return false; }

        var cleaned = raw.TrimStart('\uFEFF');
        var newline = cleaned.Contains("\r\n") ? "\r\n" : "\n";
        var lines = cleaned.Replace("\r\n", "\n").Split('\n').ToList();
        if (lines.Count > 0 && lines[^1] == "") lines.RemoveAt(lines.Count - 1);

        var globalTargets = new List<(string Key, string Val)>
        {
            // In Psychonauts (2005), InvertCamHoriz=true and InvertCamVert=true give modern non-inverted camera look.
            ("InvertCamHoriz", c.ModernCamHoriz ? "true" : "false"),
            ("InvertCamVert", c.ModernCamVert ? "true" : "false"),
            ("InvertFPCam", c.InvertFpVert ? "true" : "false"),
            ("SmartCamera", c.AutoCenterCamera ? "true" : "false"),
            ("CameraAltitudeDampening", c.AutoLevelCameraPitch ? "true" : "false"),
            ("EnableRumble", c.EnableRumble ? "true" : "false"),
            ("MouseSensitivity", c.MouseSensitivity.ToString("0.000000", CultureInfo.InvariantCulture)),
            ("JoystickDeadzone", c.JoystickDeadzone.ToString("0.000000", CultureInfo.InvariantCulture)),
        };

        var inputTargets = new List<(string Key, string Val)>();
        foreach (var (actKey, _) in InputActions)
        {
            if (c.KeyboardBindings.TryGetValue(actKey, out var kb) && !string.IsNullOrWhiteSpace(kb))
                inputTargets.Add((actKey, kb));
            if (c.GamepadBindings.TryGetValue(actKey, out var gp) && !string.IsNullOrWhiteSpace(gp))
                inputTargets.Add(($"{actKey}_Alt", gp));
        }
        if (fixControllerSpin)
        {
            inputTargets.Add(("LookUp_Alt", "JoyRotY"));
            inputTargets.Add(("LookDown_Alt", "JoyRotY"));
            inputTargets.Add(("LookLeft_Alt", "JoyRotX"));
            inputTargets.Add(("LookRight_Alt", "JoyRotX"));
        }

        var gMap = globalTargets.ToDictionary(x => x.Key.ToLowerInvariant(), x => x);
        var iMap = inputTargets.ToDictionary(x => x.Key.ToLowerInvariant(), x => x);
        var appliedGlobal = new HashSet<string>();
        var appliedInput = new HashSet<string>();

        var outLines = new List<string>();
        var curSec = "";
        foreach (var line in lines)
        {
            var t = line.Trim();
            if (t.StartsWith('[') && t.EndsWith(']'))
            {
                curSec = t[1..^1].Trim().ToLowerInvariant();
                outLines.Add(line);
                continue;
            }
            var eq = line.IndexOf('=');
            if (eq > 0 && (curSec == "global" || curSec == "input"))
            {
                var kLow = line[..eq].Trim().ToLowerInvariant();
                var map = curSec == "global" ? gMap : iMap;
                var app = curSec == "global" ? appliedGlobal : appliedInput;
                if (map.TryGetValue(kLow, out var kv))
                {
                    if (app.Add(kLow))
                        outLines.Add($"{kv.Key}={kv.Val}");
                    continue;
                }
            }
            outLines.Add(line);
        }

        void AppendMissing(string header, List<(string Key, string Val)> list, HashSet<string> applied)
        {
            var rem = list.Where(x => !applied.Contains(x.Key.ToLowerInvariant())).ToList();
            if (rem.Count == 0) return;
            if (outLines.Count > 0 && !string.IsNullOrWhiteSpace(outLines[^1]))
                outLines.Add("");
            outLines.Add(header);
            foreach (var (k, v) in rem) outLines.Add($"{k}={v}");
        }

        AppendMissing("[Global]", globalTargets, appliedGlobal);
        AppendMissing("[Input]", inputTargets, appliedInput);

        var updated = string.Join(newline, outLines) + newline;
        if (updated == raw) return false;
        try
        {
            File.WriteAllText(path, updated, new UTF8Encoding(false));
            return true;
        }
        catch { return false; }
    }

    public static string? FindBundledD3D9Proxy()
    {
        var baseDir = AppContext.BaseDirectory;
        string[] candidates =
        [
            Path.Combine(baseDir, "native", "psygraphics_d3d9.dll"),
            Path.Combine(baseDir, "psygraphics_d3d9.dll"),
            Path.Combine(baseDir, "core", "psychonauts_launcher", "native", "psygraphics_d3d9.dll"),
        ];
        foreach (var c in candidates)
        {
            if (File.Exists(c)) return c;
        }
        return null;
    }

    private static bool IsOurProxyDll(string path)
    {
        try
        {
            var bytes = File.ReadAllBytes(path);
            return bytes.AsSpan().IndexOf(ProxyMarker) >= 0;
        }
        catch { return false; }
    }

    public static bool SyncD3D9Proxy(string? gameDir, EnhancedGraphicsData enh)
    {
        if (!IsValidGameDir(gameDir)) return false;
        var dstDll = Path.Combine(gameDir!, "d3d9.dll");
        var dstIni = Path.Combine(gameDir!, "psygraphics.ini");

        if (enh.IsDefault)
        {
            if (File.Exists(dstDll) && IsOurProxyDll(dstDll))
            {
                try { File.Delete(dstDll); } catch { }
            }
            if (File.Exists(dstIni))
            {
                try { File.Delete(dstIni); } catch { }
            }
            return false;
        }

        var srcDll = FindBundledD3D9Proxy();
        if (srcDll == null) return false;

        if (File.Exists(dstDll) && !IsOurProxyDll(dstDll))
            return false; // Never overwrite ReShade or another third-party d3d9.dll

        try
        {
            File.Copy(srcDll, dstDll, overwrite: true);
            var sb = new StringBuilder();
            sb.AppendLine("[EnhancedGraphics]");
            foreach (var kv in enh.BuildEnvVars())
                sb.AppendLine($"{kv.Key}={kv.Value}");
            File.WriteAllText(dstIni, sb.ToString(), new UTF8Encoding(false));
            return true;
        }
        catch { return false; }
    }

    public static LoadedState LoadAll()
    {
        var gameDir = "";
        var extraArgs = "";
        var fixes = new ModernizationFixesData();
        var controls = new ControlSettingsData();
        var enh = new EnhancedGraphicsData();

        if (File.Exists(ConfigPath))
        {
            try
            {
                using var doc = JsonDocument.Parse(File.ReadAllText(ConfigPath));
                var root = doc.RootElement;
                if (root.TryGetProperty("game_dir", out var gd)) gameDir = gd.GetString() ?? "";
                if (root.TryGetProperty("extra_args", out var ea)) extraArgs = ea.GetString() ?? "";

                if (root.TryGetProperty("fixes", out var f) && f.ValueKind == JsonValueKind.Object)
                {
                    if (f.TryGetProperty("uninvert_camera", out var v)) fixes.UninvertCamera = v.GetBoolean();
                    if (f.TryGetProperty("disable_smart_camera", out v)) fixes.DisableSmartCamera = v.GetBoolean();
                    if (f.TryGetProperty("fix_controller_spin", out v)) fixes.FixControllerSpin = v.GetBoolean();
                    if (f.TryGetProperty("windows_high_dpi_fix", out v)) fixes.WindowsHighDpiFix = v.GetBoolean();
                    if (f.TryGetProperty("windows_compat_mode", out v)) fixes.WindowsCompatMode = v.GetBoolean();
                    if (f.TryGetProperty("windows_limit_cpu_cores", out v)) fixes.WindowsLimitCpuCores = v.GetBoolean();
                }

                if (root.TryGetProperty("controls", out var c) && c.ValueKind == JsonValueKind.Object)
                {
                    if (c.TryGetProperty("modern_cam_horiz", out var v)) controls.ModernCamHoriz = v.GetBoolean();
                    if (c.TryGetProperty("modern_cam_vert", out v)) controls.ModernCamVert = v.GetBoolean();
                    if (c.TryGetProperty("invert_fp_vert", out v)) controls.InvertFpVert = v.GetBoolean();
                    if (c.TryGetProperty("auto_center_camera", out v)) controls.AutoCenterCamera = v.GetBoolean();
                    if (c.TryGetProperty("auto_level_camera_pitch", out v)) controls.AutoLevelCameraPitch = v.GetBoolean();
                    if (c.TryGetProperty("enable_rumble", out v)) controls.EnableRumble = v.GetBoolean();
                    if (c.TryGetProperty("mouse_sensitivity", out v)) controls.MouseSensitivity = Math.Clamp(v.GetDouble(), 0.1, 2.0);
                    if (c.TryGetProperty("joystick_deadzone", out v)) controls.JoystickDeadzone = Math.Clamp(v.GetDouble(), 0.05, 0.4);
                    if (c.TryGetProperty("keyboard_bindings", out var kb) && kb.ValueKind == JsonValueKind.Object)
                    {
                        foreach (var p in kb.EnumerateObject())
                            controls.KeyboardBindings[p.Name] = p.Value.GetString() ?? "";
                    }
                    if (c.TryGetProperty("gamepad_bindings", out var gp) && gp.ValueKind == JsonValueKind.Object)
                    {
                        foreach (var p in gp.EnumerateObject())
                            controls.GamepadBindings[p.Name] = p.Value.GetString() ?? "";
                    }
                }

                if (root.TryGetProperty("enhanced_graphics", out var eg) && eg.ValueKind == JsonValueKind.Object)
                {
                    if (eg.TryGetProperty("draw_distance_scale", out var v)) enh.DrawDistanceScale = Math.Clamp(v.GetDouble(), 1.0, 4.0);
                    if (eg.TryGetProperty("fog_mode", out v)) enh.FogMode = v.GetString() ?? "default";
                    if (eg.TryGetProperty("anisotropic_filtering", out v)) enh.AnisotropicFiltering = v.GetInt32();
                    if (eg.TryGetProperty("msaa_samples", out v)) enh.MsaaSamples = v.GetInt32();
                    if (eg.TryGetProperty("texture_lod_bias", out v)) enh.TextureLodBias = v.GetDouble();
                    if (eg.TryGetProperty("fov_override", out v)) enh.FovOverride = v.GetInt32();
                    if (eg.TryGetProperty("blur_quality", out v)) enh.BlurQuality = v.GetInt32();
                    if (eg.TryGetProperty("shadow_resolution", out v)) enh.ShadowResolution = v.GetInt32();
                    if (eg.TryGetProperty("alpha_to_coverage", out v)) enh.AlphaToCoverage = v.GetBoolean();
                    if (eg.TryGetProperty("trilinear_filtering", out v)) enh.TrilinearFiltering = v.GetBoolean();
                }
            }
            catch { }
        }

        if (!IsValidGameDir(gameDir))
        {
            var found = FindGameDir();
            if (!string.IsNullOrEmpty(found)) gameDir = found;
        }

        var settings = LoadDisplaySettings(gameDir);
        var (_, total) = ApplyProfileFixes(controls, fixes.FixControllerSpin, gameDir);
        return new LoadedState
        {
            Settings = settings,
            Fixes = fixes,
            Controls = controls,
            EnhancedGraphics = enh,
            GameDir = gameDir,
            ExtraArgs = extraArgs,
            ValidGame = IsValidGameDir(gameDir),
            ProfilesFound = total,
            ProfileNames = ListProfileNames(gameDir),
        };
    }

    public static (bool ValidGame, int ProfilesFound, List<string> ProfileNames) SaveAll(
        DisplaySettingsData settings,
        ModernizationFixesData fixes,
        ControlSettingsData controls,
        EnhancedGraphicsData enh,
        string gameDir,
        string extraArgs)
    {
        fixes.UninvertCamera = controls.ModernCamHoriz && controls.ModernCamVert && !controls.InvertFpVert;
        fixes.DisableSmartCamera = !controls.AutoCenterCamera;

        var configObj = new Dictionary<string, object?>
        {
            ["game_dir"] = gameDir,
            ["extra_args"] = extraArgs,
            ["fixes"] = new Dictionary<string, object?>
            {
                ["uninvert_camera"] = fixes.UninvertCamera,
                ["disable_smart_camera"] = fixes.DisableSmartCamera,
                ["fix_controller_spin"] = fixes.FixControllerSpin,
                ["windows_high_dpi_fix"] = fixes.WindowsHighDpiFix,
                ["windows_compat_mode"] = fixes.WindowsCompatMode,
                ["windows_limit_cpu_cores"] = fixes.WindowsLimitCpuCores,
            },
            ["controls"] = new Dictionary<string, object?>
            {
                ["modern_cam_horiz"] = controls.ModernCamHoriz,
                ["modern_cam_vert"] = controls.ModernCamVert,
                ["invert_fp_vert"] = controls.InvertFpVert,
                ["auto_center_camera"] = controls.AutoCenterCamera,
                ["auto_level_camera_pitch"] = controls.AutoLevelCameraPitch,
                ["enable_rumble"] = controls.EnableRumble,
                ["mouse_sensitivity"] = controls.MouseSensitivity,
                ["joystick_deadzone"] = controls.JoystickDeadzone,
                ["keyboard_bindings"] = controls.KeyboardBindings,
                ["gamepad_bindings"] = controls.GamepadBindings,
            },
            ["enhanced_graphics"] = new Dictionary<string, object?>
            {
                ["draw_distance_scale"] = enh.DrawDistanceScale,
                ["fog_mode"] = enh.FogMode,
                ["anisotropic_filtering"] = enh.AnisotropicFiltering,
                ["msaa_samples"] = enh.MsaaSamples,
                ["texture_lod_bias"] = enh.TextureLodBias,
                ["fov_override"] = enh.FovOverride,
                ["blur_quality"] = enh.BlurQuality,
                ["shadow_resolution"] = enh.ShadowResolution,
                ["alpha_to_coverage"] = enh.AlphaToCoverage,
                ["trilinear_filtering"] = enh.TrilinearFiltering,
            },
        };

        var json = JsonSerializer.Serialize(configObj, new JsonSerializerOptions { WriteIndented = true });
        File.WriteAllText(ConfigPath, json, new UTF8Encoding(false));

        SaveDisplaySettings(settings, gameDir);
        SyncD3D9Proxy(gameDir, enh);
        var (_, total) = ApplyProfileFixes(controls, fixes.FixControllerSpin, gameDir);
        return (IsValidGameDir(gameDir), total, ListProfileNames(gameDir));
    }

    public static void LaunchGame(
        DisplaySettingsData settings,
        ModernizationFixesData fixes,
        ControlSettingsData controls,
        EnhancedGraphicsData enh,
        string gameDir,
        string extraArgs)
    {
        SaveAll(settings, fixes, controls, enh, gameDir, extraArgs);
        if (!IsValidGameDir(gameDir))
            throw new InvalidOperationException("Choose your Psychonauts install folder first.");

        var exe = Path.Combine(gameDir, "Psychonauts.exe");
        var psi = new ProcessStartInfo
        {
            FileName = exe,
            WorkingDirectory = gameDir,
            Arguments = extraArgs ?? "",
            UseShellExecute = false,
        };

        var compat = new List<string>();
        if (fixes.WindowsHighDpiFix) compat.Add("HIGHDPIAWARE");
        if (fixes.WindowsCompatMode) compat.Add("WINXPSP3");
        if (compat.Count > 0)
            psi.Environment["__COMPAT_LAYER"] = string.Join(" ", compat);

        if (!enh.IsDefault)
        {
            foreach (var kv in enh.BuildEnvVars())
                psi.Environment[kv.Key] = kv.Value;
        }

        var proc = Process.Start(psi) ?? throw new InvalidOperationException("Could not start Psychonauts.exe.");
        if (fixes.WindowsLimitCpuCores)
        {
            try { proc.ProcessorAffinity = (IntPtr)0x3; } catch { }
        }
    }

    private static (int, int, int, int, int) ParseSemver(string tag)
    {
        var clean = tag.Trim().TrimStart('v', 'V');
        var parts = clean.Split('-', 2);
        var nums = parts[0].Split('.').Select(p => int.TryParse(p, out var n) ? n : 0).ToArray();
        var maj = nums.Length > 0 ? nums[0] : 0;
        var min = nums.Length > 1 ? nums[1] : 0;
        var pat = nums.Length > 2 ? nums[2] : 0;
        if (parts.Length < 2) return (maj, min, pat, 3, 0);
        var pre = parts[1].ToLowerInvariant();
        var rank = pre.StartsWith("rc") ? 2 : (pre.StartsWith("beta") ? 1 : 0);
        var digits = new string(pre.Where(char.IsDigit).ToArray());
        return (maj, min, pat, rank, int.TryParse(digits, out var d) ? d : 0);
    }

    public static async Task<ReleaseUpdateInfo?> CheckForUpdateAsync()
    {
        using var http = new HttpClient { Timeout = TimeSpan.FromSeconds(15) };
        http.DefaultRequestHeaders.UserAgent.ParseAdd($"PsychonautsLauncher/{CurrentVersion}");
        http.DefaultRequestHeaders.Accept.ParseAdd("application/vnd.github+json");
        var raw = await http.GetStringAsync($"https://api.github.com/repos/{Repo}/releases?per_page=10");
        using var doc = JsonDocument.Parse(raw);
        var cur = ParseSemver($"v{CurrentVersion}");

        foreach (var rel in doc.RootElement.EnumerateArray())
        {
            if (rel.TryGetProperty("draft", out var dr) && dr.GetBoolean()) continue;
            var tag = rel.TryGetProperty("tag_name", out var tn) ? tn.GetString() ?? "" : "";
            if (string.IsNullOrWhiteSpace(tag)) continue;
            if (ParseSemver(tag).CompareTo(cur) <= 0) return null;

            var htmlUrl = rel.TryGetProperty("html_url", out var hu) ? hu.GetString() ?? "" : "";
            var assetUrl = "";
            var assetName = "";
            if (rel.TryGetProperty("assets", out var assets) && assets.ValueKind == JsonValueKind.Array)
            {
                foreach (var a in assets.EnumerateArray())
                {
                    var name = a.TryGetProperty("name", out var an) ? an.GetString() ?? "" : "";
                    var dl = a.TryGetProperty("browser_download_url", out var du) ? du.GetString() ?? "" : "";
                    if (name.EndsWith(".zip", StringComparison.OrdinalIgnoreCase) &&
                        name.Contains("Windows", StringComparison.OrdinalIgnoreCase))
                    {
                        assetUrl = dl;
                        assetName = name;
                        break;
                    }
                }
            }
            return new ReleaseUpdateInfo { Tag = tag, HtmlUrl = htmlUrl, AssetUrl = assetUrl, AssetName = assetName };
        }
        return null;
    }

    public static async Task InstallUpdateAsync(ReleaseUpdateInfo upd)
    {
        if (string.IsNullOrEmpty(upd.AssetUrl))
            throw new InvalidOperationException("No Windows release ZIP found.");
        var tmpDir = Path.Combine(Path.GetTempPath(), $"psy_update_{Guid.NewGuid():N}");
        Directory.CreateDirectory(tmpDir);
        var zipPath = Path.Combine(tmpDir, string.IsNullOrEmpty(upd.AssetName) ? "update.zip" : upd.AssetName);
        var extractDir = Path.Combine(tmpDir, "extracted");

        using (var http = new HttpClient { Timeout = TimeSpan.FromMinutes(3) })
        {
            http.DefaultRequestHeaders.UserAgent.ParseAdd($"PsychonautsLauncher/{CurrentVersion}");
            var bytes = await http.GetByteArrayAsync(upd.AssetUrl);
            await File.WriteAllBytesAsync(zipPath, bytes);
        }

        ZipFile.ExtractToDirectory(zipPath, extractDir, overwriteFiles: true);
        var appDir = AppContext.BaseDirectory.TrimEnd('\\');
        var exePath = Path.Combine(appDir, "PsychonautsLauncher.exe");
        var ps1Path = Path.Combine(tmpDir, "apply_update.ps1");
        var pid = Environment.ProcessId;
        var script = $@"
Start-Sleep -Milliseconds 600
try {{ Wait-Process -Id {pid} -Timeout 10 -ErrorAction SilentlyContinue }} catch {{}}
Copy-Item -Path '{extractDir}\*' -Destination '{appDir}' -Recurse -Force
if (Test-Path '{exePath}') {{ Start-Process -FilePath '{exePath}' }}
";
        await File.WriteAllTextAsync(ps1Path, script);
        Process.Start(new ProcessStartInfo
        {
            FileName = "powershell.exe",
            Arguments = $"-NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File \"{ps1Path}\"",
            UseShellExecute = false,
            CreateNoWindow = true,
        });
    }
}
