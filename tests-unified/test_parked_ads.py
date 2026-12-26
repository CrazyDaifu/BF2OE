"""Replay ADS holds with a displaced primary mesh and a stable sight cluster."""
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
    with tempfile.TemporaryDirectory(prefix="parked-ads-") as td:
        env.update(TMP=td, TEMP=td)
        core = ROOT / "work/native/action_core"
        scope = (core / "ScopedReloadPresentation.h").read_text(encoding="utf-8")
        src = scope[scope.index("constexpr u32 MeshRoot"):scope.index("static void* mainIdle(")]
        src += scope[scope.index("static bool prepare("):scope.index("// Retry only")]
        src += scope[scope.index("static bool publish("):scope.index("static bool apply(void* skeleton")]
        (Path(td) / "scope.inc").write_text(src, encoding="utf-8")
        side = (core / "DefaultSidePresentation.h").read_text(encoding="utf-8")
        origin = side[side.index("static bool DefaultSideEndpointHipBone("):side.index('#include "DefaultSideFirePose.h"')]
        (Path(td) / "origin.inc").write_text(origin, encoding="utf-8")
        if os.getenv("BF2OE_TEST_SIDE_ORIGINS"):
            import shutil
            shutil.copyfile(os.environ["BF2OE_TEST_SIDE_ORIGINS"], Path(td) / "origins.dat")
        if os.getenv("BF2OE_TEST_BASELINES"):
            import shutil
            shutil.copyfile(os.environ["BF2OE_TEST_BASELINES"], Path(td) / "poses.dat")
        if os.getenv("BF2OE_TEST_PARKED_SAMPLES"):
            import shutil
            shutil.copyfile(os.environ["BF2OE_TEST_PARKED_SAMPLES"], Path(td) / "samples.dat")
        subprocess.run([compiler, "/nologo", "/LD", "/MT", "/O2", "/EHsc", "/utf-8",
                        "/std:c++14", "/I"+td, "/I"+str(ROOT / "work/native/action_core"),
                        str(HERE / "parked_ads.cpp"), "/link", "/machine:x86",
                        "/NOIMPLIB", "/EXPORT:Run=_Run@16"], cwd=td, env=env, check=True)
        subprocess.run([str(Path(os.environ["WINDIR"]) / "SysWOW64/rundll32.exe"),
                        "parked_ads.dll,Run"], cwd=td, env=env, check=True, timeout=30)
        line, checks = map(int, (Path(td) / "report.txt").read_text().split())
        assert not line, f"Parked ADS failure on line {line}"
        if os.getenv("BF2OE_TEST_SIDE_ORIGINS"):
            print("total / corrected", (Path(td) / "coverage.txt").read_text())
        if os.getenv("BF2OE_TEST_BASELINES"):
            print((Path(td) / "detail.txt").read_text(), end="")
        print(f"PARKED_ADS_PASS checks={checks}")


if __name__ == "__main__":
    run()
