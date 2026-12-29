#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
VerifyStaticRuntime.py
Verifies that a Release executable is statically linked (/MT) and does not depend
on Visual C++ Redistributable runtime DLLs (VCRUNTIME140.dll, MSVCP140.dll, etc.).
"""

import argparse
import fnmatch
import os
from pathlib import Path
import shutil
import subprocess
import sys


FORBIDDEN_DLL_PATTERNS = [
    "vcruntime*.dll",
    "msvcp*.dll",
    "concrt*.dll",
    "vcomp*.dll",
    "ucrtbased.dll",
    "api-ms-win-crt-*.dll",
]


def find_dumpbin() -> str | None:
    on_path = shutil.which("dumpbin.exe") or shutil.which("dumpbin")
    if on_path:
        return on_path

    vswhere = Path(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)")) / (
        r"Microsoft Visual Studio\Installer\vswhere.exe"
    )
    if vswhere.is_file():
        proc = subprocess.run(
            [
                str(vswhere),
                "-latest",
                "-prerelease",
                "-products",
                "*",
                "-requires",
                "Microsoft.VisualStudio.Component.VC.Tools.x86.x64",
                "-property",
                "installationPath",
            ],
            capture_output=True,
            text=True,
        )
        install_path = proc.stdout.strip()
        if install_path:
            msvc_root = Path(install_path) / "VC" / "Tools" / "MSVC"
            if msvc_root.is_dir():
                for candidate in sorted(msvc_root.glob("*/bin/Hostx64/x64/dumpbin.exe"), reverse=True):
                    if candidate.is_file():
                        return str(candidate)
    return None


def parse_dependents(dumpbin_output: str) -> list[str]:
    dlls: list[str] = []
    in_section = False
    for raw_line in dumpbin_output.splitlines():
        line = raw_line.strip()
        if "Image has the following dependencies:" in line:
            in_section = True
            continue
        if in_section:
            if not line:
                if dlls:
                    break
                continue
            if line.lower().endswith(".dll"):
                dlls.append(line)
            elif line.startswith("Summary"):
                break
    return dlls


def main() -> int:
    parser = argparse.ArgumentParser(description="Verify Release executable uses static CRT (/MT).")
    parser.add_argument("exe_path", type=Path, help="Path to Release .exe to inspect.")
    args = parser.parse_args()

    exe_path = args.exe_path.resolve()
    if not exe_path.is_file():
        print(f"[Error] Executable not found: {exe_path}", file=sys.stderr)
        return 1

    dumpbin = find_dumpbin()
    if not dumpbin:
        print("[Error] dumpbin.exe not found. Ensure MSVC build tools are installed.", file=sys.stderr)
        return 1

    proc = subprocess.run([dumpbin, "/dependents", str(exe_path)], capture_output=True, text=True)
    if proc.returncode != 0:
        print(f"[Error] dumpbin failed (exit={proc.returncode}):\n{proc.stdout}\n{proc.stderr}", file=sys.stderr)
        return 1

    dlls = parse_dependents(proc.stdout)
    forbidden_found: list[str] = []
    for dll in dlls:
        lower = dll.lower()
        if any(fnmatch.fnmatch(lower, pat) for pat in FORBIDDEN_DLL_PATTERNS):
            forbidden_found.append(dll)

    print(f"[VerifyStaticRuntime] Inspected: {exe_path.name}")
    print(f"[VerifyStaticRuntime] Imported DLLs ({len(dlls)}): {', '.join(dlls)}")

    if forbidden_found:
        print(
            "[VerifyStaticRuntime] FAILED: Dynamic VC++ runtime dependency detected: "
            + ", ".join(forbidden_found),
            file=sys.stderr,
        )
        return 1

    print("[VerifyStaticRuntime] OK: No VC++ Redistributable runtime DLL dependencies found (/MT verified).")
    return 0


if __name__ == "__main__":
    sys.exit(main())
