#!/usr/bin/env python3
"""Read-only exact-image/window checks. Never loads or executes the PE/DLL."""
import argparse
import gzip
import hashlib
import json
from pathlib import Path
import struct

EXPECTED_SHA256 = "2f08d8fced27d8512fc0d0681c33a0eb066947af08d156b191744cc89f4ac257"
WINDOWS = {
    "menu_call_and_test": (0x40BDDB, "ff522884c0"),
    "menu_false_destructor_return": (0x40C133, "8d4dece8d5c3ffff5e5b8be55dc21400"),
    "rotation_first_write": (0x4DC66E, "c781e8020000003c1c46"),
    "rotation_defer_return": (0x4DC6B0, "5dc20400"),
    "load_entry_trampoline": (0x4CEA60, "558bec81ecac010000"),
    "load_success_state": (0x4CF048, "c7870001000002000000"),
    "outer_post_menu_call": (0x40CFF9, "e812350300"),
    "original_post_menu_callee": (0x440510, "a081439a00c3"),
}

def verify(path):
    image = gzip.decompress(path.read_bytes())
    sha = hashlib.sha256(image).hexdigest()
    assert sha == EXPECTED_SHA256, f"unknown image SHA256: {sha}"
    pe = struct.unpack_from("<I", image, 0x3C)[0]
    assert image[pe:pe + 4] == b"PE\0\0"
    count = struct.unpack_from("<H", image, pe + 6)[0]
    opt_size = struct.unpack_from("<H", image, pe + 20)[0]
    optional = pe + 24
    assert struct.unpack_from("<H", image, optional)[0] == 0x10B
    base = struct.unpack_from("<I", image, optional + 28)[0]
    assert base == 0x400000
    sections = []
    for i in range(count):
        at = optional + opt_size + 40 * i
        virtual_size, rva, raw_size, raw_at = struct.unpack_from("<4I", image, at + 8)
        sections.append((rva, max(virtual_size, raw_size), raw_size, raw_at))
    verified = []
    for name, (va, expected_hex) in WINDOWS.items():
        rva = va - base
        expected = bytes.fromhex(expected_hex)
        for start, _, raw_size, raw_at in sections:
            if start <= rva and rva + len(expected) <= start + raw_size:
                actual = image[raw_at + rva - start:raw_at + rva - start + len(expected)]
                break
        else:
            raise AssertionError(f"unmapped window {name}")
        assert actual == expected, f"{name}: {actual.hex()} != {expected_hex}"
        verified.append({"name": name, "va": hex(va), "rva": hex(rva), "bytes": actual.hex()})
    return {"image_sha256": sha, "image_base": hex(base), "windows": verified,
            "executed_game_or_dll": False, "native_compiled_or_installed": False}

if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("fixture", type=Path, nargs="?", default=Path(__file__).resolve().parents[2] / "ai-integration-branch/work/inputs/stock-bf2-150.gz")
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    report = verify(args.fixture)
    encoded = json.dumps(report, indent=2) + "\n"
    if args.output:
        args.output.write_text(encoded)
    print(encoded, end="")
