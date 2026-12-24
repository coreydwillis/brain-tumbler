from __future__ import annotations

BUNDLED_NAMES = "nigger\nniggers\nnigga\nniggas\nfaggot\nfaggots\nkike\nchink\nspic\ntranny\nretard\nretarded\nwhite power\nwhite supremacy\nheil hitler\nsieg heil\ngas the jews\nkill all jews\nneo nazi\nkill yourself\nkillyourself\ngo die\nkys\ni will kill you\ni will rape you\nrape\nrapist\ndox you\nswat you\nfuck\nfucker\nfucking\nmotherfucker\nshit\nbullshit\nshithead\nasshole\nbitch\ncunt\ndickhead\ncock\npussy\nblowjob\nporn\npornhub\nhentai\nchild porn\nsend nudes\nbrain tumbler staff\nbrain tumbler admin\nofficial brain tumbler\nsteam support\nsend password\nfree steam keys\nnig ger\nn i g g e r\nnigg er\nnigguh\nnig guh\nfag got\nf a g g o t\nfa ggot\nwhite p o w e r\ns i e g heil"

import re
import time
import urllib.parse
import urllib.request
from pathlib import Path

from . import VERSION

USER_AGENT = f"BrainTumbler/{VERSION}"

DEFAULT_WORDLIST_URL = "https://raw.githubusercontent.com/coreydwillis/brain-tumbler/main/moderation/blocked-names.txt"
TRUSTED_WORDLIST_HOSTS = frozenset({"raw.githubusercontent.com"})
CACHE_PATH = Path.home() / ".local" / "share" / "brain-tumbler-multiplayer" / "names_v1.txt"
CACHE_TTL_SECONDS = 7 * 24 * 3600
MAX_WORDLIST_BYTES = 512 * 1024
MAX_WORDLIST_ENTRIES = 20000

_LEET_MAP = str.maketrans(
    {
        "@": "a",
        "4": "a",
        "3": "e",
        "1": "i",
        "0": "o",
        "$": "s",
        "5": "s",
        "7": "t",
    }
)


def is_trusted_wordlist_url(url: str) -> bool:
    try:
        parsed = urllib.parse.urlsplit(url)
    except ValueError:
        return False
    return (
        parsed.scheme == "https"
        and (parsed.hostname or "").lower() in TRUSTED_WORDLIST_HOSTS
        and bool(parsed.path)
        and ".." not in parsed.path
    )


_UNSUPPORTED_NAME = re.compile(
    r"[\x00-\x1f\x7f-\x9f|\u00ad\u061c\u200b-\u200f\u2028-\u202e\u2060-\u206f\ufeff"
    r"\ufdd0-\ufdef\U000e0000-\U000e007f]"
)

def valid_public_name(value: str, limit: int) -> bool:
    try:
        return (len(value.encode("utf-8")) <= limit and not _UNSUPPORTED_NAME.search(value)
                and all(ord(char) & 0xffff < 0xfffe for char in value))
    except UnicodeEncodeError:
        return False

def normalize_for_filter(text: str) -> str:
    narrow = "".join(chr(ord(c) - 0xfee0) if "\uff01" <= c <= "\uff5e" else c for c in (text or ""))
    lowered = narrow.lower().translate(_LEET_MAP)
    cleaned = re.sub(r"[^a-z0-9]+", " ", lowered)
    return " ".join(cleaned.split())


class CommunityWordFilter:
    """Whole-word and multi-word phrase filter backed by an external cached blocklist."""

    def __init__(self, cache_path: Path = CACHE_PATH, source_url: str = DEFAULT_WORDLIST_URL):
        self.cache_path = cache_path
        self.source_url = source_url
        self._single_words: set[str] = set()
        self._phrases: list[str] = []
        self.load_from_text(BUNDLED_NAMES)

    @property
    def entry_count(self) -> int:
        return len(self._single_words) + len(self._phrases)

    def load_from_text(self, text: str) -> int:
        words: set[str] = set()
        phrases: list[str] = []
        for raw_line in (text or "").splitlines():
            if len(words) + len(phrases) >= MAX_WORDLIST_ENTRIES:
                break
            line = raw_line.strip()
            if not line or line.startswith("#"):
                continue
            norm = normalize_for_filter(line)
            if len(norm) < 2:
                continue
            if " " in norm:
                phrases.append(norm)
            else:
                words.add(norm)
        if not words and not phrases:
            return 0
        self._single_words = words
        self._phrases = phrases
        self._loaded = True
        return self.entry_count

    def load_cached(self) -> bool:
        try:
            if self.cache_path.is_file():
                return self.load_from_text(self.cache_path.read_text(encoding="utf-8", errors="ignore")) > 0
        except OSError:
            pass
        return False

    def refresh_async_safe(self, force: bool = False) -> bool:
        """Loads fresh local cache or fetches the external community list over HTTPS."""
        try:
            if not force and self.cache_path.is_file():
                age = time.time() - self.cache_path.stat().st_mtime
                if age < CACHE_TTL_SECONDS:
                    return self.load_cached()
        except OSError:
            pass

        if not is_trusted_wordlist_url(self.source_url):
            return self.load_cached()

        try:
            req = urllib.request.Request(self.source_url, headers={"User-Agent": USER_AGENT})
            with urllib.request.urlopen(req, timeout=8) as resp:
                raw = resp.read(MAX_WORDLIST_BYTES + 1)
                if len(raw) > MAX_WORDLIST_BYTES:
                    return self.load_cached()
                text = raw.decode("utf-8", errors="ignore")
                if self.load_from_text(text) > 0:
                    try:
                        self.cache_path.parent.mkdir(parents=True, exist_ok=True)
                        self.cache_path.write_text(text, encoding="utf-8")
                    except OSError:
                        pass
                    return True
        except Exception:
            return self.load_cached()
        return self.load_cached()

    def contains_blocked(self, candidate: str) -> bool:
        if not self._loaded:
            self.load_cached()
        if not self._single_words and not self._phrases:
            return False
        norm = normalize_for_filter(candidate)
        if not norm:
            return False
        padded = f" {norm} "
        for phrase in self._phrases:
            if f" {phrase} " in padded:
                return True
        for tok in norm.split():
            if tok in self._single_words:
                return True
        compact = norm.replace(" ", "")
        if len(compact) >= 4 and compact in self._single_words:
            return True
        return False
