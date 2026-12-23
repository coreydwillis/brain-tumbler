"""Checks the Flatpak's own build tools by building and running the Recomp engine's stack test, without the game.

    flatpak run --command=python3 io.github.coreydwillis.PsychonautsLauncher - < scripts/test_recomp_tools.py
"""
import subprocess
import sys
import tempfile

sys.path.insert(0, "/app/share/psychonauts-launcher")
from psychonauts_launcher.core import recomp  # noqa: E402

env = recomp.build_environment()
assert env is not None, "The Flatpak has no build tools"
with tempfile.TemporaryDirectory() as folder:
    def run(*command: str) -> None:
        print("+", *command, flush=True)
        subprocess.run(command, cwd=folder, env=env, check=True)

    run("python3", "-c", "import pefile, capstone")
    run("innoextract", "--version")
    run("7zz", "i")
    run("git", "init", "-q", ".")
    run("git", "fetch", "-q", "--depth", "1",
        "https://github.com/coreydwillis/psychonauts-decomp.git", recomp.PINNED_DECOMP_COMMIT)
    run("git", "checkout", "-q", "FETCH_HEAD")
    run("cmake", "-S", "recomp", "-B", "out", "-DCMAKE_C_COMPILER=gcc", "-DCMAKE_CXX_COMPILER=g++")
    run("cmake", "--build", "out", "--parallel")
    run("out/test_stacks")
print("The Flatpak can build the Recomp engine.")
