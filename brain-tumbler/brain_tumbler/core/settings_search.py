"""Rank settings without changing values or navigating while the user types."""
import re

from .settings_search_data import CATALOG


def words(text: str) -> list[str]:
    return re.findall(r"[a-z0-9]+", text.lower())


def search(query: str) -> list[tuple[str, str, str]]:
    tokens = words(query)
    if not tokens:
        return []
    phrase = " ".join(tokens)
    matches = []
    for index, item in enumerate(CATALOG):
        tab, title, keywords = item
        name = " ".join(words(title))
        haystack = " ".join((name, tab, keywords)).lower()
        if all(token in haystack for token in tokens):
            rank = (0 if name.startswith(phrase) else 1 if phrase in name
                    else 2 if all(token in name for token in tokens) else 3)
            matches.append((rank, index, item))
    return [item for _, _, item in sorted(matches)[:12]]
