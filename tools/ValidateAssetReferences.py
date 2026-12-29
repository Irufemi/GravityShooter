#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
ValidateAssetReferences.py
IrufemiEngine JSON Asset Reference Validator

Scans JSON files under resources/ and verifies that referenced Prefabs, Models,
Textures, Audio files, and GameData files exist on disk.
"""

import argparse
import json
from pathlib import Path
import sys


ASSET_EXTENSIONS = {
    ".json",
    ".prefab",
    ".obj",
    ".gltf",
    ".glb",
    ".png",
    ".jpg",
    ".jpeg",
    ".dds",
    ".bmp",
    ".tga",
    ".wav",
    ".mp3",
    ".ogg",
    ".ttf",
    ".otf",
}

SKIP_JSON_NAMES = {
    "pso_manifest.json",
    "settings.json",
    "settings_local.json",
}


def resolve_candidate_paths(
    key: str,
    value: str,
    app_res_dir: Path,
    engine_res_dir: Path,
) -> list[Path]:
    normalized = value.replace("\\", "/").strip()
    candidates: list[Path] = []

    if normalized.lower().startswith("resources/"):
        rel = normalized[len("resources/"):]
        candidates.append(app_res_dir / rel)
        candidates.append(engine_res_dir / rel)
    elif normalized.lower().startswith("engineresources/"):
        rel = normalized[len("engineresources/"):]
        candidates.append(engine_res_dir / rel)
    else:
        key_lower = key.lower()
        if "model" in key_lower or normalized.lower().endswith((".obj", ".gltf", ".glb")):
            candidates.append(app_res_dir / "model" / normalized)
            candidates.append(engine_res_dir / "model" / normalized)
            candidates.append(app_res_dir / normalized)
            candidates.append(engine_res_dir / normalized)
        elif "texture" in key_lower or normalized.lower().endswith((".png", ".jpg", ".jpeg", ".dds")):
            candidates.append(app_res_dir / "texture" / normalized)
            candidates.append(app_res_dir / "textures" / normalized)
            candidates.append(engine_res_dir / "texture" / normalized)
            candidates.append(app_res_dir / normalized)
            candidates.append(engine_res_dir / normalized)
        elif "prefab" in key_lower:
            name = normalized if normalized.lower().endswith(".json") else f"{normalized}.json"
            candidates.append(app_res_dir / "prefabs" / name)
            candidates.append(app_res_dir / normalized)
        else:
            candidates.append(app_res_dir / normalized)
            candidates.append(engine_res_dir / normalized)

    return candidates


def is_asset_reference(key: str, value: str) -> bool:
    v = value.strip()
    if not v or v.startswith("http://") or v.startswith("https://"):
        return False
    lower_v = v.lower()
    lower_k = key.lower()
    if lower_k == "target prefabs":
        return True
    if any(lower_v.endswith(ext) for ext in ASSET_EXTENSIONS):
        return True
    if lower_v.startswith("resources/") or lower_v.startswith("engineresources/"):
        return True
    return False


def validate_json_node(
    node,
    json_file: Path,
    json_path: str,
    app_res_dir: Path,
    engine_res_dir: Path,
    checked: list[int],
    missing: list[tuple[Path, str, str]],
) -> None:
    if isinstance(node, dict):
        for k, v in node.items():
            child_path = f"{json_path}.{k}" if json_path else k
            if isinstance(v, str) and is_asset_reference(k, v):
                if k.lower() == "target prefabs":
                    for item in [s.strip() for s in v.split(",") if s.strip()]:
                        checked[0] += 1
                        candidates = resolve_candidate_paths("prefab", item, app_res_dir, engine_res_dir)
                        if not any(c.exists() for c in candidates):
                            missing.append((json_file, child_path, item))
                else:
                    checked[0] += 1
                    candidates = resolve_candidate_paths(k, v, app_res_dir, engine_res_dir)
                    if not any(c.exists() for c in candidates):
                        missing.append((json_file, child_path, v))
            else:
                validate_json_node(v, json_file, child_path, app_res_dir, engine_res_dir, checked, missing)
    elif isinstance(node, list):
        for idx, item in enumerate(node):
            validate_json_node(
                item,
                json_file,
                f"{json_path}[{idx}]",
                app_res_dir,
                engine_res_dir,
                checked,
                missing,
            )


def main() -> int:
    repo_root = Path(__file__).resolve().parent.parent
    parser = argparse.ArgumentParser(description="Validate JSON asset references.")
    parser.add_argument(
        "--json-dir",
        type=Path,
        default=repo_root / "project" / "Application_solo" / "resources",
        help="Directory containing JSON resources to validate.",
    )
    parser.add_argument(
        "--engine-res-dir",
        type=Path,
        default=repo_root / "project" / "IrufemiEngine" / "EngineResources",
        help="EngineResources directory.",
    )
    args = parser.parse_args()

    app_res_dir = args.json_dir.resolve()
    engine_res_dir = args.engine_res_dir.resolve()

    if not app_res_dir.is_dir():
        print(f"[Error] Directory not found: {app_res_dir}", file=sys.stderr)
        return 1

    checked = [0]
    missing: list[tuple[Path, str, str]] = []
    json_files = sorted(app_res_dir.rglob("*.json"))

    for json_file in json_files:
        if json_file.name.lower() in SKIP_JSON_NAMES:
            continue
        try:
            data = json.loads(json_file.read_text(encoding="utf-8"))
        except Exception as exc:
            print(f"[Error] Failed to parse JSON {json_file}: {exc}", file=sys.stderr)
            return 1
        validate_json_node(data, json_file, "", app_res_dir, engine_res_dir, checked, missing)

    if missing:
        print(f"[ValidateAssetReferences] Found {len(missing)} broken reference(s) out of {checked[0]} checked:")
        for jf, jpath, ref in missing:
            rel_jf = jf.relative_to(repo_root) if jf.is_relative_to(repo_root) else jf
            print(f"  [MISSING] {rel_jf} :: {jpath} -> {ref}")
        return 1

    print(
        f"[ValidateAssetReferences] OK: {len(json_files)} JSON files scanned, "
        f"{checked[0]} asset references verified (0 missing)."
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
