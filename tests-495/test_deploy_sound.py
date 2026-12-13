"""Exercise the production deploy-cue hook with a temporary x86 DLL."""
from pathlib import Path
import os
import runpy
import subprocess
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]


@unittest.skipUnless(os.name == "nt", "Windows x86 target fixture")
class DeploySound(unittest.TestCase):
    def test_native_first_ordinary_and_registered_cues(self):
        tools = ROOT / "build-tools"
        sys.path.insert(0, str(tools))
        try:
            runpy.run_path(str(tools / "build.py"))["find_tools"]()
        finally:
            sys.path.pop(0)

        fixture = Path(__file__).with_name("deploy_sound_fixture.cpp")
        with tempfile.TemporaryDirectory(prefix="deploy-sound-", dir=ROOT / "temp") as tmp:
            cwd = Path(tmp)
            dll = cwd / "deploy-sound-fixture.dll"
            build = subprocess.run(
                ["cl.exe", "/nologo", "/LD", "/O2", "/EHsc", "/MT", "/std:c++14",
                 "/I" + str(ROOT / "work/native/action_core"), "/Fe" + str(dll), str(fixture),
                 "/link", "/machine:x86", "/NOIMPLIB", "/EXPORT:Run=_Run@16"],
                cwd=cwd, capture_output=True, text=True, errors="replace", timeout=60,
            )
            self.assertEqual(build.returncode, 0, build.stdout + build.stderr)
            runner = Path(os.environ["WINDIR"]) / "SysWOW64/rundll32.exe"
            result = subprocess.run([str(runner), f"{dll},Run"], cwd=cwd, timeout=30)
            self.assertEqual(result.returncode, 0)
            count, failure = (cwd / "deploy-sound-fixture.txt").read_text(encoding="ascii").splitlines()
            self.assertEqual(failure, "")
            print(f"Deploy sound selection and fallback: {count} x86 checks.")


if __name__ == "__main__":
    unittest.main(verbosity=2)
