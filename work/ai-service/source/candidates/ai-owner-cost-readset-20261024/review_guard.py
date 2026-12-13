"""Post-fixture actual proof -> host decoder -> cooperative STOP model only.

Ancillary integration review, not part of the frozen native execution receipt.
No process access, worker, engine oracle or edits to joint execution sources.
"""
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import time
from types import SimpleNamespace

HERE=Path(__file__).resolve().parent
CANDIDATES=HERE.parent


def load(name,path):
    spec=importlib.util.spec_from_file_location(name,path)
    module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)
    return module


def main():
    host_path=CANDIDATES/'ai-owned-cost-host-20261024/test_host.py'
    guard_path=CANDIDATES/'ai-joint-cost-20261024/session_guard.py'
    host=load('cost_guard_review_host',host_path)
    guard_module=load('cost_guard_review_session',guard_path)
    source=HERE/'fixture-results/1792807855368159100'
    out=HERE/'review-results'/str(time.time_ns());out.mkdir(parents=True)
    def save(path,value):
        temp=path.with_suffix('.tmp');temp.write_text(json.dumps(value,indent=2),encoding='utf-8');os.replace(temp,path)
    result=[]
    for name,expected_reason in (
        ('cost_success',None),('capacity_growth_allowed',None),('later_node_reject',None),
        ('begin_changed','owner_cost_snapshot_invalid'),('end_changed','owner_cost_snapshot_invalid'),
        ('record_pointer_changed','owner_cost_snapshot_invalid'),('record_bits_changed','owner_cost_snapshot_invalid'),
        ('object_noaccess','owner_cost_snapshot_invalid'),('vector_guard','owner_cost_snapshot_invalid'),
        ('record_unmapped','owner_cost_snapshot_invalid'),('capacity_below_end','owner_cost_snapshot_invalid'),
        ('capacity_unaligned','owner_cost_snapshot_invalid'),('geometry_fault_before_cost','owner_snapshot_invalid')):
        packet=(source/(name+'.bin')).read_bytes();proof=(source/(name+'-proof.bin')).read_bytes()
        prepared=host.prepared_from_input(packet);snapshot=host.mailbox.verify_snapshot(proof,prepared)
        d=host.mailbox.decode(proof);rid=d['cookie'];folder=out/name;folder.mkdir()
        request={key:d[key] for key in ('resource','owner','manager','tree','cost_object','start','goal')}
        request['request_id']=rid
        tracker=SimpleNamespace(requests={rid:request},events=[],replies=[],counters={})
        record=dict(request_id=rid,slot=0,cookie=rid,kind='found',state=d['state'],adopted=bool(d['adopt_committed']),
                    reject_reason=d['reject_reason'],owner_snapshot=snapshot)
        guard=guard_module.SessionGuard('local',{(d['tree'],d['cost_object']):{}},folder,folder,save)
        trigger=guard.check(tracker,proofs=[record])
        assert (trigger['reason'] if trigger else None)==expected_reason,(name,trigger,snapshot)
        assert (folder/'STOP').exists()==bool(expected_reason),(name,trigger)
        assert (folder/'SESSION_GUARD.json').exists()==bool(expected_reason)
        if expected_reason:
            stored=json.loads((folder/'SESSION_GUARD.json').read_text(encoding='utf-8'))
            assert stored==trigger and stored['cooperativeStop'] and stored['proof']['owner_snapshot']['cost_status']==snapshot['cost_status']
        if expected_reason=='owner_cost_snapshot_invalid':
            assert snapshot.get('fault_code',0)==0 and snapshot['status']=='incomplete'
        if expected_reason=='owner_snapshot_invalid':
            assert snapshot['cost_status']=='not_attempted' and snapshot['cost_fault_code']==0
        result.append(dict(case=name,cost_status=snapshot['cost_status'],geometry_status=snapshot['status'],
            geometry_fault_code=snapshot.get('fault_code',0),cost_fault_code=snapshot['cost_fault_code'],
            adopted=bool(d['adopt_committed']),reason=expected_reason,stop_file=(folder/'STOP').exists()))
    report=dict(passed=True,source=str(source/'RESULT.json'),cases=result,
        identity={str(p.relative_to(CANDIDATES)):hashlib.sha256(p.read_bytes()).hexdigest() for p in (
            host_path,CANDIDATES/'ai-owned-cost-host-20261024/mailbox.py',guard_path,HERE/'review_guard.py')},
        scope='SAVED_ACTUAL_X86_PROOFS_HOST_DECODER_TO_SESSION_GUARD_MODEL_NOT_NATIVE_STOP_OR_GAME',
        limitations=['STOP file and saved reason only; native watcher/process cleanup exercised by joint fixtures',
            'Current polling may admit a finite in-flight batch before cooperative STOP propagates',
            'No live process, engine invalid-memory recovery or map epoch proof'])
    save(out/'RESULT.json',report)
    print(json.dumps(dict(passed=True,cases=len(result),receipt=str(out/'RESULT.json'))))


if __name__=='__main__':main()
