using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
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

        // MiniJson represents numbers as doubles. Check the original token for
        // formatVersion so 1.0 and 1e0 cannot be mistaken for an integer.
        static bool IntegerVersion(string json)
        {
            int depth = 0, versions = 0;
            var keys = new HashSet<string>(StringComparer.Ordinal);
            var allowed = new HashSet<string>(StringComparer.Ordinal) {
                "formatVersion", "id", "name", "version", "author", "description",
                "requires", "incompatible", "clientRequired" };
            for (int i = 0; i < json.Length; i++)
            {
                char c = json[i];
                if (c == '{' || c == '[') { depth++; continue; }
                if (c == '}' || c == ']') { depth--; continue; }
                if (c != '"') continue;
                int start = i++;
                while (i < json.Length && json[i] != '"')
                {
                    if (json[i] == '\\') i++;
                    i++;
                }
                if (i >= json.Length) return false;
                int end = i + 1, next = end;
                while (next < json.Length && char.IsWhiteSpace(json[next])) next++;
                if (depth != 1 || next >= json.Length || json[next] != ':') continue;
                var key = MiniJson.Parse(json.Substring(start, end - start)) as string;
                if (key == null || !allowed.Contains(key) || !keys.Add(key)) return false;
                if (key != "formatVersion") continue;
                versions++;
                next++;
                while (next < json.Length && char.IsWhiteSpace(json[next])) next++;
                if (next >= json.Length || json[next++] != '1') return false;
                while (next < json.Length && char.IsWhiteSpace(json[next])) next++;
                if (next >= json.Length || (json[next] != ',' && json[next] != '}')) return false;
            }
            return versions == 1;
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
                    string json = new UTF8Encoding(false, true).GetString(File.ReadAllBytes(manifest));
                    var data = MiniJson.Parse(json) as IDictionary<string, object>;
                    object format;
                    if (data == null || !IntegerVersion(json) || !data.TryGetValue("formatVersion", out format) ||
                        !(format is double) || (double)format != 1 || Text(data, "id") != id) continue;
                    object authorValue;
                    if (data.TryGetValue("author", out authorValue) && !(authorValue is string)) continue;
                    string name = Text(data, "name"), version = Text(data, "version"), author = Text(data, "author") ?? "";
                    string requires = Text(data, "requires") ?? "", incompatible = Text(data, "incompatible") ?? "";
                    string description = Text(data, "description") ?? "";
                    object value;
                    bool clientRequired = false;
                    if (data.TryGetValue("description", out value) && !(value is string) ||
                        data.TryGetValue("requires", out value) && !(value is string) ||
                        data.TryGetValue("incompatible", out value) && !(value is string) ||
                        data.TryGetValue("clientRequired", out value) && !(value is bool)) continue;
                    if (data.TryGetValue("clientRequired", out value)) clientRequired = (bool)value;
                    if (string.IsNullOrWhiteSpace(name) || name.Length > 128 || string.IsNullOrWhiteSpace(version) ||
                        version.Length > 128 || author.Length > 1024 || description.Length > 1024 ||
                        requires.Length > 1024 || incompatible.Length > 1024) continue;
                    bool active = Plain(Path.Combine(folder, "main.lua"), false);
                    bool disabled = Plain(Path.Combine(folder, "main.lua.disabled"), false);
                    if (active != disabled)
                        packs.Add(new ModPack { Id = id, Name = name, Version = version, Author = author, Enabled = active,
                            Requires = requires, Incompatible = incompatible, ClientRequired = clientRequired });
                }
                catch (IOException) { }
                catch (UnauthorizedAccessException) { }
                catch (FormatException) { }
                catch (DecoderFallbackException) { }
            }
            return packs;
        }

        public static string Remove(string root, string id)
        {
            var pack = Installed(root).FirstOrDefault(p => p.Id == id);
            if (pack == null) throw new IOException("This mod pack is missing or invalid.");
            var directory = new DirectoryInfo(Path.GetFullPath(root));
            if (directory.Parent == null) throw new IOException("The mods folder must have a parent folder.");
            string backups = Path.Combine(directory.Parent.FullName, directory.Name + "-backups");
            if ((File.Exists(backups) || Directory.Exists(backups)) && !Plain(backups, true))
                throw new IOException("The backup folder must be a regular directory.");
            Directory.CreateDirectory(backups);
            if (!Plain(backups, true)) throw new IOException("The backup folder must be a regular directory.");
            string container = Path.Combine(backups, pack.Id + "-" + Guid.NewGuid().ToString("N"));
            Directory.CreateDirectory(container);
            string saved = Path.Combine(container, pack.Id);
            try { Directory.Move(Path.Combine(directory.FullName, pack.Id), saved); }
            catch { try { Directory.Delete(container); } catch (IOException) { } throw; }
            return saved;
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
