"""Starts multiplayer on Linux.

Its files are installed with the launcher, in a folder beside it. The launcher saves its settings
first and brain-tumbler-multiplayer reads them from the same config file, so the display, camera and
controller settings are the same with multiplayer on or off.
"""
from __future__ import annotations

import os
import subprocess
from pathlib import Path

LAUNCHER_DIR = Path(__file__).resolve().parents[2]


def find_multiplayer(launcher_dir: Path = LAUNCHER_DIR) -> Path | None:
    """The program that starts multiplayer, or None when the installation is incomplete."""
    for folder in ("brain-tumbler-multiplayer", "launcher"):  # installed, or in the source checkout
        program = launcher_dir.parent / folder / "brain-tumbler-multiplayer"
        if program.is_file():
            return program
    return None


def launch(program: Path, game_dir: str | Path | None, host_file: Path | None = None, password: str = "", *, shared: str = "") -> subprocess.Popen:
    """Starts Psychonauts on the multiplayer menu, or hosting with a setup when there's a `host_file`.
    Without a `game_dir` it starts Recomp, which it finds through the launcher's settings.

    The password goes in the environment, so it's never in a file or in the list of running programs."""
    command = [str(program), *(["--game-dir", str(game_dir)] if game_dir else [])]
    env = {key: value for key, value in os.environ.items() if key not in ("BRAIN_TUMBLER_HOST_FILE", "BRAIN_TUMBLER_HOST_PASSWORD")}
    env.pop("BT_SHARED_BRAIN", None)
    if shared and host_file is None:
        env["BT_SHARED_BRAIN"] = shared
    if host_file is not None:
        command += ["--host", str(host_file)]
        if password:
            env["BRAIN_TUMBLER_HOST_PASSWORD"] = password
    return subprocess.Popen(
        command, env=env,
        stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True,
    )
