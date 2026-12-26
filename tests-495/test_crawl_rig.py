"""Exercise the crawl rig classifier and real PlanePre/PlanePost in an x86 DLL."""
from pathlib import Path
import os
import subprocess
import tempfile

from test_default_side_crosshair import vc_environment

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent


def run():
    env, compiler = vc_environment()
    temp_root = next(
        (p / "temp" for p in ROOT.parents if p.name == "BF2NativeModifier"), ROOT / "temp"
    )
    temp_root.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="crawl-rig-", dir=temp_root) as td:
        env.update(TEMP=td, TMP=td)
        subprocess.run(
            [compiler, "/nologo", "/LD", "/MT", "/O2", "/utf-8", "/std:c++14", "/EHsc",
             str(HERE / "crawl_rig_fixture.cpp"), "/link", "/machine:x86", "/NOIMPLIB",
             "/EXPORT:Run=_Run@16"],
            cwd=td, env=env, check=True,
        )
        subprocess.run(
            [str(Path(os.environ["WINDIR"]) / "SysWOW64/rundll32.exe"), "crawl_rig_fixture.dll,Run"],
            cwd=td, env=env, check=True, timeout=30,
        )
        line, checks = map(int, (Path(td) / "result.txt").read_text().split())
        assert line == 0, f"Crawl rig fixture failed at line {line}"
        print(f"CRAWL_RIG_PASS checks={checks}")


if __name__ == "__main__":
    run()
