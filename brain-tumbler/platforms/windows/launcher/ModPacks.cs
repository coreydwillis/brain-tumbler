using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.RegularExpressions;

namespace BrainTumbler
{
    sealed class ModPack
    {
        public string Id, Name, Version, Author, Requires, Incompatible;
        public bool Enabled, ClientRequired;
    }

    static class ModPacks
    {
        public static string Folder(string gameDir)
        {
            var path = Environment.GetEnvironmentVariable("BRAIN_TUMBLER_MODS_DIR");
            return !string.IsNullOrEmpty(path) ? path :
                string.IsNullOrEmpty(gameDir) ? null : Path.Combine(gameDir, "brain_tumbler_mods");
        }

        static bool Plain(string path, bool directory)
        {
            try
            {
                var attributes = File.GetAttributes(path);
                return (attributes & FileAttributes.ReparsePoint) == 0 &&
                    ((attributes & FileAttributes.Directory) != 0) == directory;
            }
            catch (IOException) { return false; }
            catch (UnauthorizedAccessException) { return false; }
        }

        static string Text(IDictionary<string, object> data, string key)
        {
            object value;
            return data.TryGetValue(key, out value) ? value as string : null;
        }

        public static List<ModPack> Installed(string root)
        {
            var packs = new List<ModPack>();
            if (string.IsNullOrEmpty(root) || !Plain(root, true)) return packs;
            foreach (var folder in Directory.GetDirectories(root).OrderBy(p => p, StringComparer.Ordinal))
            {
                string id = Path.GetFileName(folder);
                if (!Regex.IsMatch(id, @"\A[a-z0-9][a-z0-9_-]{0,63}\z") || !Plain(folder, true)) continue;
                string manifest = Path.Combine(folder, "manifest.json");
                if (!Plain(manifest, false)) continue;
                try
                {
                    if (new FileInfo(manifest).Length > 65536) continue;
                    var data = MiniJson.Parse(File.ReadAllText(manifest)) as IDictionary<string, object>;
                    object format;
                    if (data == null || !data.TryGetValue("formatVersion", out format) ||
                        !(format is double) || (double)format != 1 || Text(data, "id") != id) continue;
                    object authorValue;
                    if (data.TryGetValue("author", out authorValue) && !(authorValue is string)) continue;
                    string name = Text(data, "name"), version = Text(data, "version"), author = Text(data, "author") ?? "";
                    string requires = Text(data, "requires") ?? "", incompatible = Text(data, "incompatible") ?? "";
                    object value;
                    bool clientRequired = false;
                    if (data.TryGetValue("requires", out value) && !(value is string) ||
                        data.TryGetValue("incompatible", out value) && !(value is string) ||
                        data.TryGetValue("clientRequired", out value) && !(value is bool)) continue;
                    if (data.TryGetValue("clientRequired", out value)) clientRequired = (bool)value;
                    if (string.IsNullOrWhiteSpace(name) || name.Length > 128 || string.IsNullOrWhiteSpace(version) ||
                        version.Length > 128 || author.Length > 1024 || requires.Length > 1024 || incompatible.Length > 1024) continue;
                    bool active = Plain(Path.Combine(folder, "main.lua"), false);
                    bool disabled = Plain(Path.Combine(folder, "main.lua.disabled"), false);
                    if (active != disabled)
                        packs.Add(new ModPack { Id = id, Name = name, Version = version, Author = author, Enabled = active,
                            Requires = requires, Incompatible = incompatible, ClientRequired = clientRequired });
                }
                catch (IOException) { }
                catch (UnauthorizedAccessException) { }
                catch (FormatException) { }
            }
            return packs;
        }

        public static void SetEnabled(string root, string id, bool enabled)
        {
            var pack = Installed(root).FirstOrDefault(p => p.Id == id);
            if (pack == null) throw new IOException("This mod pack is missing or invalid.");
            if (pack.Enabled == enabled) return;
            string folder = Path.Combine(root, pack.Id);
            File.Move(Path.Combine(folder, enabled ? "main.lua.disabled" : "main.lua"),
                      Path.Combine(folder, enabled ? "main.lua" : "main.lua.disabled"));
        }
    }
}
