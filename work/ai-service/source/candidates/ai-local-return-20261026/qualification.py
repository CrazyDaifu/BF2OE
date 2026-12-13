"""Pure identity gate for the focused local pending owner fixture."""
import hashlib,json
from pathlib import Path
HERE=Path(__file__).resolve().parent
FILES=('../ai-native-timing-20261028/timing_codegen.py','return_mailbox.py','return_codegen.py','payload.py','readset_codegen.py','cost_codegen.py','layout.py','hold_codegen.py','hold_layout.py',
       'hold_state.py','qualification.py','fixture_owner.cpp','fixture_owner.exe','build_fixture.cmd','test_native.py',
       '../ai-numeric-shadow-20261021/payload.py','../ai-owner-cost-readset-20261024/payload.py',
       '../ai-owner-cost-readset-20261024/readset_codegen.py','../ai-owner-cost-readset-20261024/cost_codegen.py',
       '../ai-owner-cost-readset-20261024/layout.py')
def identity():return {n:hashlib.sha256((HERE/n).read_bytes()).hexdigest() for n in FILES}
def require_validation():
    current=identity()
    for p in sorted((HERE/'fixture-results').glob('*/RESULT.json'),reverse=True):
        r=json.loads(p.read_text(encoding='utf-8'))
        if r.get('passed') and r.get('identity')==current:
            return dict(fixture=str(p),identity=current,
                scope='Actual isolated x86 local hold/skip/adoption; B4150 consumer and full lifetime need joint fixture; no game or FPS acceptance.')
    raise RuntimeError('local pending owner has no matching focused receipt')
