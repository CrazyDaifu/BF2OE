"""Exercise a real registry edit in a disposable copy. No game or compiler required."""
import json
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
KEY = 'ads-reload.anti-clip-plane-mm'


class DefaultProjection(unittest.TestCase):
    def test_host_and_native_change_together(self):
        scratch = ROOT / 'temp'
        scratch.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=scratch) as folder:
            work = Path(folder)
            for component in ('bf2-native', 'native', 'drop', 'crawl'):
                (work / component).mkdir()
            host = work / 'bf2-native'
            for name in ('generate_settings.py', 'settings-registry.json', 'feature-contracts.json'):
                shutil.copyfile(ROOT / 'work/bf2-native' / name, host / name)
            registry = host / 'settings-registry.json'
            data = json.loads(registry.read_text(encoding='utf-8-sig'))
            field, = [row for row in data['fields'] if row['stableKey'] == KEY]
            prop = field['currentProperty']
            offset = field['nativeEncoding']['offset']
            self.assertEqual(offset % 4, 0)
            slot = offset // 4
            start = field['default']
            step = field['step']
            end = start + step if start + step <= field['maximum'] else start - step
            variants = []
            for value in (start, end):
                field['default'] = value
                registry.write_text(json.dumps(data), encoding='utf-8')
                subprocess.run([sys.executable, '-X', 'utf8', '-B', host / 'generate_settings.py',
                                work / 'out'], check=True, stdout=subprocess.DEVNULL)
                cs = (work / 'out/SettingsRegistry.g.cs').read_text(encoding='utf-8-sig')
                self.assertIn(f's.{prop}={value};', cs)
                abi = json.loads((host / 'native-config-generated.json').read_bytes())
                self.assertEqual(abi['Offsets'][prop], offset)
                header = (work / 'native/runtime_config.generated.hpp').read_text()
                words = list(map(int, re.search(r'RuntimeConfig = \{([^}]+)\}', header)[1].split(',')))
                self.assertEqual(words, [v & 0xffffffff for v in abi['Defaults']])
                self.assertEqual(words[slot], value)
                variants.append(words)
            self.assertEqual([i for i, (a,b) in enumerate(zip(*variants, strict=True)) if a != b], [slot])
            print(f'{KEY}: {start} -> {end}, offset {offset}, DWORD[{slot}]')


if __name__ == '__main__':
    unittest.main()
