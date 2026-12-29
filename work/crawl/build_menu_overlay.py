"""Build the fixed F-00 mainMenu.swf VFS overlay package.

The ZIP intentionally contains only External/FlashMenu/mainMenu.swf and uses a
fixed timestamp/order so its hash is reproducible. The native module stores the
resulting pack/swf sizes and FNV-1a hashes in menu_overlay_bindings.hpp; the host
embeds the same asset as BF2OEMenu.zip and deploys it to BF2OE/resources.

Usage:
    python -X utf8 -B work/crawl/build_menu_overlay.py --swf <mainMenu.swf>
"""
from pathlib import Path
import argparse
import hashlib
import zipfile

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / 'work/bf2-native/Assets/BF2OEMenu.zip'
ENTRY = 'External/FlashMenu/mainMenu.swf'
SWF_BYTES = 2065741
SWF_MD5 = '80637fdbe273953edda63fd9a3d74694'
SWF_SHA256 = '98bd2c263a70b1645d70c90f844f4470f1e5bf5c1a802ab9fe7f7ab8a06d4c76'
SWF_FNV1A = 4189108119


def fnv1a(data):
    value = 2166136261
    for byte in data:
        value = ((value ^ byte) * 16777619) & 0xffffffff
    return value


def build(swf_path, output=OUT):
    swf = Path(swf_path).read_bytes()
    if len(swf) != SWF_BYTES or hashlib.md5(swf).hexdigest() != SWF_MD5 \
            or hashlib.sha256(swf).hexdigest() != SWF_SHA256 \
            or fnv1a(swf) != SWF_FNV1A:
        raise ValueError('mainMenu.swf is not the reviewed F-00 stock-1.5 menu payload')
    output = Path(output)
    output.parent.mkdir(parents=True, exist_ok=True)
    info = zipfile.ZipInfo(ENTRY, date_time=(2026, 12, 29, 0, 0, 0))
    info.compress_type = zipfile.ZIP_STORED
    info.create_system = 0
    info.external_attr = 0
    with zipfile.ZipFile(output, 'w') as archive:
        archive.writestr(info, swf)
    data = output.read_bytes()
    with zipfile.ZipFile(output) as archive:
        if archive.namelist() != [ENTRY] or archive.read(ENTRY) != swf:
            raise ValueError('built menu overlay package content mismatch')
    return {
        'output': str(output), 'packBytes': len(data),
        'packSHA256': hashlib.sha256(data).hexdigest(), 'packFNV1A': fnv1a(data),
        'swfBytes': len(swf), 'swfSHA256': hashlib.sha256(swf).hexdigest(),
        'swfFNV1A': fnv1a(swf),
    }


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--swf', required=True)
    parser.add_argument('--output', default=str(OUT))
    args = parser.parse_args()
    result = build(args.swf, args.output)
    for key, value in result.items():
        print('%s=%s' % (key, value))
