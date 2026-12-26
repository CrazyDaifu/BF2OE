"""Focused Windows rule progression test; requires an explicit private fork DLL.
Reuses the production-bridge fixture, then executes only authored player events.
"""
from pathlib import Path
import argparse
import json
import shutil
import subprocess
import sys

parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--private-root',type=Path,required=True)
parser.add_argument('--output',type=Path,required=True)
args=parser.parse_args()
here=Path(__file__).resolve().parent
out=args.output.resolve();out.mkdir(parents=True,exist_ok=True)
native=out/'native'
with (out/'baseline.log').open('wb') as log:
    result=subprocess.run([sys.executable,'-X','utf8','-B',str(here/'test_python27_rule_chain.py'),
        '--private-root',str(args.private_root.resolve()),'--output',str(native)],stdout=log,stderr=subprocess.STDOUT)
if result.returncode:
    print((out/'baseline.log').read_text(encoding='utf-8',errors='replace'))
    raise SystemExit(result.returncode)
case=native/'shared_unlock_case.py'
shutil.copyfile(here/'shared_unlock_progress_case.py',case)
with (out/'shared_unlock.log').open('wb') as log:
    result=subprocess.run([str(native/'rule_runner.exe'),str(args.private_root.resolve()),str(case)],cwd=native,stdout=log,stderr=subprocess.STDOUT)
print((out/'shared_unlock.log').read_text(encoding='utf-8',errors='replace'))
if result.returncode:raise SystemExit(result.returncode)
report=json.loads((native/'shared_unlock_result.json').read_text(encoding='utf-8'))
assert report['status']=='PASS'
print('SHARED_UNLOCK_PROGRESS=PASS assertions='+str(report['assertions']))
