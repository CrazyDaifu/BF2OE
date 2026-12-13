"""Isolated preparation-only phase adapter; imports no formal candidate modules."""
from pathlib import Path
import json
import subprocess
import sys
from types import SimpleNamespace

HERE = Path(__file__).resolve().parent
NATIVE = HERE/'observer_timed.exe'


def phase(metadata, reader, seconds, out):
    if reader.creation_ticks is None:
        raise ValueError('missing process creation identity')
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    source = out/'PREPARE_INPUT.json'
    source.write_text(json.dumps(dict(metadata=metadata, creation_ticks=reader.creation_ticks,
                                     seconds=seconds)), encoding='utf-8')
    child = subprocess.run([sys.executable, '-X', 'utf8', '-B', str(HERE/'prepare_cli.py'),
                            str(source)], capture_output=True, text=True)
    (out/'preparation.stdout.txt').write_text(child.stdout, encoding='utf-8')
    (out/'preparation.stderr.txt').write_text(child.stderr, encoding='utf-8')
    if child.returncode:
        raise RuntimeError(f'compact cluster preparation failed; see {out}/preparation.stderr.txt')
    requests = json.loads((out/'REQUESTS.json').read_text(encoding='utf-8-sig'))
    summary = json.loads((out/'SUMMARY.json').read_text(encoding='utf-8-sig'))
    return SimpleNamespace(requests={r['request_id']:r for r in requests}), summary
