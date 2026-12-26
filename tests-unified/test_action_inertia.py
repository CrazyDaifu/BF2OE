"""Check committed display history, velocity transfer and repeated ADS reversals."""
from pathlib import Path
import os
import sys
import tempfile
import subprocess

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent


def run():
    sys.path.insert(0, str(ROOT / "tests-495"))
    from test_default_side_crosshair import vc_environment
    env, compiler = vc_environment()
    with tempfile.TemporaryDirectory(prefix="action-inertia-") as td:
        env.update(TMP=td, TEMP=td)
        subprocess.run([compiler, "/nologo", "/LD", "/MT", "/O2", "/EHsc", "/utf-8",
                        "/std:c++14", "/I"+str(ROOT / "work/native/action_core"),
                        str(HERE / "action_inertia.cpp"), "/link", "/machine:x86",
                        "/NOIMPLIB", "/EXPORT:Run=_Run@16"], cwd=td, env=env, check=True)
        subprocess.run([str(Path(os.environ["WINDIR"]) / "SysWOW64/rundll32.exe"),
                        "action_inertia.dll,Run"], cwd=td, env=env, check=True, timeout=30)
        line, checks = map(int, (Path(td) / "report.txt").read_text().split())
        assert not line, f"Action inertia failure on line {line}"
        print(f"ACTION_INERTIA_PASS checks={checks}")


if __name__ == "__main__":
    run()
