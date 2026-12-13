"""Read-only gate for the component's targeted native and saved-input receipts."""
from pathlib import Path
import hashlib
import json

HERE=Path(__file__).resolve().parent
FILES=('payload.py','observer_timed.exe','mailbox.py','worker.exe')


def read(path):return json.loads(Path(path).read_text(encoding='utf-8-sig'))


def identity():
    return {name:hashlib.sha256((HERE/name).read_bytes()).hexdigest() for name in FILES}


def require_validation():
    current=identity();covered={};fp=set()
    for path in sorted((HERE/'compute-results').glob('*/RESULT.json'),reverse=True):
        value=read(path)
        if not value.get('passed') or value.get('candidate_identity')!=current:continue
        case=value['case'];key=case
        if case=='normal':
            key=f"normal-{value['nodes']}-{value['mode']}"
            if 'precision' in value and 'extra' in value:fp.add((str(value['precision']),str(value['extra'])))
        covered.setdefault(key,str(path))
    required={'normal-201-normal','normal-202-normal','normal-320-normal','normal-512-normal',
        'normal-512-grow','normal-512-empty','over_nodes','changed_word','bad_parent','zero_block',
        'range_overflow','bytes_overflow','word_overflow','word_mismatch','truncated_stream'}
    missing=required-covered.keys()
    if missing:raise RuntimeError('cluster512 native receipts missing: '+','.join(sorted(missing)))
    if not {(p,e) for p in ('0','2','3') for e in ('0','1')}<=fp:raise RuntimeError('cluster512 FP coverage missing')
    replay=None
    for path in sorted((HERE/'replay-results').glob('*/RESULT.json'),reverse=True):
        value=read(path)
        if value.get('passed') and value.get('candidate_identity')==current and value.get('replies')==273:
            replay=str(path);break
    if replay is None:raise RuntimeError('cluster512 saved-input replay missing')
    return dict(identity=current,native_receipts=covered,fp_configurations=sorted(fp),saved_replay=replay)


if __name__=='__main__':print(json.dumps(require_validation(),ensure_ascii=False))
