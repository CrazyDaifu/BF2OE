"""Drive the current WinForms workspace through a private installation copy."""
import base64
import os
from pathlib import Path
import subprocess
import tempfile

from compile_host_fixture import compile_host_fixture


ROOT = Path(__file__).resolve().parents[1]


def main():
    with tempfile.TemporaryDirectory(prefix="workspace-visible-grid-", dir=ROOT.parent) as tmp:
        folder = Path(tmp)
        dll = folder / "BF2ModifierVerification.dll"
        fixture = Path(__file__).with_name("WorkspaceVisibleGridTests.cs")
        result = compile_host_fixture(dll, fixture)
        if result:
            raise SystemExit(result)

        def quoted(path):
            return "'" + str(path).replace("'", "''") + "'"

        script = f"""
        $ErrorActionPreference='Stop'
        [Console]::OutputEncoding=[Text.UTF8Encoding]::new($false)
        $null=[Reflection.Assembly]::LoadFrom({quoted(dll)})
        try {{
          $checks=[BF2Patcher.WorkspaceVisibleGridTests]::Run({quoted(folder / "owned")})
          "WORKSPACE_VISIBLE_GRID_PASS checks=$checks"
        }} catch {{
          [Console]::Error.WriteLine($_.Exception.ToString())
          exit 1
        }}
        """
        encoded = base64.b64encode(script.encode("utf-16-le")).decode("ascii")
        powershell = Path(os.environ["WINDIR"]) / "SysWOW64/WindowsPowerShell/v1.0/powershell.exe"
        subprocess.run([str(powershell), "-NoProfile", "-NonInteractive", "-Sta", "-EncodedCommand", encoded],
                       cwd=folder, check=True, timeout=45)


if __name__ == "__main__":
    main()
