"""Focused generation/reuse and unknown-reason tests for offline coverage."""
import copy
import hashlib
import json
from pathlib import Path
from failure_summarize import summarize

HERE=Path(__file__).resolve().parent


def event(seq,kind,resource=10,status=1,iteration=0,owner=5,manager=20,tree=30):
    e=dict(sequence_extended=seq,sequence=seq,kind=kind,tid=1,
        **{'w'+str(k):0 for k in range(16)})
    e.update(w0=resource,w1=status,w2=iteration,w3=owner,w7=manager,w8=tree,w12=777)
    if kind==1:e.update(w1=owner,w2=manager,w3=tree)
    return e


def request(seq,status='blocked',resource=10):
    e=event(seq,1,resource)
    return dict(request_id=seq,generation=seq,resource=resource,input_event=e,start=0,goal=1,
        config2c=0,config30=0,reply=dict(request_id=seq,generation=seq,status=status))


def main():
    checks=[]
    a,b=request(1),request(11,'found')
    events=[a['input_event'],event(3,3),event(5,4,iteration=100),event(7,6,iteration=100),event(9,7,iteration=100),
            b['input_event'],event(13,3),event(15,4,status=2,iteration=4),event(17,5,status=2),event(19,7,status=2)]
    a['canceled']=event(7,6,iteration=100);original=copy.deepcopy((a,b,events))
    r=summarize([a,b],events)
    assert r['by_worker_status']['blocked']['last_observed_raw']=={'1':1}
    assert r['by_worker_status']['found']['last_observed_raw']=={'2':1}
    assert r['by_worker_status']['blocked']['path_expand_calls']==0
    assert r['by_worker_status']['found']['path_expand_calls']==1
    assert (a,b,events)==original and not r['anomalies'];checks.append('reused_resource_isolated_without_input_mutation')
    c=request(1,'disconnected');ev=[c['input_event'],event(3,3),event(5,4,status=3,iteration=0)]
    r=summarize([c],ev)
    assert r['model_failures'][0]['failure_reason']=='unknown' and r['by_worker_status']['disconnected']['observed_raw3']==1
    checks.append('raw3_with_equal_zero_counter_is_unknown_cause')
    r=summarize([c],[c['input_event'],event(3,3),event(5,4,status=2),event(7,5,status=2)])
    assert r['observed_native_success_after_model_failure']==1;checks.append('native_success_after_model_failure_is_visible')
    r=summarize([], [event(1,4)])
    assert r['unbound_event_counts']=={'4':1};checks.append('unbound_record_stays_unbound')
    r=summarize([c],[c['input_event'],event(3,3),event(5,4,manager=99)])
    assert r['anomalies']['resource_manager_tree_changed']==1;checks.append('changed_manager_does_not_merge')
    for case,requests,events in (
        ('duplicate_request',[c,c],[c['input_event']]),
        ('duplicate_sequence',[c],[c['input_event'],c['input_event']]),
        ('reply_generation_mismatch',[dict(c,reply=dict(request_id=1,generation=2,status='blocked'))],[c['input_event']])):
        try:summarize(requests,events)
        except ValueError:checks.append(case+'_rejected')
        else:raise AssertionError(case+' was accepted')
    r=summarize([],[]);assert r['request_count']==0;checks.append('empty_capture')
    result=dict(passed=True,checks=checks,identity={name:hashlib.sha256((HERE/name).read_bytes()).hexdigest()
        for name in ('failure_summarize.py','test_failure_summarize.py')})
    (HERE/'SUMMARY_QUALIFICATION.json').write_text(json.dumps(result,indent=2)+'\n',encoding='utf-8')
    print(json.dumps(result))

if __name__=='__main__':main()
