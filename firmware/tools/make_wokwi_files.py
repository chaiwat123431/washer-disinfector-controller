"""Copies the firmware into one flat folder for upload to wokwi.com.

The web editor does not allow folders in file names, so "core/A0Calculator.h"
becomes "A0Calculator.h" and the includes are changed to match.
sketch.ino only exists because Arduino requires it; the code is in main.cpp.

Usage: python3 firmware/tools/make_wokwi_files.py [output folder]
"""

import re
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
DEFAULT_OUTPUT = REPO / "build" / "wokwi"
SOURCES = [
    "core/include/core/*.h",
    "core/src/*.cpp",
    "hal/include/hal/*.h",
    "sim/DemoProgram.*",
    "sim/ThermalModel.*",
    "firmware/src/*",
    "firmware/wokwi/*",
]
GENERATED_NOTE = "// Generated from {path} by make_wokwi_files.py. Edit the original.\n"
INCLUDE = re.compile(r'^(\s*#include\s+")([^"]+)(")', re.MULTILINE)


def collect():
    files = {}
    for pattern in SOURCES:
        matches = sorted(REPO.glob(pattern))
        if not matches:
            sys.exit(f"error: nothing matches {pattern}")
        for path in matches:
            if path.name in files:
                sys.exit(f"error: {path} and {files[path.name]} have the same name")
            files[path.name] = path
    return files


def flatten(path, names):
    text = path.read_text(encoding="utf-8")
    if path.suffix not in (".h", ".cpp"):
        return text

    def flat_include(match):
        target = Path(match.group(2)).name
        if target not in names:
            sys.exit(f"error: {path} includes {match.group(2)}, which is not copied")
        return match.group(1) + target + match.group(3)

    note = GENERATED_NOTE.format(path=path.relative_to(REPO).as_posix())
    return note + INCLUDE.sub(flat_include, text)


def main():
    output = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else DEFAULT_OUTPUT
    files = collect()
    output.mkdir(parents=True, exist_ok=True)

    # A file that was removed from the repo must not stay in the upload.
    stale = [path for path in output.iterdir() if path.name not in files]
    if stale:
        sys.exit("error: unexpected files in the output folder, delete them first:\n  "
                 + "\n  ".join(str(path) for path in stale))

    for name, path in files.items():
        (output / name).write_text(flatten(path, files), encoding="utf-8")
    print(f"{len(files)} files written to {output}")


if __name__ == "__main__":
    main()
