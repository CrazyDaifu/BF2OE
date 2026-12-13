"""Restore the pinned BF2OE resource and AudioRedux inputs from local copies."""

import argparse
import hashlib
from io import BytesIO
import json
from pathlib import Path
import re
import runpy
import struct
import tempfile
import zipfile
import zlib


LOCK = Path(__file__).with_name("resource_pack_r24.json")
PACK_PATH = "work/inputs/BF2OE.resources.zip"
AUDIO_PATH = "work/bf2-native/Assets/BF2AudioRedux-1.3.0.zip"
PACK_KEY = "BF2OE.resources.zip"
AUDIO_KEY = "BF2OE.AudioRedux.1.3.0.zip"
ZIP_DATE_TIME = (2026, 10, 22, 4, 12, 46)
ZIP_EXTERNAL_ATTR = 0o600 << 16
BINDINGS = (
    "work/resource-pack/artifacts/0.4.0/resource_bindings.hpp",
    "work/drop/resource_bindings.hpp",
    "work/crawl/resource_bindings.hpp",
    "work/crawl/crawl_bindings.hpp",
)


def checked(body, size, sha256, label):
    actual_sha = hashlib.sha256(body).hexdigest()
    if len(body) != size or actual_sha != sha256.lower():
        raise ValueError(f"{label} does not match the pinned input ({len(body)} bytes, SHA-256 {actual_sha})")
    return body


def read_lock():
    return json.loads(LOCK.read_text(encoding="utf-8"))


def known_pack(body, lock):
    return checked(body, lock["archiveBytes"], lock["archiveSha256"], PACK_KEY)


def known_audio(body):
    from prepare_audio_inputs import normalize_audio_zip

    return normalize_audio_zip(body)


def get_member(source, name):
    if source.is_dir():
        target = source / name
        if not target.resolve(strict=True).is_relative_to(source.resolve(strict=True)):
            raise ValueError(f"{name} resolves outside {source}")
        return target.read_bytes()
    with zipfile.ZipFile(source) as archive:
        matches = [info for info in archive.infolist() if info.filename == name]
        if len(matches) != 1:
            raise ValueError(f"Expected exactly one {name!r} member in {source}")
        return archive.read(matches[0])


def stock_collision(game_root, lock, info):
    name = lock["stockCollisionPath"].casefold()
    game_mod = game_root / "mods/bf2"
    found = []
    for archive_name in ("Objects_client.zip", "Objects_server.zip"):
        filepath = game_mod / archive_name
        if not filepath.exists():
            continue
        with zipfile.ZipFile(filepath) as archive:
            matches = [member for member in archive.infolist() if member.filename.casefold() == name]
            if len(matches) > 1:
                raise ValueError(f"Ambiguous original M4 collision mesh in {filepath}")
            if matches:
                found.append((filepath, archive.read(matches[0])))
    for filepath, body in found:
        if len(body) == info["bytes"] and hashlib.sha256(body).hexdigest() == info["sha256"]:
            return body
    raise ValueError(
        f"No matching original M4 collision mesh in {game_mod}/Objects_client.zip or Objects_server.zip."
    )


def make_metadata(lock):
    manifest = lock["manifest"]
    catalog = json.dumps(
        manifest["assets"], sort_keys=True, separators=(",", ":"), ensure_ascii=True
    ).encode("ascii")
    digest = hashlib.sha256(catalog).digest()
    fields = (manifest["nativeIdentity"]["formatVersion"], manifest["resourceApiVersion"],
              manifest["packRevision"], len(manifest["assets"]))
    return {
        "meta/manifest.json": json.dumps(manifest, separators=(",", ":"), ensure_ascii=True).encode("ascii"),
        "meta/native.identity": b"BF2NMRP1" + struct.pack("<4I", *fields) + digest,
        "meta/version.txt": (f'{manifest["packVersion"]}\npackRevision={manifest["packRevision"]}\n'
                             f'resourceApiVersion={manifest["resourceApiVersion"]}\n').encode("ascii"),
    }


def build_pack(game_root, crawl_source, gesture_source, lock):
    members = make_metadata(lock)
    for name, info in lock["members"].items():
        kind = info["kind"]
        if kind == "collision":
            data = stock_collision(game_root, lock, info)
        else:
            data = get_member({"crawl": crawl_source, "gesture": gesture_source}[kind], name)
        members[name] = checked(data, info["bytes"], info["sha256"], name)
    output = BytesIO()
    with zipfile.ZipFile(output, "w") as archive:
        for name, data in sorted(members.items()):
            info = zipfile.ZipInfo(name, ZIP_DATE_TIME)
            info.create_system = 0
            info.external_attr = ZIP_EXTERNAL_ATTR
            archive.writestr(info, data, compress_type=zipfile.ZIP_DEFLATED, compresslevel=6)
    body = output.getvalue()
    if hashlib.sha256(body).hexdigest() != lock["archiveSha256"]:
        raise ValueError(
            f"Resource ZIP member hashes passed but container bytes differ (compression {zlib.ZLIB_RUNTIME_VERSION}); "
            "use Python 3.14.3 Windows x64 with zlib-ng 1.3.1, or import the local pinned ZIP."
        )
    return known_pack(body, lock)


def verify_pack_bindings(checkout, lock):
    manifest = checkout / "work/resource-pack/artifacts/0.4.0/RESOURCE_PACK.json"
    metadata = json.loads(manifest.read_text(encoding="utf-8-sig"))
    identity = make_metadata(lock)["meta/native.identity"]
    expected_fields = {
        "sha256": lock["archiveSha256"],
        "assetFNV1a": lock["stockCollisionFNV1a"],
        "nativeIdentityHex": identity.hex(),
        "packRevision": lock["manifest"]["packRevision"],
        "packVersion": lock["manifest"]["packVersion"],
    }
    for field, expected in expected_fields.items():
        if metadata[field] != expected:
            raise ValueError(f"{manifest}: wrong {field}")
    identity_bytes = ",".join(map(str, identity)).encode("ascii")
    for path in BINDINGS:
        contents = (checkout / path).read_bytes()
        if identity_bytes not in contents:
            raise ValueError(f"{path}: native identity differs from the R24 archive manifest")
    for path in BINDINGS[:3]:
        contents = (checkout / path).read_bytes()
        found = re.search(rb"\bPackCollisionFNV=(\d+)u;", contents)
        if not found or int(found[1]) != lock["stockCollisionFNV1a"]:
            raise ValueError(f"{path}: collision checksum differs from the R24 archive manifest")
    if any((checkout / path).read_bytes() != (checkout / BINDINGS[0]).read_bytes() for path in BINDINGS[1:3]):
        raise ValueError("Drop, crawl and resource-pack binding headers differ")


def locked_target(root, name):
    target = root / name
    if not target.resolve().is_relative_to(root):
        raise ValueError(f"{target} resolves outside {root}")
    return target


def write_input(target, data):
    if target.is_file() and target.read_bytes() == data:
        return
    target.parent.mkdir(parents=True, exist_ok=True)
    pending = None
    try:
        with tempfile.NamedTemporaryFile(dir=target.parent, delete=False) as handle:
            pending = Path(handle.name)
            handle.write(data)
        pending.replace(target)
    finally:
        if pending is not None:
            pending.unlink(missing_ok=True)


def split_local_pack(bundle, output, lock):
    output = output.resolve()
    body = known_pack(bundle.read_bytes(), lock)
    with zipfile.ZipFile(BytesIO(body)) as archive:
        for name, info in lock["members"].items():
            if info["kind"] == "collision":
                continue
            target = locked_target(output, f'{info["kind"]}/{name}')
            write_input(target, archive.read(name))


def host_resources(checkout, host):
    # Static .NET CLI metadata reading. Never launches the input EXE.
    reader = runpy.run_path(str(checkout / "build-tools/verify_embedded.py"))["embedded"]
    members = reader(host)
    return {key: members[key] for key in (PACK_KEY, AUDIO_KEY) if key in members}


def prepare(checkout, *, game_root=None, crawl_source=None, gesture_source=None, resource_zip=None,
            audio_zip=None, legacy_host=None):
    checkout = checkout.resolve(strict=True)
    lock = read_lock()
    pack = audio = None
    if any((game_root, crawl_source, gesture_source)):
        if not all((game_root, crawl_source, gesture_source)) or resource_zip:
            raise ValueError("Supply --game-root, --crawl-source and --gesture-source together, or --resource-zip.")
        game_root = game_root.resolve(strict=True)
        if checkout == game_root or checkout.is_relative_to(game_root):
            raise ValueError("The build checkout must be outside the game installation.")
        pack = build_pack(game_root, crawl_source, gesture_source, lock)
    elif resource_zip:
        pack = known_pack(resource_zip.read_bytes(), lock)
    if audio_zip:
        audio = known_audio(audio_zip.read_bytes())
    if legacy_host and (pack is None or audio is None):
        embedded = host_resources(checkout, legacy_host)
        if pack is None:
            pack = known_pack(embedded[PACK_KEY], lock)
        if audio is None:
            audio = known_audio(embedded[AUDIO_KEY])

    if pack is None and audio is None:
        raise ValueError("Select at least one resource or audio input.")
    if pack is not None:
        verify_pack_bindings(checkout, lock)
    paths = {key: locked_target(checkout, key) for key, data in ((PACK_PATH, pack), (AUDIO_PATH, audio))
             if data is not None}
    for path, data in ((PACK_PATH, pack), (AUDIO_PATH, audio)):
        if data is not None:
            write_input(paths[path], data)
    return list(paths)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--checkout", type=Path, default=Path(__file__).resolve().parents[1])
    subcommands = parser.add_subparsers(dest="mode", required=True)
    restore = subcommands.add_parser("prepare", help="Prepare one or both local build inputs.")
    restore.add_argument("--game-root", type=Path)
    restore.add_argument("--crawl-source", type=Path)
    restore.add_argument("--gesture-source", type=Path)
    restore.add_argument("--resource-zip", type=Path)
    restore.add_argument("--audio-zip", type=Path)
    restore.add_argument("--legacy-host", type=Path)
    split = subcommands.add_parser("split-local-r24", help="Copy non-stock BAF and motion files into time-independent build directories.")
    split.add_argument("--resource-zip", type=Path, required=True)
    split.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    try:
        if args.mode == "split-local-r24":
            split_local_pack(args.resource_zip, args.output, read_lock())
        else:
            print("\n".join(prepare(args.checkout, game_root=args.game_root, crawl_source=args.crawl_source,
                                    gesture_source=args.gesture_source, resource_zip=args.resource_zip,
                                    audio_zip=args.audio_zip, legacy_host=args.legacy_host)))
    except (OSError, ValueError, KeyError, zipfile.BadZipFile) as exc:
        parser.exit(1, f"Resource input preparation failed: {exc}\n")


if __name__ == "__main__":
    main()
