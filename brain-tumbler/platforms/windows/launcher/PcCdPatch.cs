using System;
using System.Diagnostics;
using System.IO;
using System.Security.AccessControl;
using System.Security.Cryptography;
using System.Security.Principal;
using System.Text;
using System.Threading;

namespace BrainTumbler
{
    // Windows counterpart of launcher/brain_tumbler_multiplayer/pc_cd.py.
    // Only the player's verified installer and original files are used.
    static class PcCdPatch
    {
        const string OriginalHash = "4226fa1cb2011dcecea77cf6f37238743d64b67e47aa577fe4f1caf0833de39a";
        const string PatchedHash = "8909288f52714bc5aac19ac5a190c64dcbd2b159cff4db8d83a5e20680cfd3a5";
        const string InstallerHash = "d8c19c661e44f242cace81c8790851091e4cfd0c6407b13c03499066f629ddfd";
        const string BackupName = "brain_tumbler_backup_unpatched";
        static readonly string[] PatchFiles = {
            "Psychonauts.exe",
            "ReadMe.txt",
            "WorkResource/Fonts/RazNotebook_lin.dff",
            "WorkResource/Fonts/RazNotebook_swz.dff",
            "WorkResource/Fonts/Tahoma_lin.dff",
            "WorkResource/Fonts/Tahoma_swz.dff",
            "WorkResource/Fonts/bagel_lin.dff",
            "WorkResource/Fonts/bagel_swz.dff",
            "WorkResource/Localization/English/AS_StringTable.lub",
            "WorkResource/Localization/English/AS_StringTablePC.lub",
            "WorkResource/Localization/English/BB_StringTable.lub",
            "WorkResource/Localization/English/BB_StringTablePC.lub",
            "WorkResource/Localization/English/BV_StringTable.lub",
            "WorkResource/Localization/English/BV_StringTablePC.lub",
            "WorkResource/Localization/English/CA_StringTable.lub",
            "WorkResource/Localization/English/CA_StringTablePC.lub",
            "WorkResource/Localization/English/GLOBAL_StringTable.lub",
            "WorkResource/Localization/English/GLOBAL_StringTablePC.lub",
            "WorkResource/Localization/English/LL_StringTable.lub",
            "WorkResource/Localization/English/LL_StringTablePC.lub",
            "WorkResource/Localization/English/LO_StringTable.lub",
            "WorkResource/Localization/English/LO_StringTablePC.lub",
            "WorkResource/Localization/English/MC_StringTable.lub",
            "WorkResource/Localization/English/MC_StringTablePC.lub",
            "WorkResource/Localization/English/MI_StringTable.lub",
            "WorkResource/Localization/English/MI_StringTablePC.lub",
            "WorkResource/Localization/English/MM_StringTable.lub",
            "WorkResource/Localization/English/MM_StringTablePC.lub",
            "WorkResource/Localization/English/NI_StringTable.lub",
            "WorkResource/Localization/English/NI_StringTablePC.lub",
            "WorkResource/Localization/English/SA_StringTable.lub",
            "WorkResource/Localization/English/SA_StringTablePC.lub",
            "WorkResource/Localization/English/TH_StringTable.lub",
            "WorkResource/Localization/English/TH_StringTablePC.lub",
            "WorkResource/Localization/English/WW_StringTable.lub",
            "WorkResource/Localization/English/WW_StringTablePC.lub",
            "WorkResource/Scripts/packfile/common.lpf",
            "WorkResource/Textures/Icons/UI_Icons/IconPrefsPC.ini",
        };

        internal static string Hash(string path)
        {
            using (var sha = SHA256.Create())
            using (var file = File.OpenRead(path))
                return BitConverter.ToString(sha.ComputeHash(file)).Replace("-", "").ToLowerInvariant();
        }

        // Reject junctions and symlinks in both the game path and its children.
        static void RejectReparse(string path)
        {
            for (var p = Path.GetFullPath(path); !string.IsNullOrEmpty(p); p = Path.GetDirectoryName(p))
            {
                try
                {
                    if ((File.GetAttributes(p) & FileAttributes.ReparsePoint) != 0)
                        throw new IOException("A linked path cannot be used for this backup: " + p);
                }
                catch (FileNotFoundException) { }
                catch (DirectoryNotFoundException) { }
                if (Path.GetPathRoot(p) == p) break;
            }
        }

        internal static bool IsUnpatched(string game)
        {
            try
            {
                if (string.IsNullOrWhiteSpace(game)) return false;
                string exe = Path.Combine(game, "Psychonauts.exe");
                RejectReparse(exe);
                return Hash(exe) == OriginalHash;
            }
            catch (Exception) { return false; }
        }

        static bool GameRunning()
        {
            var games = Process.GetProcessesByName("Psychonauts");
            foreach (var game in games) game.Dispose();
            return games.Length != 0;
        }

        // Elevated installers must only write into directories unprivileged users cannot replace.
        static bool TrustedOwner(SecurityIdentifier sid)
        {
            return sid.Value == "S-1-5-18" || sid.Value == "S-1-5-32-544" ||
                sid.Value == "S-1-5-80-956008885-3418522649-1831038044-1853292631-2271478464";
        }

        internal static bool ProtectedAcl(FileSystemSecurity security, bool ancestor)
        {
            if (!TrustedOwner((SecurityIdentifier)security.GetOwner(typeof(SecurityIdentifier)))) return false;
            var dangerous = FileSystemRights.WriteData | FileSystemRights.WriteExtendedAttributes |
                FileSystemRights.WriteAttributes | FileSystemRights.Delete | FileSystemRights.DeleteSubdirectoriesAndFiles |
                FileSystemRights.ChangePermissions | FileSystemRights.TakeOwnership;
            if (!ancestor) dangerous |= FileSystemRights.AppendData;
            int mask = (int)dangerous | 0x50000000; // GENERIC_ALL and GENERIC_WRITE
            foreach (FileSystemAccessRule rule in security.GetAccessRules(true, true, typeof(SecurityIdentifier)))
            {
                if (rule.AccessControlType != AccessControlType.Allow ||
                    (rule.PropagationFlags & PropagationFlags.InheritOnly) != 0) continue;
                if (!TrustedOwner((SecurityIdentifier)rule.IdentityReference) &&
                    (((int)rule.FileSystemRights & mask) != 0)) return false;
            }
            return true;
        }

        internal static void RequireProtectedTarget(string game)
        {
            game = Path.GetFullPath(game).TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar);
            string root = Path.GetPathRoot(game);
            if (string.IsNullOrEmpty(root) || root.StartsWith(@"\") || new DriveInfo(root).DriveType != DriveType.Fixed ||
                game.Length <= root.Length)
                throw new IOException("The elevated update requires a protected local installation.");
            var checkedDirs = new System.Collections.Generic.HashSet<string>(StringComparer.OrdinalIgnoreCase);
            foreach (string rel in PatchFiles)
            {
                string file = Path.Combine(game, rel);
                var parents = new System.Collections.Generic.Stack<string>();
                string dir = Path.GetDirectoryName(file);
                while (!string.IsNullOrEmpty(dir) && !checkedDirs.Contains(dir))
                {
                    parents.Push(dir);
                    if (string.Equals(dir, root, StringComparison.OrdinalIgnoreCase)) break;
                    dir = Path.GetDirectoryName(dir);
                }
                // Verify parents first so an unprotected directory cannot be swapped during validation.
                while (parents.Count != 0)
                {
                    dir = parents.Pop();
                    bool ancestor = !dir.Equals(game, StringComparison.OrdinalIgnoreCase) &&
                        !dir.StartsWith(game + Path.DirectorySeparatorChar, StringComparison.OrdinalIgnoreCase);
                    RejectReparse(dir);
                    if (!ProtectedAcl(Directory.GetAccessControl(dir), ancestor))
                        throw new IOException("The elevated update requires a protected game folder and parent directories: " + dir);
                    checkedDirs.Add(dir);
                }
                RejectReparse(file);
                if (!ProtectedAcl(File.GetAccessControl(file), false))
                    throw new IOException("The elevated update requires protected game files: " + file);
            }
        }

        // Coordinate patching and launches across launcher instances and Windows sessions.
        internal static Mutex TryAcquireOperation(string name = @"Global\BrainTumbler.PcCdPatch")
        {
            Mutex mutex;
            try
            {
                var security = new MutexSecurity();
                security.SetAccessRuleProtection(true, false);
                security.AddAccessRule(new MutexAccessRule(new SecurityIdentifier(WellKnownSidType.LocalSystemSid, null),
                    MutexRights.FullControl, AccessControlType.Allow));
                security.AddAccessRule(new MutexAccessRule(new SecurityIdentifier(WellKnownSidType.BuiltinAdministratorsSid, null),
                    MutexRights.FullControl, AccessControlType.Allow));
                security.AddAccessRule(new MutexAccessRule(new SecurityIdentifier(WellKnownSidType.AuthenticatedUserSid, null),
                    MutexRights.Synchronize | MutexRights.Modify, AccessControlType.Allow));
                bool created;
                try { mutex = new Mutex(false, name, out created, security); }
                catch (UnauthorizedAccessException)
                {
                    mutex = Mutex.OpenExisting(name, MutexRights.Synchronize | MutexRights.Modify);
                }
                try
                {
                    if (mutex.WaitOne(0)) return mutex;
                }
                catch (AbandonedMutexException) { return mutex; }
                mutex.Dispose();
            }
            catch (UnauthorizedAccessException) { }
            catch (WaitHandleCannotBeOpenedException) { }
            return null;
        }

        internal static void ReleaseOperation(Mutex mutex)
        {
            if (mutex == null) return;
            try { mutex.ReleaseMutex(); }
            finally { mutex.Dispose(); }
        }

        static string StagePath(Guid id)
        {
            return Path.Combine(Environment.SystemDirectory, "BrainTumbler-Patch-" + id.ToString("N"));
        }

        static string CreateProtectedStage(Guid id)
        {
            string parent = Environment.SystemDirectory;
            RejectReparse(parent);
            string path = StagePath(id);
            var security = new DirectorySecurity();
            security.SetAccessRuleProtection(true, false);
            var inheritance = InheritanceFlags.ContainerInherit | InheritanceFlags.ObjectInherit;
            foreach (var sid in new[] { WellKnownSidType.LocalSystemSid, WellKnownSidType.BuiltinAdministratorsSid })
                security.AddAccessRule(new FileSystemAccessRule(new SecurityIdentifier(sid, null),
                    FileSystemRights.FullControl, inheritance, PropagationFlags.None, AccessControlType.Allow));
            if (Directory.Exists(path) || File.Exists(path)) throw new IOException("The patch staging path already exists.");
            Directory.CreateDirectory(path, security);
            return path;
        }

        static string Encode(string value) { return Convert.ToBase64String(Encoding.UTF8.GetBytes(value)); }
        static string Decode(string value) { return Encoding.UTF8.GetString(Convert.FromBase64String(value)); }

        // Elevate the entire operation, including the backup in Program Files.
        internal static string RunElevated(string game, string installer)
        {
            if (GameRunning()) throw new IOException("Close Psychonauts before updating the PC CD installation.");
            Guid stageId = Guid.NewGuid();
            var start = new ProcessStartInfo(System.Windows.Forms.Application.ExecutablePath) {
                Arguments = "--pc-cd-patch-worker " + Encode(game) + " " + Encode(installer) + " " + stageId.ToString("N"),
                UseShellExecute = true, Verb = "runas"
            };
            using (var process = Process.Start(start))
            {
                if (process == null) throw new IOException("The update helper did not start.");
                process.WaitForExit();
                return process.ExitCode == 0 ? Path.Combine(StagePath(stageId), BackupName) : null;
            }
        }

        internal static int RunWorker(string[] args)
        {
            try
            {
                Guid stageId;
                if (args.Length != 4 || !Guid.TryParseExact(args[3], "N", out stageId) || !new WindowsPrincipal(WindowsIdentity.GetCurrent())
                    .IsInRole(WindowsBuiltInRole.Administrator))
                    throw new IOException("Administrator permission is required for the PC CD update.");
                var operation = TryAcquireOperation();
                if (operation == null) throw new IOException("Another launcher is starting the game or updating the PC CD installation.");
                try { Apply(Decode(args[1]), Decode(args[2]), stageId); }
                finally { ReleaseOperation(operation); }
                return 0;
            }
            catch (Exception ex)
            {
                MessageDialog.Show(null, "PC CD Update", ex.Message, Severity.Error);
                return 1;
            }
        }

        // The production caller supplies the fixed patch file list and pinned hash.
        // Keeping the copy separate lets tests exercise it with synthetic files.
        internal static void WriteBackup(string game, string partial, string[] files, string originalHash)
        {
            RejectReparse(partial);
            if (Directory.Exists(partial) || File.Exists(partial))
                throw new IOException("The backup destination already exists.");
            Directory.CreateDirectory(partial);
            var manifest = new StringBuilder();
            manifest.Append("{\n  \"source_exe_sha256\": \"").Append(originalHash)
                .Append("\",\n  \"patch_installer_sha256\": \"").Append(InstallerHash)
                .Append("\",\n  \"files\": {\n");
            for (int i = 0; i < files.Length; ++i)
            {
                string rel = files[i], dst = Path.Combine(partial, rel);
                Directory.CreateDirectory(Path.GetDirectoryName(dst));
                string src = Path.Combine(game, rel);
                RejectReparse(src);
                File.Copy(src, dst, false);
                string digest = Hash(dst);
                if (rel == "Psychonauts.exe" && digest != originalHash)
                    throw new IOException("The original executable changed during backup.");
                manifest.Append("    \"").Append(rel).Append("\": \"").Append(digest)
                    .Append(i + 1 == files.Length ? "\"\n" : "\",\n");
            }
            manifest.Append("  }\n}\n");
            File.WriteAllText(Path.Combine(partial, "manifest.json"), manifest.ToString(), new UTF8Encoding(false));
        }

        internal static void RunInstaller(string executable)
        {
            var start = new ProcessStartInfo(executable) {
                WorkingDirectory = Path.GetDirectoryName(executable), UseShellExecute = true
            };
            using (var process = Process.Start(start))
            {
                if (process == null) throw new IOException("The patch wizard did not start.");
                process.WaitForExit();
                if (process.ExitCode != 0)
                    throw new IOException("The patch wizard exited with code " + process.ExitCode + ".");
            }
        }

        internal static void VerifyPatched(string game)
        {
            if (Hash(Path.Combine(game, "Psychonauts.exe")) != PatchedHash)
                throw new IOException("Version 1.04 was not detected in the selected folder.");
        }

        internal static void Apply(string game, string installer, Guid? stageId = null)
        {
            if (GameRunning()) throw new IOException("Close Psychonauts before updating the PC CD installation.");
            game = Path.GetFullPath(game);
            installer = Path.GetFullPath(installer);
            RejectReparse(game);
            if (!IsUnpatched(game)) throw new IOException("Choose a verified unpatched 2005 PC CD installation.");
            if (Hash(installer) != InstallerHash) throw new IOException("This file does not match the verified official 1.04 patch.");

            foreach (string rel in PatchFiles)
            {
                string src = Path.Combine(game, rel);
                RejectReparse(src);
                if (!File.Exists(src)) throw new FileNotFoundException("A required original file is missing: " + rel);
            }

            RequireProtectedTarget(game);

            string temp = CreateProtectedStage(stageId ?? Guid.NewGuid());
            string executable = Path.Combine(temp, "Psychonauts-v104.exe");
            string backup = Path.Combine(temp, BackupName);
            string partial = backup + ".partial";
            try
            {
                File.Copy(installer, executable, false);
                if (Hash(executable) != InstallerHash) throw new IOException("The copied patch failed verification.");
                WriteBackup(game, partial, PatchFiles, OriginalHash);
                Directory.Move(partial, backup);
                if (!IsUnpatched(game)) throw new IOException("The game changed after backup. Backup: " + backup);
                if (GameRunning()) throw new IOException("Close Psychonauts before updating. Backup: " + backup);
                // Hold the verified executable open without write or delete sharing
                // while the elevated helper launches it.
                using (var locked = File.Open(executable, FileMode.Open, FileAccess.Read, FileShare.Read))
                {
                    if (Hash(executable) != InstallerHash) throw new IOException("The copied patch failed verification.");
                    RunInstaller(executable);
                }
                VerifyPatched(game);
            }
            catch (Exception ex)
            {
                if (Directory.Exists(backup) && !ex.Message.Contains(backup))
                    throw new IOException(ex.Message + "\nBackup: " + backup, ex);
                if (Directory.Exists(partial))
                    throw new IOException(ex.Message + "\nIncomplete backup: " + partial, ex);
                throw;
            }
            finally
            {
                try { if (File.Exists(executable)) File.Delete(executable); Directory.Delete(temp); }
                catch (IOException) { }
                catch (UnauthorizedAccessException) { }
            }
        }
    }
}
