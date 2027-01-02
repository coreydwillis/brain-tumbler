"""Command-line entry point for the shared launcher mod-pack tools."""
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "brain-tumbler"))
from brain_tumbler.core import mod_pack

if __name__ == "__main__":
    sys.exit(mod_pack.main())
else:
    sys.modules[__name__] = mod_pack
