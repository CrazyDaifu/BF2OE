"""Exercise current host rows, record codec and storage without building or running an EXE."""
from pathlib import Path
import gzip
import json
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
HOST = ROOT / 'work/bf2-native'
CASES = Path(__file__).parent.resolve() / 'row-policy'


def run_fixture(transaction=False, stock_exe=None, audio=False):
    audio_bundle = HOST / 'Assets/BF2AudioRedux-1.3.0.zip'
    if audio and not audio_bundle.is_file():
        raise FileNotFoundError('Run build-tools/prepare_inputs.py with the original BF2 installation first.')
    (ROOT / 'temp').mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=ROOT / 'temp', prefix='rows-') as tmp:
        work = Path(tmp)
        for name in ('bf2-native', 'native', 'crawl', 'drop', 'out'):
            (work / name).mkdir()
        for name in ('generate_settings.py', 'feature-contracts.json', 'settings-registry.json'):
            shutil.copyfile(HOST / name, work / 'bf2-native' / name)
        subprocess.run([sys.executable, '-X', 'utf8', '-B', work / 'bf2-native/generate_settings.py',
                        work / 'out'], check=True)
        registry = json.loads((HOST / 'settings-registry.json').read_bytes())
        contracts = json.loads((HOST / 'feature-contracts.json').read_bytes())
        predicates = registry['featurePredicates']
        settings_only = set(contracts.get('NativeSettingsOnlyFeatures', ()))
        if set(predicates) != set(contracts['FeatureIds']) | settings_only | {'smoke', 'generic-holster'}:
            raise AssertionError('Review host predicates against native contract IDs')
        (work / 'cases').mkdir()
        (work / 'cases/rules.json').write_text(json.dumps(predicates), encoding='utf8')
        properties = {field['stableKey']: field['currentProperty'] for field in registry['fields'] if field['persist']}
        pack_expression = '||'.join('s.' + properties[key] for key in registry['resourceContracts']['packRequiredAny'])
        (work / 'out/ResourceRequirements.g.cs').write_text(
            'namespace BF2Patcher { static class ResourceRequirements {'
            'internal static bool PackRequired(Settings s){return ' + pack_expression + ';} } }',
            encoding='utf-8')
        files = [*HOST.glob('*.cs'), *(HOST / 'Host').rglob('*.cs'),
                 ROOT / 'work/native/smoke_occlusion/host/SmokeIndependent.cs',
                 *(work / 'out').glob('*.cs'), *CASES.glob('*.cs')]
        if transaction:
            files.append(CASES.parent / 'TransactionStageReadTests.cs')
        references = ['System.Core', 'System.Xml', 'System.Windows.Forms', 'System.Drawing',
                      'System.Web.Extensions', 'System.IO.Compression', 'System.IO.Compression.FileSystem']
        args = ['/nologo', '/codepage:65001', '/target:library', '/out:fixture.dll']
        args.extend('/r:' + name + '.dll' for name in references)
        if audio:
            files.append(CASES.parent / 'VerifyAudioEnhancement.cs')
            args.append('/resource:' + str(audio_bundle) + ',BF2OE.AudioRedux.1.3.0.zip')
        if stock_exe is not None:
            stock_resource = work / 'stock-bf2-150.gz'
            stock_resource.write_bytes(gzip.compress(stock_exe.read_bytes(), mtime=0))
            args.append('/resource:' + str(stock_resource) + ',stock-bf2-150-gzip')
        (work / 'fixture.rsp').write_text('\n'.join(f'"{a}"' for a in args + files), encoding='utf-8-sig')
        windows = Path(os.environ['WINDIR'])
        subprocess.run([windows / 'Microsoft.NET/Framework/v4.0.30319/csc.exe', '@fixture.rsp'],
                       cwd=work, check=True)
        entry = 'TransactionStageReadTests]::Run' if transaction else 'MainForm]::CheckRows'
        invocation = f'[BF2Patcher.{entry}("$pwd/cases")'
        if audio:
            invocation = """
                $type=$assembly.GetType('VerifyAudioEnhancement',$true)
                $main=$type.GetMethod('Main',[Reflection.BindingFlags]'Static,NonPublic')
                $arguments=[string[]]@("$pwd/fixture.dll","$pwd/cases")
                if ($main.Invoke($null,(,[object]$arguments)) -ne 0) { exit 1 }
            """
        subprocess.run([windows / 'System32/WindowsPowerShell/v1.0/powershell.exe', '-NoProfile',
                        '-NonInteractive', '-Sta', '-Command', f"""
            $ErrorActionPreference='Stop'
            $assembly=[Reflection.Assembly]::LoadFrom("$pwd/fixture.dll")
            try {{ {invocation} }}
            catch {{ [Console]::Error.WriteLine($_.Exception.ToString()); exit 1 }}
        """], cwd=work, env=dict(os.environ, BF2OE_LANGUAGE_PREFERENCE_FILE=str(work / 'language.txt')),
                       check=True, timeout=60)


if __name__ == '__main__':
    run_fixture()
