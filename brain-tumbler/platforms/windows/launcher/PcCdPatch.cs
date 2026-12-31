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
