using System;
using System.Diagnostics;
using System.IO;
using System.Security.Cryptography;
using System.Text;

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
                if ((File.Exists(p) || Directory.Exists(p)) &&
                    (File.GetAttributes(p) & FileAttributes.ReparsePoint) != 0)
                    throw new IOException("A linked path cannot be used for this backup: " + p);
                if (Path.GetPathRoot(p) == p) break;
            }
        }

        internal static bool IsUnpatched(string game)
        {
            try { return !string.IsNullOrWhiteSpace(game) && Hash(Path.Combine(game, "Psychonauts.exe")) == OriginalHash; }
            catch (Exception) { return false; }
        }

        internal static void Apply(string game, string installer)
        {
            game = Path.GetFullPath(game);
            installer = Path.GetFullPath(installer);
            RejectReparse(game);
            if (!IsUnpatched(game)) throw new IOException("Choose a verified unpatched 2005 PC CD installation.");
            if (Hash(installer) != InstallerHash) throw new IOException("This file does not match the verified official 1.04 patch.");
            string backup = Path.Combine(game, BackupName);
            RejectReparse(backup);
            if (Directory.Exists(backup) || File.Exists(backup))
                throw new IOException("A backup already exists. Keep it safe and move it before making another backup: " + backup);

            foreach (string rel in PatchFiles)
            {
                string src = Path.Combine(game, rel);
                RejectReparse(src);
                if (!File.Exists(src)) throw new FileNotFoundException("A required original file is missing: " + rel);
            }

            string temp = Path.Combine(Path.GetTempPath(), "brain-tumbler-patch-" + Guid.NewGuid().ToString("N"));
            Directory.CreateDirectory(temp);
            string executable = Path.Combine(temp, "Psychonauts-v104.exe");
            string partial = backup + ".partial-" + Guid.NewGuid().ToString("N");
            try
            {
                File.Copy(installer, executable, false);
                if (Hash(executable) != InstallerHash) throw new IOException("The copied patch failed verification.");
                Directory.CreateDirectory(partial);
                var manifest = new StringBuilder();
                manifest.Append("{\n  \"source_exe_sha256\": \"").Append(OriginalHash)
                    .Append("\",\n  \"patch_installer_sha256\": \"").Append(InstallerHash)
                    .Append("\",\n  \"files\": {\n");
                for (int i = 0; i < PatchFiles.Length; ++i)
                {
                    string rel = PatchFiles[i], dst = Path.Combine(partial, rel);
                    Directory.CreateDirectory(Path.GetDirectoryName(dst));
                    File.Copy(Path.Combine(game, rel), dst, false);
                    string digest = Hash(dst);
                    if (rel == "Psychonauts.exe" && digest != OriginalHash)
                        throw new IOException("The original executable changed during backup.");
                    manifest.Append("    \"").Append(rel).Append("\": \"").Append(digest)
                        .Append(i + 1 == PatchFiles.Length ? "\"\n" : "\",\n");
                }
                manifest.Append("  }\n}\n");
                File.WriteAllText(Path.Combine(partial, "manifest.json"), manifest.ToString(), new UTF8Encoding(false));
                Directory.Move(partial, backup);
                if (!IsUnpatched(game)) throw new IOException("The game changed after backup. Backup: " + backup);
                var start = new ProcessStartInfo(executable) {
                    WorkingDirectory = game, UseShellExecute = true, Verb = "runas"
                };
                // Hold the verified executable open without write or delete sharing
                // while Windows launches it with administrator permission.
                using (var locked = File.Open(executable, FileMode.Open, FileAccess.Read, FileShare.Read))
                {
                    if (Hash(executable) != InstallerHash) throw new IOException("The copied patch failed verification.");
                    using (var process = Process.Start(start))
                    {
                        if (process == null) throw new IOException("The patch wizard did not start. Backup: " + backup);
                        process.WaitForExit();
                        if (process.ExitCode != 0) throw new IOException("The patch wizard exited with code " + process.ExitCode + ". Backup: " + backup);
                    }
                }
                if (Hash(Path.Combine(game, "Psychonauts.exe")) != PatchedHash)
                    throw new IOException("Version 1.04 was not detected in the selected folder. Backup: " + backup);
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
