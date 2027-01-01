using System;
using BrainTumbler;

class ReadModPacks
{
    static void Main(string[] args)
    {
        foreach (var pack in ModPacks.Installed(args[0]))
            Console.WriteLine(pack.Id + ":" + (pack.Enabled ? "1" : "0"));
        ModPacks.SetEnabled(args[0], "alpha", false);
        ModPacks.SetEnabled(args[0], "beta", true);
        ModPacks.Remove(args[0], "beta");
    }
}
