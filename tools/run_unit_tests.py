#!/usr/bin/env python3
"""Build and run hardware-independent regression tests with sanitizers."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory(prefix="jaros-unit-") as tmp:
    binary = str(Path(tmp) / "unit-tests")
    subprocess.run([
        os.environ.get("CC", "gcc"), "-std=gnu17", "-O1", "-g",
        "-Wall", "-Wextra", "-Werror", "-fno-pie", "-no-pie",
        "-fsanitize=address,undefined", "-I.", "-Iinclude",
        "tools/unit_tests.c", "shell/parser.c", "shell/history.c",
        "kernel/mm/pmm.c", "kernel/drivers/mkboot.c", "kernel/drivers/ata.c",
        "-o", binary,
    ], cwd=ROOT, check=True)
    subprocess.run([binary], cwd=ROOT, check=True)

subprocess.run([os.environ.get("PYTHON", "python3"), "tools/test_iso.py"],
               cwd=ROOT, check=True)
