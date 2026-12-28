#!/usr/bin/env python3
"""Fetch the exact paraLLEl-GS checkout used by the experimental GPU GS backend (PERF_012).

The backend is opt-in (CMake -DDMC_ENABLE_PGS=ON) and lives on the experimental branch only. This script clones
Arntzen-Software/parallel-gs at the pinned commit, initialises only the submodules the standalone library build needs
(Granite, and inside Granite: volk and Vulkan-Headers) and verifies every commit. Nothing is copied into this
repository: pass the resulting directory to CMake with -DDMC_PGS_SOURCE_DIR=<dest>.

Third-party licences (not changed by this project): paraLLEl-GS LGPL-3.0-or-later (COPYING.LGPLv3), Granite MIT,
volk MIT, Vulkan-Headers Apache-2.0 / MIT.

Usage:
  python scripts/fetch_parallel_gs.py <dest>            # clone (if missing) and verify
  python scripts/fetch_parallel_gs.py <dest> --verify   # verify an existing checkout only, no network
"""
from __future__ import annotations

import argparse
import subprocess
import sys
from pathlib import Path

REPO = "https://github.com/Arntzen-Software/parallel-gs.git"
# Must match DMC_PGS_COMMIT / DMC_PGS_GRANITE_COMMIT in the root CMakeLists.txt.
PINS = [
    ("", "cc6184af7e0c03da603045ca371ffa5dae9b0655"),
    ("Granite", "16e7395f6a4858c1783dbf6f521f90b9d5f82ac5"),
    ("Granite/third_party/volk", "47cddf7ed97b94118a08aacb548a411188e016cc"),
    ("Granite/third_party/khronos/vulkan-headers", "11d6898377797e07dbd543aaaa367e4465074597"),
]
GRANITE_SUBMODULES = ["third_party/volk", "third_party/khronos/vulkan-headers"]


def git(*args: str, cwd: Path | None = None, capture: bool = False) -> str:
    cmd = ["git", *args]
    print("+", " ".join(cmd), f"(in {cwd})" if cwd else "", flush=True)
    res = subprocess.run(cmd, cwd=cwd, check=True, text=True, stdout=subprocess.PIPE if capture else None)
    return (res.stdout or "").strip()


def head(path: Path) -> str:
    res = subprocess.run(["git", "-C", str(path), "rev-parse", "HEAD"], text=True, stdout=subprocess.PIPE,
                         stderr=subprocess.DEVNULL)
    return res.stdout.strip() if res.returncode == 0 else ""


def verify(dest: Path) -> bool:
    ok = True
    for rel, want in PINS:
        got = head(dest / rel) if (dest / rel).exists() else ""
        state = "OK" if got == want else "MISMATCH"
        ok &= got == want
        print(f"{state:8} {rel or '.':45} {got or '(missing)'}  expected {want}")
    if ok:
        dirty = subprocess.run(["git", "-C", str(dest), "status", "--porcelain", "--ignore-submodules=none"],
                               text=True, stdout=subprocess.PIPE).stdout.strip()
        if dirty:
            print("WARNING: checkout has local modifications:\n" + dirty)
            ok = False
    return ok


def fetch(dest: Path) -> None:
    if not (dest / ".git").exists():
        if dest.exists() and any(dest.iterdir()):
            sys.exit(f"{dest} exists, is not empty and is not a git checkout; refusing to touch it")
        git("clone", "--no-checkout", REPO, str(dest))
    git("fetch", "origin", PINS[0][1], cwd=dest)
    git("checkout", "--detach", PINS[0][1], cwd=dest)
    git("submodule", "update", "--init", "Granite", cwd=dest)
    git("submodule", "update", "--init", *GRANITE_SUBMODULES, cwd=dest / "Granite")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("dest", type=Path, help="checkout directory (keep it outside the tracked tree, e.g. analysis/local/ext/parallel-gs)")
    ap.add_argument("--verify", action="store_true", help="only verify an existing checkout")
    a = ap.parse_args()
    dest = a.dest.resolve()
    if not a.verify:
        fetch(dest)
    ok = verify(dest)
    if ok:
        print(f"\nparaLLEl-GS ready. Configure with:\n  -DDMC_ENABLE_PGS=ON -DDMC_PGS_SOURCE_DIR={dest.as_posix()}")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
