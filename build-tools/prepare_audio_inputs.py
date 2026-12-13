"""Recreate the AudioRedux BF2 frontend locally and pack it with the pinned OpenAL pair."""

import hashlib
from io import BytesIO
import json
from pathlib import Path
import zipfile

from prepare_resource_inputs import checked


RECIPE = Path(__file__).with_name("audio_frontend_recipe.json")
AUDIO_BYTES = 1_225_756
AUDIO_SHA256 = "6b8a32e7ccba694d02fc77383cd0a0ce3872d7c4d967d405b971b48f04ba0956"
AUDIO_GUIDE = "\u4f7f\u7528\u8bf4\u660e.html"
AUDIO_FRONTEND = "BF2Audio.dll"
AUDIO_MEMBERS = {
    AUDIO_FRONTEND: (397_312, "d82917ae4b99ada2fa67889b4cb8a91900676012ef5d2bd119669f8224e567bc"),
    "BF2OpenAL.dll": (140_288, "55c83c65e22a17a38591a1ea79ef9c64932c6c8e49f1ca939365cc1675524c15"),
    "BF2OpenAL_EAXBase.dll": (1_915_392, "1bb45d148caa589d9d2f8e49a89740a57cb8a774cfc296ef12e0592682173387"),
    AUDIO_GUIDE: (38_409, "1fba389c2f386c6d517f15ec84586d7ee4e9681ad84ea36640d121d36fb835ca"),
}


def apply_frontend_recipe(frontend):
    body = frontend
    for stage in json.loads(RECIPE.read_text(encoding="utf-8")):
        name = f"AudioRedux {stage['name']}"
        checked(body, stage["inputBytes"], stage["inputSha256"], f"{name} frontend input")
        transformed = bytearray(body.ljust(stage["outputBytes"], b"\0"))
        previous_end = 0
        for offset, hex_bytes in stage["edits"]:
            patch = bytes.fromhex(hex_bytes)
            end = offset + len(patch)
            if offset < previous_end or end > len(transformed):
                raise ValueError(f"{name} invalid delta range at offset {offset}")
            transformed[offset:end] = patch
            previous_end = end
        body = bytes(transformed)
        checked(body, stage["outputBytes"], stage["outputSha256"], f"{name} frontend result")
    return body


def package_audio(members):
    buffer = BytesIO()
    with zipfile.ZipFile(buffer, "w") as archive:
        for name, (size, digest) in AUDIO_MEMBERS.items():
            date_time = (2026, 11, 1, 11, 30, 42) if name == AUDIO_GUIDE else (2026, 10, 28, 17, 18, 14)
            info = zipfile.ZipInfo(f"BF2AudioRedux/{name}", date_time)
            info.create_system = 0
            info.external_attr = 2176188416
            archive.writestr(info, checked(members[name], size, digest, name),
                             compress_type=zipfile.ZIP_DEFLATED, compresslevel=6)
    return checked(buffer.getvalue(), AUDIO_BYTES, AUDIO_SHA256, "AudioRedux ZIP (Windows Python 3.14.3)")


def build_audio_pack(stock_frontend, openal_files, guide):
    members = {name: (openal_files / name).read_bytes() for name in
               ("BF2OpenAL.dll", "BF2OpenAL_EAXBase.dll")}
    members[AUDIO_GUIDE] = guide.read_bytes()
    members[AUDIO_FRONTEND] = apply_frontend_recipe(stock_frontend.read_bytes())
    return package_audio(members)


def normalize_audio_zip(body):
    digest = hashlib.sha256(body).hexdigest()
    if digest == AUDIO_SHA256 and len(body) == AUDIO_BYTES:
        return body
    with zipfile.ZipFile(BytesIO(body)) as archive:
        names = {f"BF2AudioRedux/{name}" for name in AUDIO_MEMBERS}
        if set(archive.namelist()) != names or len(archive.infolist()) != len(names):
            raise ValueError("AudioRedux archive does not contain the four expected members")
        return package_audio({name: archive.read(f"BF2AudioRedux/{name}") for name in AUDIO_MEMBERS})
