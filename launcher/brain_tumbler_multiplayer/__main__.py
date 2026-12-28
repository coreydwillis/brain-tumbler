"""Multiplayer on Linux: start Psychonauts on its own multiplayer menu.

There is no launcher window, only a setup window when the game's folder isn't known. Hosting, joining and every setting are in the game
(docs/in-game-menu.md), and docs/launcher-to-game.md lists where the old launcher's options went.
The shared logic stays in core.py, network_helpers.py and the other modules here.
"""
from __future__ import annotations

import argparse
import os
import sys
from pathlib import Path

from . import discord_join, starter


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Start Psychonauts with Brain Tumbler multiplayer")
    parser.add_argument("--game-dir", default=None, help="Path to the Psychonauts folder")
    parser.add_argument("--choose-game", action="store_true", help="Choose which copy of Psychonauts to use")
    parser.add_argument("--join", default=None, help="An online invite, braintumbler:// link or PSY code to join")
    parser.add_argument("--host", default=None, metavar="FILE", help="Host with a setup exported from Brain Tumbler")
    parser.add_argument("uri", nargs="?", default=None, help="A braintumbler:// link or invite to join")
    parser.add_argument("--discord-join", action="store_true", help=argparse.SUPPRESS)
    parser.add_argument("--launcher", action="store_true", help=argparse.SUPPRESS)  # old shortcuts; there's no window now
    args = parser.parse_args(argv)

    discord_launch = bool(args.discord_join or (args.uri and discord_join.is_discord_launch_arg(args.uri)))
    uri = None if (args.uri and discord_join.is_discord_launch_arg(args.uri)) else args.uri
    join = args.join or uri
    if starter.is_menu_link(join):
        join = None

    if args.host:
        # A running game takes this link without doing anything
        if starter.give_to_running_game("braintumbler://menu", timeout=2.0):
            from . import dialogs

            dialogs.show_error("Psychonauts is already running. Close it first.")
            return 1
        os.environ["BRAIN_TUMBLER_HOST_FILE"] = str(Path(args.host).expanduser().absolute())  # the game reads it
        join = None

    # Discord starts multiplayer through this link when a friend presses Join
    discord_join.register_launch_handler()
    if discord_launch and not join:
        join = starter.wait_for_discord_invite()

    if join and starter.give_to_running_game(join):
        return 0
    # No invite came, and a running game hears about the Join from Discord itself. It takes the menu
    # link without doing anything, which shows that it's running.
    if discord_launch and not join and starter.give_to_running_game("braintumbler://menu"):
        return 0

    # A folder that was asked for wins
    recomp_dir = None if args.choose_game or args.game_dir else starter.recomp_game_dir()
    game_dir = recomp_dir or starter.known_game_dir(args.game_dir)
    if game_dir is None or args.choose_game:
        from . import setup_window

        game_dir = setup_window.choose_game(game_dir)
        if game_dir is None:
            return 1
        starter.remember_game_dir(game_dir)

    error = starter.start_game(game_dir, join, in_recomp=recomp_dir is not None)
    if error is None:
        return 0
    from . import dialogs

    dialogs.show_error(error)
    return 1


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
