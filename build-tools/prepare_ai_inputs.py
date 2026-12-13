"""Prepare BF2OE's pinned V022 and build its bridge core in a developer checkout."""

import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile


STOCK_SIZE = 1507328
STOCK_SHA256 = "4f56fa54a540e91844fa654cf25b09e261463b66db58bb1498f540df197db00b"
V022_SIZE = 1544192
V022_SHA256 = "e8963ae258bf97ab9858949285d41e7985abf64c9a901a48f27884f4e162cb81"
V022_PATHS = (
    "work/ai-service/releases/published/V022/AIDLL.dll",
    "work/bf2-native/Assets/BF2OE.AIDLL.V022.dll",
)
BRIDGE_DIR = "work/ai-service/source/candidates/ai-aidll-bridge-20261024"
PATCH = Path(__file__).with_name("v022-stock-edits.json")


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def checkout_path(root, relative):
    path = (root / relative).resolve()
    if not path.is_relative_to(root):
        raise ValueError(f"Build destination escapes the developer checkout: {relative}")
    return path


def reconstruct_v022(original):
    if len(original) != STOCK_SIZE or sha256(original) != STOCK_SHA256:
        raise ValueError(f"Unsupported AIDLL.dll: expected the original stock SHA-256 {STOCK_SHA256}.")

    patch = json.loads(PATCH.read_text(encoding="utf-8"))
    if patch["schema"] != 1 or patch["stockSha256"] != STOCK_SHA256 or patch["v022Sha256"] != V022_SHA256:
        raise ValueError("Unexpected V022 patch identity.")

    output = bytearray(V022_SIZE)
    output[:STOCK_SIZE] = original
    end = 0
    for row in patch["edits"]:
        if "stockOffset" in row:
            start, length = row["stockOffset"], row["length"]
            if start < 0 or length <= 0 or start + length > STOCK_SIZE:
                raise ValueError("V022 patch stock copy exceeds the original image.")
            data = original[start:start + length]
        else:
            data = bytes.fromhex(row["bytes"])
        offset = row["offset"]
        if not data or offset < end or offset + len(data) > V022_SIZE:
            raise ValueError("V022 patch edits overlap or exceed the output image.")
        end = offset + len(data)
        output[offset:end] = data
    if sha256(output) != V022_SHA256:
        raise ValueError("Reconstructed V022 does not match the required runtime image.")
    return output


def prepare_v022(package_root, stock_aidll):
    root = Path(package_root).resolve(strict=True)
    stock = Path(stock_aidll).resolve(strict=True)
    targets = [checkout_path(root, path) for path in V022_PATHS]
    if stock in targets:
        raise ValueError("The stock input and generated V022 output must be separate files.")
    output = reconstruct_v022(stock.read_bytes())
    for target in targets:
        if target.exists() and sha256(target.read_bytes()) != V022_SHA256:
            raise ValueError(f"Unexpected existing V022 input: {target.relative_to(root)}.")
    for target in targets:
        if not target.exists():
            target.parent.mkdir(parents=True, exist_ok=True)
            with tempfile.TemporaryDirectory(prefix="v022-", dir=target.parent) as temp:
                staged = Path(temp) / target.name
                staged.write_bytes(output)
                staged.replace(target)
    return tuple(targets)


def compile_bridge_core(package_root, cl, link):
    import pefile

    root = Path(package_root).resolve(strict=True)
    bridge = checkout_path(root, BRIDGE_DIR)
    source = bridge / "bridge_core.cpp"
    if not source.is_file():
        raise FileNotFoundError(source)
    destination = checkout_path(root, f"{BRIDGE_DIR}/bridge_core.dll")
    scratch = checkout_path(root, "temp")
    scratch.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="aidll-core-", dir=scratch) as temp:
        work = Path(temp)
        obj = work / "bridge_core.obj"
        dll = work / "bridge_core.dll"
        subprocess.run(
            [str(cl), "/nologo", "/std:c++17", "/O2", "/W4", "/WX", "/GS-", "/GR-", "/Oi",
             "/Zl", "/c", f"/Fo{obj}", str(source)],
            cwd=work, check=True)
        subprocess.run(
            [str(link), "/nologo", "/DLL", "/NOENTRY", "/NODEFAULTLIB", "/MACHINE:X86",
             "/SAFESEH:NO", "/DYNAMICBASE", f"/OUT:{dll}", str(obj)],
            cwd=work, check=True)
        pe = pefile.PE(data=dll.read_bytes())
        exports = pe.DIRECTORY_ENTRY_EXPORT.symbols if hasattr(pe, "DIRECTORY_ENTRY_EXPORT") else ()
        if (pe.FILE_HEADER.Machine != 0x14C or getattr(pe, "DIRECTORY_ENTRY_IMPORT", ()) or
                not any(symbol.name == b"_BF2AIBridgeControl@4" for symbol in exports)):
            raise ValueError("Bridge core must be x86, import-free and export BF2AIBridgeControl.")
        dll.replace(destination)
    return destination


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, required=True, help="Developer checkout root")
    parser.add_argument("--stock-aidll", type=Path, required=True, help="Exact original game AIDLL.dll")
    args = parser.parse_args()
    for target in prepare_v022(args.root, args.stock_aidll):
        print(f"{target}: {V022_SHA256}")


if __name__ == "__main__":
    main()
