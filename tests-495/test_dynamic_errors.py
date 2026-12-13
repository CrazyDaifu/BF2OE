"""Test error presentation using a DLL only; no product executable is built."""
import base64
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
HOST = ROOT / 'work/bf2-native/Host/Localization'


def quote(path):
    return "'" + str(path).replace("'", "''") + "'"


def main():
    temp = ROOT / 'temp'
    temp.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='dynamic-errors-', dir=temp) as folder:
        folder = Path(folder)
        dll = folder / 'DynamicErrorsTests.dll'
        csc = Path(os.environ['WINDIR']) / 'Microsoft.NET/Framework/v4.0.30319/csc.exe'
        args = [str(csc), '/nologo', '/target:library', '/codepage:65001', '/out:' + str(dll),
                '/r:System.Windows.Forms.dll', '/r:System.Drawing.dll',
                str(HOST / 'EnglishText.cs'), str(HOST / 'DynamicErrors.cs'),
                str(HOST / 'UiLanguage.cs'), str(HOST.parent / 'Settings/Protocol/StrictJson.cs'),
                str(ROOT / 'tests-495/DynamicErrorTests.cs')]
        subprocess.run(args, cwd=folder, check=True)
        script = f"""
        $ErrorActionPreference='Stop'
        [Console]::OutputEncoding=[Text.UTF8Encoding]::new($false)
        [Environment]::SetEnvironmentVariable('BF2OE_LANGUAGE_PREFERENCE_FILE',{quote(folder / 'language.txt')})
        $null=[Reflection.Assembly]::LoadFrom({quote(dll)})
        try {{ [BF2Patcher.DynamicErrorTests]::Run() }}
        catch {{ [Console]::Error.WriteLine($_.Exception.ToString()); exit 1 }}
        """
        encoded = base64.b64encode(script.encode('utf-16-le')).decode('ascii')
        ps = Path(os.environ['WINDIR']) / 'SysWOW64/WindowsPowerShell/v1.0/powershell.exe'
        subprocess.run([str(ps), '-NoProfile', '-NonInteractive', '-Sta', '-EncodedCommand', encoded], cwd=folder, check=True)


if __name__ == '__main__':
    main()
