"""Check Python route file reads in an isolated production-source DLL."""
import argparse
from pathlib import Path
import tempfile

from test_installation_history_reuse import ROOT, STORAGE, add_counter, compile_fixture, execute


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("original_runtime", type=Path, help="BF2 installation with its original Python 2.3.4 files")
    runtime = parser.parse_args().original_runtime.resolve(strict=True)
    for name in ("dice_py.dll", "pylib-2.3.4.zip"):
        if not (runtime / name).is_file():
            parser.error(f"Original runtime file missing: {runtime / name}")
    runtime_arg = str(runtime).replace("'", "''")
    with tempfile.TemporaryDirectory(prefix="python-reads-", dir=ROOT / "temp") as temp:
        work = Path(temp)
        storage = STORAGE / "WindowsFileOps.cs"
        mirror = work / storage.name
        mirror.write_text(add_counter(
            storage,
            "internal static FileSnapshot Read(string path,int maxBytes,out byte[] bytes){",
            "PythonRouteReadsTests.ObserveRead(path);",
        ), encoding="utf-8")
        fixture = Path(__file__).with_name("PythonRouteReadsTests.cs")
        dll = compile_fixture(work, extra_sources=(fixture,), source_overrides={storage: mirror})
        execute(dll, f"[BF2Patcher.PythonRouteReadsTests]::Run('{work / 'cases'}','{runtime_arg}')")


if __name__ == "__main__":
    main()
