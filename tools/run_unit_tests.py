#!/usr/bin/env python3
"""Build and run hardware-independent regression tests with sanitizers."""
import os
import re
import shlex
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

    flags = subprocess.check_output([
        "make", "-s", "--eval=print-kern-cflags:;@echo $(KERN_CFLAGS)",
        "print-kern-cflags",
    ], cwd=ROOT, text=True)
    baseline_object = str(Path(tmp) / "baseline-bios.o")
    subprocess.run([
        "gcc", "-march=x86-64-v3", *shlex.split(flags), "-Iboot/bios",
        "-Iinclude", "-c", "boot/bios/stage2_main.c", "-o", baseline_object,
    ], cwd=ROOT, check=True)
    assembly = subprocess.check_output(["objdump", "-d", baseline_object], text=True)
    if re.search(r"\b(shrx|shlx|sarx|andn|bzhi|bextr|pdep|pext|mulx|rorx|lzcnt|tzcnt)\b",
                 assembly):
        raise RuntimeError("Baseline BIOS object contains non-baseline ISA instructions")
    print("PASS: explicit baseline ISA overrides an x86-64-v3 compiler default")

subprocess.run([os.environ.get("PYTHON", "python3"), "tools/test_iso.py"],
               cwd=ROOT, check=True)
