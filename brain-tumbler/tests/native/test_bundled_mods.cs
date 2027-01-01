using System;
using System.IO;
using BrainTumblerMultiplayer;

class TestBundledMods
{
    static void Check(bool condition)
    {
        if (!condition) throw new Exception("Bundled mods check failed");
    }

    static void Main(string[] args)
    {
        string root = args[0];
        string app = Path.Combine(root, "app");
        string game = Path.Combine(root, "game");
        string source = Path.Combine(app, "mods", "sample");
        string destination = Path.Combine(game, "brain_tumbler_mods", "sample");
        string snapshot = Path.Combine(root, "snapshot");
        Directory.CreateDirectory(source);
        Directory.CreateDirectory(snapshot);
        File.WriteAllText(Path.Combine(source, "main.lua"), "bundled");
        File.WriteAllText(Path.Combine(snapshot, "main.lua"), "snapshot");

        BundledMods.Stage(app, game, snapshot);
        Check(!Directory.Exists(destination));
        Check(File.ReadAllText(Path.Combine(snapshot, "main.lua")) == "snapshot");

        BundledMods.Stage(app, game, null);
        Check(File.ReadAllText(Path.Combine(destination, "main.lua")) == "bundled");
        File.WriteAllText(Path.Combine(destination, "main.lua"), "local edit");
        BundledMods.Stage(app, game, "");
        Check(File.ReadAllText(Path.Combine(destination, "main.lua")) == "local edit");
    }
}
