"""Run the production direct BAF structural precheck as a temporary x86 DLL."""
from pathlib import Path
import os
import runpy
import subprocess
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
CORE = ROOT / "work/native/action_core"


@unittest.skipUnless(os.name == "nt", "Windows x86 target fixture")
class DirectBafValidation(unittest.TestCase):
    def test_native_format_bounds(self):
        tools = ROOT / "build-tools"
        sys.path.insert(0, str(tools))
        try:
            build = runpy.run_path(str(tools / "build.py"))
            build["find_tools"]()
        finally:
            sys.path.pop(0)
        fixture = Path(__file__).with_name("direct_baf_validation_fixture.cpp")
        with tempfile.TemporaryDirectory(prefix="direct-baf-validation-", dir=ROOT / "temp") as tmp:
            scratch = Path(tmp)
            dll = scratch / "fixture.dll"
            compile_result = subprocess.run(
                ["cl.exe", "/nologo", "/LD", "/O2", "/EHsc", "/utf-8", "/MT", "/std:c++14",
                 "/I" + str(CORE), "/Fe" + str(dll), str(fixture), "/link", "/machine:x86",
                 "/NOIMPLIB", "/EXPORT:Run=_Run@16"],
                cwd=scratch, capture_output=True, text=True, errors="replace", timeout=60,
            )
            self.assertEqual(compile_result.returncode, 0, compile_result.stdout + compile_result.stderr)
            runner = Path(os.environ["WINDIR"]) / "SysWOW64/rundll32.exe"
            result = subprocess.run([str(runner), f"{dll},Run"], cwd=scratch, timeout=30)
            count, failure = (scratch / "direct-baf-fixture.txt").read_text(encoding="ascii").splitlines()
            self.assertEqual(failure, "")
            self.assertEqual(result.returncode, 0)
            self.assertGreater(int(count), 200)
            print(f"Direct BAF native-format bounds: {count} checks in an x86 fixture.")


if __name__ == "__main__":
    unittest.main(verbosity=2)
