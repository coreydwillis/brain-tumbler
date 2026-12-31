"""Exercise the Windows patch backup code with synthetic files only."""
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


@unittest.skipUnless(sys.platform == "win32", "Windows launcher test")
class PcCdWindowsTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.temp.cleanup)
        cls.root = Path(cls.temp.name)
        compiler = Path(os.environ["WINDIR"]) / "Microsoft.NET/Framework/v4.0.30319/csc.exe"
        if not compiler.is_file():
            raise unittest.SkipTest("Windows .NET Framework compiler unavailable")
        harness = cls.root / "Check.cs"
        harness.write_text("""
using System;
using System.IO;
namespace BrainTumbler {
    enum Severity { Error }
    static class MessageDialog {
        public static void Show(object owner, string title, string text, Severity severity) {
            throw new Exception("Unexpected dialog: " + text);
        }
    }
    class Check {
        static int Main(string[] args) {
            if (args.Length == 0) return int.Parse(Environment.GetEnvironmentVariable("PC_CD_TEST_EXIT") ?? "7");
            if (args[0] == "protected-acl") {
                var acl = new System.Security.AccessControl.DirectorySecurity();
                var admin = new System.Security.Principal.SecurityIdentifier("S-1-5-32-544");
                var everyone = new System.Security.Principal.SecurityIdentifier("S-1-1-0");
                acl.SetOwner(admin);
                acl.AddAccessRule(new System.Security.AccessControl.FileSystemAccessRule(everyone,
                    System.Security.AccessControl.FileSystemRights.AppendData, System.Security.AccessControl.AccessControlType.Allow));
                if (!PcCdPatch.ProtectedAcl(acl, true) || PcCdPatch.ProtectedAcl(acl, false)) return 2;
                acl.AddAccessRule(new System.Security.AccessControl.FileSystemAccessRule(everyone,
                    System.Security.AccessControl.FileSystemRights.WriteData, System.Security.AccessControl.AccessControlType.Allow));
                return PcCdPatch.ProtectedAcl(acl, true) ? 3 : 0;
            }
            if (args[0] == "protect") {
                try { PcCdPatch.RequireProtectedTarget(args[1]); return 0; }
                catch (Exception ex) { Console.Error.WriteLine(ex.Message); return 2; }
            }
            if (args[0] == "lock-child") {
                var operation = PcCdPatch.TryAcquireOperation(args[1]);
                if (operation == null) return 2;
                PcCdPatch.ReleaseOperation(operation);
                return 0;
            }
            if (args[0] == "lock-test") {
                var operation = PcCdPatch.TryAcquireOperation(args[1]);
                if (operation == null) return 3;
                string exe = System.Diagnostics.Process.GetCurrentProcess().MainModule.FileName;
                Func<int> child = () => {
                    using (var p = System.Diagnostics.Process.Start(exe, "lock-child " + args[1])) {
                        p.WaitForExit(); return p.ExitCode;
                    }
                };
                int blocked = child();
                PcCdPatch.ReleaseOperation(operation);
                return blocked == 2 && child() == 0 ? 0 : 4;
            }
            if (args[0] == "launch") {
                Environment.SetEnvironmentVariable("PC_CD_TEST_EXIT", args[1]);
                try { PcCdPatch.RunInstaller(System.Diagnostics.Process.GetCurrentProcess().MainModule.FileName); return 0; }
                catch (IOException) { return 2; }
            }
            if (args[0] == "verify") {
                try { PcCdPatch.VerifyPatched(args[1]); return 1; }
                catch (IOException) { return 0; }
            }
            if (args[0] == "inspect") {
                return PcCdPatch.IsUnpatched(args[1]) ? 1 : 0;
            }
            if (args[0] == "reject") {
                try { PcCdPatch.Apply(args[1], args[2]); return 1; }
                catch (IOException) { return 0; }
            }
            try {
                PcCdPatch.WriteBackup(args[1], args[2],
                    new string[] { "Psychonauts.exe", "sub/file.txt" }, args[3]);
                return 0;
            } catch (IOException) { return 2; }
        }
    }
}
""", encoding="utf-8")
        source = Path(__file__).resolve().parents[1] / "platforms/windows/launcher/PcCdPatch.cs"
        cls.exe = cls.root / "check.exe"
        subprocess.run([str(compiler), "/nologo", "/reference:System.Windows.Forms.dll",
                        "/out:" + str(cls.exe), str(harness), str(source)], check=True,
                       capture_output=True, text=True)

    def run_check(self, *args):
        return subprocess.run([str(self.exe), *map(str, args)], capture_output=True).returncode

    def test_backup_manifest_and_refusal_to_overwrite(self):
        game = self.root / "game"
        (game / "sub").mkdir(parents=True)
        (game / "Psychonauts.exe").write_bytes(b"synthetic exe")
        (game / "sub/file.txt").write_bytes(b"synthetic file")
        digest = hashlib.sha256(b"synthetic exe").hexdigest()
        backup = self.root / "backup"
        self.assertEqual(self.run_check("backup", game, backup, digest), 0)
        manifest = json.loads((backup / "manifest.json").read_text(encoding="utf-8"))
        self.assertEqual(manifest["source_exe_sha256"], digest)
        for name, expected in manifest["files"].items():
            self.assertEqual(hashlib.sha256((backup / name).read_bytes()).hexdigest(), expected)
        self.assertEqual(self.run_check("backup", game, backup, digest), 2)
        self.assertEqual(self.run_check("inspect", game), 0)
        self.assertEqual(self.run_check("reject", game, game / "Psychonauts.exe"), 0)

    def test_protected_acl_rejects_unprivileged_writes(self):
        self.assertEqual(self.run_check("protected-acl"), 0)

    def test_cross_process_operation_lock(self):
        import uuid
        name = r"Local\BrainTumbler.PcCdPatch.Test." + uuid.uuid4().hex
        self.assertEqual(self.run_check("lock-test", name), 0)

    def test_installer_exit_and_post_patch_check(self):
        self.assertEqual(self.run_check("launch", "0", self.root), 0)
        self.assertEqual(self.run_check("launch", "7", self.root), 2)
        game = self.root / "unpatched"
        game.mkdir()
        (game / "Psychonauts.exe").write_bytes(b"synthetic")
        self.assertEqual(self.run_check("verify", game), 0)

    def test_linked_source_is_rejected(self):
        game = self.root / "linked"
        (game / "sub").mkdir(parents=True)
        (game / "Psychonauts.exe").write_bytes(b"synthetic exe")
        target = self.root / "outside.txt"
        target.write_bytes(b"outside")
        try:
            (game / "sub/file.txt").symlink_to(target)
        except OSError:
            self.skipTest("Creating Windows symlinks requires permission")
        digest = hashlib.sha256(b"synthetic exe").hexdigest()
        self.assertEqual(self.run_check("backup", game, self.root / "linked-backup", digest), 2)

    def test_changed_original_is_rejected(self):
        game = self.root / "changed"
        (game / "sub").mkdir(parents=True)
        (game / "Psychonauts.exe").write_bytes(b"changed")
        (game / "sub/file.txt").write_bytes(b"file")
        self.assertEqual(self.run_check("backup", game, self.root / "partial", "0" * 64), 2)


if __name__ == "__main__":
    unittest.main()
