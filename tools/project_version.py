"""Read the version from the same header used by the bootloader and kernel."""
from pathlib import Path
import re

HEADER = Path(__file__).resolve().parents[1] / "include/jaros/version.h"
match = re.search(r'^#define JAROS_VERSION_STRING "([0-9]+\.[0-9]+\.[0-9]+)"$',
                  HEADER.read_text(), re.MULTILINE)
if not match:
    raise RuntimeError("Missing or invalid JAROS_VERSION_STRING")
VERSION = match.group(1)
