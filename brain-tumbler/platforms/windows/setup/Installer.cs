using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Reflection;
using System.Security.Principal;
using System.Text;
using Microsoft.Win32;

namespace BrainTumbler
{
    class InstallOptions
    {
        public bool DesktopShortcut = true;
        public bool StartMenuShortcut = true;
    }

    class Installer
    {
        const string PayloadResource = "payload.zip";

        readonly Action<string> log;
        public Installer(Action<string> log) { this.log = log; }

        public static string FindExistingInstallDir()
        {
            try
            {
                using (var k = Registry.CurrentUser.OpenSubKey(ProductInfo.UninstallKey))
                {
                    var loc = k == null ? null : k.GetValue("InstallLocation") as string;
                    if (!string.IsNullOrEmpty(loc) && Directory.Exists(loc))
                        return loc;
                }
            }
            catch (Exception) { }
            return null;
        }

        public static bool IsInstalled(string dir)
        {
            if (string.IsNullOrWhiteSpace(dir))
                return false;
            return File.Exists(Path.Combine(dir, ProductInfo.ExeName));
        }

        public static bool IsAppRunning(string dir)
        {
            var names = new[] { Path.GetFileNameWithoutExtension(ProductInfo.ExeName), "BrainTumblerMultiplayer", "brain_tumbler_relay" };
            foreach (var p in names.SelectMany(Process.GetProcessesByName))
            {
                try
                {
                    if (string.IsNullOrEmpty(dir))
                        return true;
                    var path = p.MainModule.FileName;
                    if (IsInside(path, dir))
                        return true;
                }
                catch (Exception) { }
                finally { p.Dispose(); }
            }
            return false;
        }

        public void Install(string dir, InstallOptions o)
        {
            if (string.IsNullOrWhiteSpace(dir))
                throw new InvalidOperationException("Choose an install folder first.");
            dir = Path.GetFullPath(dir);
            if (IsAppRunning(dir))
                throw new InvalidOperationException(ProductInfo.Name + " is currently running. Close it and try again.");

            bool update = IsInstalled(dir);
            log(update ? "Updating existing installation in " + dir : "Installing to " + dir);
            string rootPrefix = dir.TrimEnd(Path.DirectorySeparatorChar) + Path.DirectorySeparatorChar;
            var setupCopy = ResolvePayloadPath(dir, ProductInfo.SetupFileName);
            var manifestPath = ResolvePayloadPath(dir, ProductInfo.ManifestFile);
            using (new FolderLock(dir)) { }

            var installedFiles = new List<string>();
            var asm = Assembly.GetExecutingAssembly();
            using (var stream = asm.GetManifestResourceStream(PayloadResource))
            {
                if (stream == null)
                    throw new InvalidOperationException("Embedded payload is missing from this setup executable.");
                using (var zip = new ZipArchive(stream, ZipArchiveMode.Read))
                {
                    var files = zip.Entries
                        .Where(entry => !string.IsNullOrEmpty(entry.Name))
                        .Select(entry => new { Entry = entry, Target = ResolvePayloadPath(dir, entry.FullName) })
                        .ToList();
                    if (files.Select(file => file.Target).Distinct(StringComparer.OrdinalIgnoreCase).Count() != files.Count)
                        throw new InvalidDataException("The installer payload contains duplicate files.");
                    foreach (var file in files)
                    {
                        var target = file.Target;
                        if (!target.StartsWith(rootPrefix, StringComparison.OrdinalIgnoreCase))
                            throw new InvalidDataException("The installer payload contains a path outside the install folder.");
                        string installedPath = target.Substring(rootPrefix.Length);
                        using (var es = file.Entry.Open())
                        using (var ms = new MemoryStream())
                        {
                            es.CopyTo(ms);
                            FileUtil.WriteAtomic(target, ms.ToArray());
                        }
                        WindowsFiles.Unblock(target);
                        installedFiles.Add(installedPath);
                        log("  + " + installedPath);
                    }
                }
            }

            // Copy this setup executable into the install folder as the uninstaller.
            var self = Assembly.GetExecutingAssembly().Location;
            if (!string.Equals(Path.GetFullPath(self), Path.GetFullPath(setupCopy), StringComparison.OrdinalIgnoreCase))
                FileUtil.WriteAtomic(setupCopy, File.ReadAllBytes(self));
            WindowsFiles.Unblock(setupCopy);
            installedFiles.Add(ProductInfo.SetupFileName);

            // An update can drop or rename files. The old ones would stay behind, even after uninstalling.
            var dropped = ReadManifest(manifestPath);
            dropped.ExceptWith(installedFiles);
            foreach (var rel in dropped)
                DeleteInstalled(dir, rel);
            if (dropped.Count > 0)
                RemoveEmptyDirs(dir);

            // Save installed file manifest for clean uninstall without deleting user files.
            FileUtil.WriteAtomic(manifestPath, Encoding.UTF8.GetBytes(string.Join("\r\n", installedFiles.Distinct(StringComparer.OrdinalIgnoreCase)) + "\r\n"));

            // Create Start Menu and optional Desktop shortcuts.
            var appExe = Path.Combine(dir, ProductInfo.ExeName);
            var startDir = StartMenuDir();
            var startLink = Path.Combine(startDir, ProductInfo.ShortcutName);
            var uninstallLink = Path.Combine(startDir, ProductInfo.UninstallShortcutName);
            var desktopLink = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory), ProductInfo.ShortcutName);

            if (o.StartMenuShortcut)
            {
                Shortcut.Create(startLink, appExe, dir, appExe, ProductInfo.Name);
                Shortcut.Create(uninstallLink, setupCopy, dir, appExe, "Uninstall " + ProductInfo.Name, "/uninstall");
                log("Created Start Menu shortcuts.");
            }
            else
            {
                DeleteShortcut(startLink, dir);
                DeleteShortcut(uninstallLink, dir);
            }

            if (o.DesktopShortcut)
            {
                Shortcut.Create(desktopLink, appExe, dir, appExe, ProductInfo.Name);
                log("Created Desktop shortcut.");
            }
            else
            {
                DeleteShortcut(desktopLink, dir);
            }

            Register(dir, installedFiles);
            RegisterInviteLinks(Path.Combine(dir, "multiplayer", "BrainTumblerMultiplayer.exe"));
            log("Registered in Windows Apps & Features.");
            log("Done.");
        }

        public void Uninstall(string dir)
        {
            if (string.IsNullOrWhiteSpace(dir))
                throw new InvalidOperationException("No installation folder was found.");
            dir = Path.GetFullPath(dir);
            if (IsAppRunning(dir))
                throw new InvalidOperationException(ProductInfo.Name + " is currently running. Close it and try again.");

            log("Removing " + ProductInfo.Name + " from " + dir);

            var startDir = StartMenuDir();
            DeleteShortcut(Path.Combine(startDir, ProductInfo.ShortcutName), dir);
            DeleteShortcut(Path.Combine(startDir, ProductInfo.UninstallShortcutName), dir);
            DeleteShortcut(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory), ProductInfo.ShortcutName), dir);

            var toRemove = ReadManifest(Path.Combine(dir, ProductInfo.ManifestFile));
            toRemove.Add(ProductInfo.ExeName);
            toRemove.Add(ProductInfo.SetupFileName);
            toRemove.Add(ProductInfo.ManifestFile);
            toRemove.Add(@"native\psygraphics_d3d9.dll");
            toRemove.Add(@"native\xinput1_3.dll");

            foreach (var rel in toRemove)
                DeleteInstalled(dir, rel);

            // Clean up empty subdirectories and the install directory if empty.
            RemoveEmptyDirs(dir);
            if (Directory.Exists(dir) && !Directory.EnumerateFileSystemEntries(dir).Any())
            {
                try { Directory.Delete(dir); } catch (Exception) { }
            }

            if (RegisteredFor(ProductInfo.UninstallKey, dir))
                Registry.CurrentUser.DeleteSubKeyTree(ProductInfo.UninstallKey, false);
            RemoveLink(InviteLinkKey, dir);
            RemoveLink(DiscordLinkKey, dir);
            log("Removed Windows Apps & Features entry.");
            log("Uninstall complete. Your settings in AppData were preserved.");
        }

        // The files an installation put in its folder, as paths inside it
        static HashSet<string> ReadManifest(string path)
        {
            var files = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            if (File.Exists(path))
                files.UnionWith(File.ReadAllLines(path, Encoding.UTF8).Select(line => line.Trim()).Where(line => line.Length > 0));
            return files;
        }

        void DeleteInstalled(string dir, string rel)
        {
            var target = Path.GetFullPath(Path.Combine(dir, rel));
            if (!IsInside(target, dir) || !File.Exists(target))
                return;
            try
            {
                // Never follow a link out of the install folder
                using (new FolderLock(Path.GetDirectoryName(target)))
                {
                    File.SetAttributes(target, FileAttributes.Normal);
                    File.Delete(target);
                }
                log("  - " + rel);
            }
            catch (Exception ex)
            {
                log("  ! Could not remove " + rel + ": " + ex.Message);
            }
        }

        static void RemoveEmptyDirs(string root)
        {
            if (!Directory.Exists(root))
                return;
            foreach (var sub in Directory.GetDirectories(root))
            {
                if ((File.GetAttributes(sub) & FileAttributes.ReparsePoint) != 0)
                    continue; // a link, so what's in it isn't ours
                RemoveEmptyDirs(sub);
                if (!Directory.EnumerateFileSystemEntries(sub).Any())
                {
                    try { Directory.Delete(sub); } catch (Exception) { }
                }
            }
        }

        public static void ShortcutsNow(string dir, out bool desktop, out bool startMenu)
        {
            var desk = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory), ProductInfo.ShortcutName);
            var start = Path.Combine(StartMenuDir(), ProductInfo.ShortcutName);
            desktop = File.Exists(desk) && IsInside(Shortcut.Target(desk), dir);
            startMenu = File.Exists(start) && IsInside(Shortcut.Target(start), dir);
        }

        static string StartMenuDir()
        {
            return Environment.GetFolderPath(Environment.SpecialFolder.Programs);
        }

        static void Register(string dir, List<string> files)
        {
            long bytes = 0;
            foreach (var rel in files)
            {
                var p = Path.Combine(dir, rel);
                if (File.Exists(p))
                    bytes += new FileInfo(p).Length;
            }
            int kb = Math.Max(512, (int)(bytes / 1024));

            using (var k = Registry.CurrentUser.CreateSubKey(ProductInfo.UninstallKey))
            {
                var setupCopy = Path.Combine(dir, ProductInfo.SetupFileName);
                k.SetValue("DisplayName", ProductInfo.Name);
                k.SetValue("DisplayVersion", ProductInfo.Version);
                k.SetValue("Publisher", ProductInfo.Publisher);
                k.SetValue("URLInfoAbout", ProductInfo.RepoUrl);
                k.SetValue("InstallLocation", dir);
                k.SetValue("DisplayIcon", Path.Combine(dir, ProductInfo.ExeName));
                k.SetValue("UninstallString", "\"" + setupCopy + "\" /uninstall /dir=\"" + dir + "\"");
                k.SetValue("QuietUninstallString", "\"" + setupCopy + "\" /uninstall /silent /dir=\"" + dir + "\"");
                k.SetValue("NoModify", 1, RegistryValueKind.DWord);
                k.SetValue("NoRepair", 1, RegistryValueKind.DWord);
                k.SetValue("EstimatedSize", kb, RegistryValueKind.DWord);
            }
        }

        const string InviteLinkKey = @"Software\Classes\braintumbler";
        // BrainTumblerMultiplayer.exe adds this one when it runs. The number is AppId in its DiscordJoin.cs.
        const string DiscordLinkKey = @"Software\Classes\discord-1584431679290875946";

        // braintumbler:// invite links open multiplayer, even before it has been started once
        static void RegisterInviteLinks(string exe)
        {
            try
            {
                using (var k = Registry.CurrentUser.CreateSubKey(InviteLinkKey))
                {
                    k.SetValue("", "URL:Brain Tumbler invite");
                    k.SetValue("URL Protocol", "");
                    using (var icon = k.CreateSubKey("DefaultIcon")) icon.SetValue("", "\"" + exe + "\",0");
                    using (var cmd = k.CreateSubKey(@"shell\open\command"))
                        cmd.SetValue("", "\"" + exe + "\" --join \"%1\"");
                }
            }
            catch (Exception) { }
        }

        // Removes a link type, but only if it still opens this installation
        static void RemoveLink(string key, string dir)
        {
            try
            {
                string command;
                using (var k = Registry.CurrentUser.OpenSubKey(key + @"\shell\open\command"))
                    command = k == null ? null : k.GetValue("") as string;
                if (command == null) return;
                var exe = command.TrimStart('"');
                var end = exe.IndexOf('"');
                if (end > 0) exe = exe.Substring(0, end);
                if (IsInside(exe, dir)) Registry.CurrentUser.DeleteSubKeyTree(key, false);
            }
            catch (Exception) { }
        }

        void DeleteShortcut(string lnk, string dir)
        {
            try
            {
                if (File.Exists(lnk) && IsInside(Shortcut.Target(lnk), dir))
                {
                    File.SetAttributes(lnk, FileAttributes.Normal);
                    File.Delete(lnk);
                }
            }
            catch (Exception) { }
        }

        static bool RegisteredFor(string key, string dir)
        {
            using (var k = Registry.CurrentUser.OpenSubKey(key))
                return k != null && IsInside(k.GetValue("InstallLocation") as string, dir);
        }

        static bool IsInside(string path, string dir)
        {
            if (string.IsNullOrEmpty(path) || string.IsNullOrEmpty(dir))
                return false;
            var root = Path.GetFullPath(dir).TrimEnd('\\') + '\\';
            var full = Path.GetFullPath(path).TrimEnd('\\') + '\\';
            return full.StartsWith(root, StringComparison.OrdinalIgnoreCase);
        }

        internal static string ResolvePayloadPath(string dir, string entryName)
        {
            string root = Path.GetFullPath(dir);
            string relative = entryName.Replace('/', '\\');
            if (Path.IsPathRooted(relative))
                throw new InvalidDataException("The installer payload contains an absolute path.");

            var invalid = Path.GetInvalidFileNameChars();
            var parts = relative.Split('\\');
            foreach (var part in parts)
            {
                if (part.Length == 0 || part.EndsWith(".", StringComparison.Ordinal) ||
                    part.EndsWith(" ", StringComparison.Ordinal) || part.IndexOfAny(invalid) >= 0)
                    throw new InvalidDataException("The installer payload contains an invalid path.");
                var stem = part.Split('.')[0].TrimEnd().ToUpperInvariant();
                if (stem == "CON" || stem == "PRN" || stem == "AUX" || stem == "NUL" ||
                    (stem.Length == 4 && (stem.StartsWith("COM", StringComparison.Ordinal) ||
                    stem.StartsWith("LPT", StringComparison.Ordinal)) && "0123456789¹²³".IndexOf(stem[3]) >= 0))
                    throw new InvalidDataException("The installer payload contains a reserved device name.");
            }

            string target = Path.GetFullPath(Path.Combine(root, relative));
            string rootPrefix = root.TrimEnd(Path.DirectorySeparatorChar) + Path.DirectorySeparatorChar;
            if (!target.StartsWith(rootPrefix, StringComparison.OrdinalIgnoreCase))
                throw new InvalidDataException("The installer payload contains a path outside the install folder.");

            // Early check so nothing is written if the path is bad. WriteAtomic checks again and holds the folders.
            FolderLock.RejectLinks(target);
            return target;
        }

        public static bool CanWrite(string dir)
        {
            try
            {
                var target = Path.GetFullPath(dir);
                var existing = target;
                while (!Directory.Exists(existing))
                {
                    var parent = Path.GetDirectoryName(existing);
                    if (string.IsNullOrEmpty(parent) || parent == existing)
                        return false;
                    existing = parent;
                }
                var probe = Path.Combine(existing, "_psylauncher_write_test_" + Guid.NewGuid().ToString("N") + ".tmp");
                File.WriteAllText(probe, "x");
                File.Delete(probe);
                return true;
            }
            catch (Exception)
            {
                return false;
            }
        }

        public static bool IsElevated()
        {
            using (var id = WindowsIdentity.GetCurrent())
                return new WindowsPrincipal(id).IsInRole(WindowsBuiltInRole.Administrator);
        }
    }
}
