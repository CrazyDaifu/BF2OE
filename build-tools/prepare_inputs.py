"""Import supported Battlefield 2 build inputs without changing the game."""

import argparse
import gzip
import hashlib
import json
from pathlib import Path
from zipfile import BadZipFile
from prepare_ai_inputs import prepare_v022
from prepare_audio_inputs import build_audio_pack, AUDIO_SHA256
from prepare_resource_inputs import AUDIO_PATH, prepare as prepare_resources, write_input, locked_target


ROOT = Path(__file__).resolve().parents[1]
STOCK_EXE_SHA256 = "2f08d8fced27d8512fc0d0681c33a0eb066947af08d156b191744cc89f4ac257"
STOCK_EXE_BYTES = 6_556_160


def stock_executable(game_root):
    source = game_root / "BF2.exe"
    body = source.read_bytes()
    if len(body) != STOCK_EXE_BYTES or hashlib.sha256(body).hexdigest() != STOCK_EXE_SHA256:
        raise ValueError(f"{source} is not the supported unmodified BF2 1.5 B420 executable.")
    return body


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--game-root", type=Path, required=True, help="Path to an unmodified BF2 1.5 B420 installation.")
    args = parser.parse_args()
    game_root = args.game_root.resolve(strict=True)
    if ROOT == game_root or ROOT.is_relative_to(game_root):
        parser.error("Extract the BF2OE source package outside the game installation.")
    try:
        raw = stock_executable(game_root)
        audio = build_audio_pack(game_root / "BF2Audio.dll", ROOT / "work/audio-redux/openal-inputs",
                                 ROOT / "docs/AudioRedux_1.3.0.html")
        prepare_v022(ROOT, game_root / "AIDLL.dll")
        assets = ROOT / "work/resource-pack/r24-source"
        prepare_resources(ROOT, game_root=game_root,
                          crawl_source=assets / "crawl", gesture_source=assets / "gesture")
        write_input(locked_target(ROOT, AUDIO_PATH), audio)
        write_input(locked_target(ROOT, "work/inputs/stock-bf2-150.gz"), gzip.compress(raw, mtime=0))
    except (OSError, ValueError, KeyError, BadZipFile) as exc:
        parser.exit(1, f"BF2 input preparation failed: {exc}\n")
    print(json.dumps({"stockExeSHA256": STOCK_EXE_SHA256, "stockExeBytes": len(raw),
                      "audioReduxArchiveSHA256": AUDIO_SHA256}))


if __name__ == "__main__":
    main()
