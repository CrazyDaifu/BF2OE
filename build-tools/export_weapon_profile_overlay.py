"""Export the current MCX resource overlay.

This creates a complete, separately selectable object-tree overlay. It never
installs files into BF2 and never removes unrelated files from an output tree.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import sys


ROOT = Path(__file__).resolve().parent.parent
REGISTRY = ROOT / "build-tools" / "weapon-profiles.json"

README = """# MCX 武器配置资源

`Objects/Weapons/Handheld/RIF_MCX_MULTI/` 下是本版 MCX 的配套 INI、动画图和本次修订的一人称动画。
与游戏资源合并时，INI 放入武器的 `BF2OE` 子目录，BAF 放入同一武器的 `Animations/1p` 子目录。

本版的 INI 只使用当前语法。可用选项与迁移说明见内置武器动作教程。
资源包只更新 MCX，其他武器的旧 INI 在迁移前暂不生效。
"""


def read_registry():
    doc = json.loads(REGISTRY.read_text(encoding="utf-8-sig"))
    profiles = doc.get("profiles")
    if not isinstance(profiles, list) or not profiles:
        raise ValueError("weapon-profiles.json has no profiles")
    return profiles


def safe_project_path(path: Path) -> Path:
    lexical = Path(os.path.abspath(path))
    if not lexical.is_relative_to(ROOT):
        raise ValueError("Output must remain inside the project: " + str(path))
    cursor = ROOT
    for part in lexical.relative_to(ROOT).parts:
        cursor = cursor / part
        if cursor.is_symlink():
            raise ValueError("Symbolic links are not allowed in overlay paths: " + str(cursor))
    resolved = lexical.resolve()
    if not resolved.is_relative_to(ROOT):
        raise ValueError("Resolved path escapes the project: " + str(path))
    return lexical


def expected_files(root: Path):
    result = {}
    readme = README
    for row in read_registry():
        if row["symbol"] != "Mcx":
            continue
        graph_source = safe_project_path(ROOT / "build-tools" / row["source"])
        if not graph_source.is_file():
            raise ValueError("Missing registered graph source: " + row["source"])
        graph_rel = Path(row["graph"])
        profile_rel = Path(row["profile"])
        profile_source_rel = Path(row["source"]).parent / "BF2OE" / profile_rel.name
        profile_source = safe_project_path(ROOT / "build-tools" / profile_source_rel)
        if not profile_source.is_file():
            raise ValueError("Missing canonical profile source: " + profile_source_rel.as_posix())
        profile_body = profile_source.read_bytes()
        assets = [(graph_rel, graph_source.read_bytes()), (profile_rel, profile_body)]
        animation_dir = graph_source.parent / "Animations" / "1p"
        for path in sorted(animation_dir.glob("*.baf")):
            relative = graph_rel.parent / "Animations" / "1p" / path.name
            assets.append((relative, safe_project_path(path).read_bytes()))
        tweak = graph_source.with_name(profile_rel.stem + ".tweak")
        if tweak.is_file():
            assets.append((graph_rel.parent / tweak.name, safe_project_path(tweak).read_bytes()))
            readme += "\n配套 `.tweak` 登记 INI 使用的音效模板，WAV 位于武器的 `sounds` 目录。\n"
        for path in sorted((graph_source.parent / "sounds").glob("*.wav")):
            assets.append((graph_rel.parent / "sounds" / path.name, safe_project_path(path).read_bytes()))
        for relative, body in assets:
            if relative.is_absolute() or ".." in relative.parts:
                raise ValueError("Unsafe registered output path: " + relative.as_posix())
            destination = safe_project_path(root / relative)
            result[destination] = body
    result[safe_project_path(root / "README.md")] = readme.encode("utf-8")
    return result


def check_output(root: Path) -> dict:
    root = safe_project_path(root)
    expected = expected_files(root)
    mismatches = []
    for destination, body in expected.items():
        if not destination.is_file():
            mismatches.append(destination.relative_to(ROOT).as_posix() + ": missing")
        elif destination.read_bytes() != body:
            mismatches.append(destination.relative_to(ROOT).as_posix() + ": differs from registered source")
    return {"ok": not mismatches, "mismatches": mismatches,
            "files": [{"path": p.relative_to(ROOT).as_posix(), "bytes": len(b),
                       "sha256": hashlib.sha256(b).hexdigest()} for p, b in sorted(expected.items())]}


def export(root: Path) -> dict:
    root = safe_project_path(root)
    expected = expected_files(root)
    # Create only expected files; leave every unrelated entry untouched.
    for destination, body in expected.items():
        destination.parent.mkdir(parents=True, exist_ok=True)
        destination.write_bytes(body)
    return check_output(root)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, default=Path("ProfileTemplates/WeaponOverlay"),
                        help="project-relative output directory (default: ProfileTemplates/WeaponOverlay)")
    parser.add_argument("--check", action="store_true", help="verify exact expected files without writing")
    args = parser.parse_args()
    root = args.output if args.output.is_absolute() else ROOT / args.output
    report = check_output(root) if args.check else export(root)
    print(json.dumps(report, ensure_ascii=False, indent=2))
    if not report["ok"]:
        return 1
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, ValueError, KeyError, TypeError) as error:
        print("WEAPON_PROFILE_OVERLAY_FAILED: " + str(error), file=sys.stderr)
        raise SystemExit(1)
