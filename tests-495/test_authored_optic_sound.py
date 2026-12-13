"""Exercise generic optic cue selection against the x86 input and profile code."""
from pathlib import Path
import os
import runpy
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[1]


if __name__ == "__main__":
    sys.path.insert(0, str(ROOT / "build-tools"))
    build = runpy.run_path(str(ROOT / "build-tools/build.py"))
    build["find_tools"]()
    with tempfile.TemporaryDirectory(prefix="authored-optic-sound-", dir=ROOT / "temp") as tmp:
        scratch = Path(tmp)
        dll = scratch / "fixture.dll"
        subprocess.run(["cl.exe", "/nologo", "/LD", "/O2", "/MT", "/std:c++14", "/EHsc", "/utf-8",
                        "/I" + str(ROOT / "work/native/action_core"), "/Fe" + str(dll),
                        str(Path(__file__).with_name("authored_optic_sound_fixture.cpp")),
                        "/link", "/machine:x86", "/NOIMPLIB", "/EXPORT:Run=_Run@16"],
                       cwd=scratch, check=True, timeout=60)
        runner = Path(os.environ["WINDIR"]) / "SysWOW64/rundll32.exe"
        subprocess.run([str(runner), f"{dll},Run"], cwd=scratch, check=True, timeout=30)
        count, failure = (scratch / "authored-optic-sound-fixture.txt").read_text(encoding="ascii").splitlines()
        assert not failure, failure
        print(f"Generic optic sound: {count} x86 fixture checks passed.")
