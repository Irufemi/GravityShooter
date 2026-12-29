#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
CompileShaders.py
IrufemiEngine Offline Shader Compiler (Incremental + Multi-threaded)

- Compares each .hlsl file (and all .hlsli headers) against its output .cso timestamp.
- Skips up-to-date shaders unless --force is specified.
- Compiles outdated shaders in parallel via ThreadPoolExecutor.
"""

from concurrent.futures import ThreadPoolExecutor, as_completed
import os
from pathlib import Path
import subprocess
import sys


PROFILE_MAP = {
    ".vs.hlsl": "vs_6_0",
    ".ps.hlsl": "ps_6_0",
    ".cs.hlsl": "cs_6_0",
    ".gs.hlsl": "gs_6_0",
    ".hs.hlsl": "hs_6_0",
    ".ds.hlsl": "ds_6_0",
}


def detect_profile(filename: str) -> str:
    lower = filename.lower()
    for suffix, profile in PROFILE_MAP.items():
        if lower.endswith(suffix):
            return profile
    return ""


def get_latest_hlsli_mtime(search_dirs: list[Path]) -> float:
    latest = 0.0
    for directory in search_dirs:
        if not directory.is_dir():
            continue
        for header in directory.rglob("*.hlsli"):
            try:
                mtime = header.stat().st_mtime
                if mtime > latest:
                    latest = mtime
            except OSError:
                pass
    return latest


def compile_one(
    hlsl_path: Path,
    profile: str,
    output_cso: Path,
    dxc_path: str,
    include_dirs: list[Path],
) -> tuple[Path, int, str]:
    cmd = [
        dxc_path,
        "/Zpr",
        "/O3",
        "/T",
        profile,
        "/E",
        "main",
        str(hlsl_path),
        "/Fo",
        str(output_cso),
    ]
    for inc in include_dirs:
        if inc.is_dir():
            cmd.extend(["-I", str(inc)])

    proc = subprocess.run(cmd, capture_output=True, text=True)
    output_text = (proc.stdout or "") + (proc.stderr or "")
    return hlsl_path, proc.returncode, output_text.strip()


def main() -> int:
    args = [a for a in sys.argv[1:] if a != "--force"]
    force = "--force" in sys.argv[1:]

    if len(args) < 2:
        print("[Error] Usage: CompileShaders.py <ShadersDirectory> <OutputDirectory> [DxcExePath] [--force]")
        return 1

    shaders_dir = Path(args[0]).resolve()
    output_dir = Path(args[1]).resolve()
    dxc_path = args[2] if len(args) >= 3 and args[2].strip() else "dxc.exe"

    if not shaders_dir.is_dir():
        print(f"[Info] Shaders directory not found (skipping): {shaders_dir}")
        return 0

    repo_root = Path(__file__).resolve().parent.parent
    engine_shaders_dir = (repo_root / "project" / "IrufemiEngine" / "EngineResources" / "shaders").resolve()

    include_dirs = [shaders_dir]
    if engine_shaders_dir != shaders_dir:
        include_dirs.append(engine_shaders_dir)

    output_dir.mkdir(parents=True, exist_ok=True)
    latest_hlsli_mtime = get_latest_hlsli_mtime(include_dirs)

    tasks: list[tuple[Path, str, Path]] = []
    skipped_up_to_date = 0
    skipped_unknown = 0

    for hlsl_path in sorted(shaders_dir.rglob("*.hlsl")):
        profile = detect_profile(hlsl_path.name)
        if not profile:
            skipped_unknown += 1
            continue

        output_cso = output_dir / f"{hlsl_path.stem}.cso"
        if not force and output_cso.is_file():
            try:
                cso_mtime = output_cso.stat().st_mtime
                src_mtime = max(hlsl_path.stat().st_mtime, latest_hlsli_mtime)
                if cso_mtime >= src_mtime:
                    skipped_up_to_date += 1
                    continue
            except OSError:
                pass

        tasks.append((hlsl_path, profile, output_cso))

    if not tasks:
        print(f"[DXC] All shaders up to date ({skipped_up_to_date} skipped) in {shaders_dir.name}.")
        return 0

    workers = max(1, min(len(tasks), os.cpu_count() or 4))
    print(f"[DXC] Compiling {len(tasks)} shader(s) with {workers} worker(s) ({skipped_up_to_date} up-to-date skipped)...")

    failed = False
    with ThreadPoolExecutor(max_workers=workers) as executor:
        futures = [
            executor.submit(compile_one, hlsl_path, profile, output_cso, dxc_path, include_dirs)
            for hlsl_path, profile, output_cso in tasks
        ]
        for future in as_completed(futures):
            hlsl_path, returncode, msg = future.result()
            if returncode != 0:
                failed = True
                print(f"[Error] Failed to compile {hlsl_path.name} (exit={returncode}):", file=sys.stderr)
                if msg:
                    print(msg, file=sys.stderr)
            else:
                print(f"[DXC] Compiled {hlsl_path.name}")

    if failed:
        return 1

    print(f"[DXC] Successfully compiled {len(tasks)} shader(s).")
    return 0


if __name__ == "__main__":
    sys.exit(main())
