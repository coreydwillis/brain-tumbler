"""Check Windows bundled mod staging without launching the game."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
CSC = Path(os.environ.get("WINDIR", "")) / "Microsoft.NET/Framework/v4.0.30319/csc.exe"
COMPILER = str(CSC) if os.name == "nt" and CSC.is_file() else shutil.which("mcs")


class BundledModsTests(unittest.TestCase):
    @unittest.skipUnless(COMPILER and (os.name == "nt" or shutil.which("mono")), "no C# runtime")
    def test_staging_respects_snapshot_and_existing_files(self):
        with tempfile.TemporaryDirectory() as folder:
            program = Path(folder) / "test.exe"
            subprocess.run([
                COMPILER, "/nologo", f"/out:{program}",
                str(ROOT / "platforms/windows/launcher/BundledMods.cs"),
                str(ROOT / "brain-tumbler/tests/native/test_bundled_mods.cs"),
            ], check=True)
            subprocess.run([
                *([] if os.name == "nt" else ["mono"]), str(program), str(Path(folder) / "fixture"),
            ], check=True)
