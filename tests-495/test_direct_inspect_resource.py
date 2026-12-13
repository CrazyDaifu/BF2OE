"""Run the production direct inspect bridge against x86 native ABI shims."""
from pathlib import Path
import os
import runpy
import subprocess
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
NATIVE = ROOT / "work/native"


@unittest.skipUnless(os.name == "nt", "Windows x86 target fixture")
class DirectInspectResource(unittest.TestCase):
    def test_ownership_cache_and_native_calls(self):
        tools = ROOT / "build-tools"
        sys.path.insert(0, str(tools))
        try:
            build = runpy.run_path(str(tools / "build.py"))
            build["find_tools"]()
        finally:
            sys.path.pop(0)
        fixture = Path(__file__).with_name("direct_inspect_resource_fixture.cpp")
        with tempfile.TemporaryDirectory(prefix="direct-inspect-resource-", dir=ROOT / "temp") as tmp:
            scratch = Path(tmp)
            dll = scratch / "fixture.dll"
            compile_result = subprocess.run(
                ["cl.exe", "/nologo", "/LD", "/O2", "/EHsc", "/utf-8", "/MT", "/std:c++14",
                 "/I" + str(NATIVE / "action_core"), "/I" + str(NATIVE / "custom_kit_p349"),
                 "/Fe" + str(dll), str(fixture), "/link", "/machine:x86",
                 "/NOIMPLIB", "/EXPORT:Run=_Run@16"],
                cwd=scratch, capture_output=True, text=True, errors="replace", timeout=60,
            )
            self.assertEqual(compile_result.returncode, 0, compile_result.stdout + compile_result.stderr)
            runner = Path(os.environ["WINDIR"]) / "SysWOW64/rundll32.exe"
            result = subprocess.run([str(runner), f"{dll},Run"], cwd=scratch, timeout=30)
            report = scratch / "direct-inspect-resource-fixture.txt"
            self.assertTrue(report.exists(), f"No fixture report (rundll32 status {result.returncode})")
            count, failure = report.read_text(encoding="ascii").splitlines()
            self.assertEqual(failure, "")
            self.assertEqual(result.returncode, 0)
            self.assertGreater(int(count), 20)
            print(f"Direct inspect resource bridge: {count} checks in an x86 DLL fixture.")


if __name__ == "__main__":
    unittest.main(verbosity=2)
