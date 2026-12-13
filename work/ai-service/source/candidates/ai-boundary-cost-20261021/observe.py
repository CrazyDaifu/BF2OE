"""Bounded identity-gated observation of the inputs and instrumented elapsed time around two synchronous calls."""
import argparse
from collections import Counter, defaultdict
import json
import statistics
from pathlib import Path
import struct
import subprocess
import sys
import time
import payload

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path[:0]=[str(HERE.parent/'ai-minimal-producer-20261020'),str(HERE.parent/'ai-shadow-host-20261020')]
from windows_reader import discover, ProcessReader
import runtime_gate
NATIVE = HERE.parent/'ai-hotspot-runtime-20261020'/'observer.exe'


def save(path, value): path.write_text(json.dumps(value,ensure_ascii=False,indent=2),encoding='utf-8')


def invoke(*args):
    p=subprocess.run([str(NATIVE),*map(str,args)],capture_output=True,text=True)
    if p.returncode: raise RuntimeError(p.stderr.strip() or p.stdout or f'native exit {p.returncode}')
    return json.loads(p.stdout)


def location(address, modules):
    matches={(m['base'],m['size'],m['path']) for m in modules if m['base']<=address<m['base']+m['size']}
    if len(matches)!=1: return {'address':hex(address),'status':'unmapped_or_ambiguous'}
    base,size,path=next(iter(matches))
    return {'address':hex(address),'module_path':path,'module_base':hex(base),'rva':hex(address-base),'status':'mapped'}


def probe_clock():
    p=subprocess.run([str(HERE/'clock_probe.exe')],capture_output=True,text=True)
    if p.returncode: raise RuntimeError(p.stderr or 'clock probe failed')
    clock=json.loads(p.stdout)
    if not (clock.get('supported') and clock.get('invariant_tsc')):
        raise ValueError('RDTSCP/SSE2/invariant TSC required before installing observer')
    rates=[item['tsc_hz'] for item in clock['calibrations']]
    if len(rates)!=2 or min(rates)<=0 or (max(rates)-min(rates))/statistics.mean(rates)>.01:
        raise ValueError('TSC/QPC calibration disagreement; no observer installed')
    clock['estimated_tsc_hz']=statistics.mean(rates)
    return clock


def summary(values):
    if not values:return {'count':0}
    ordered=sorted(values)
    return {'count':len(values),'median':statistics.median(values),
            'p95':ordered[int((len(ordered)-1)*.95)],'max':max(values)}


def analyze(folder):
    header=(folder/'header.bin').read_bytes()
    if len(header)<40 or struct.unpack_from('<I',header,32)[0]!=7:raise ValueError('record variant 7 required')
    data=(folder/'events.bin').read_bytes()
    if len(data)%64:raise ValueError('truncated event file')
    clock=json.loads((folder/'CLOCK.json').read_text());hz=clock['estimated_tsc_hz']
    pending={};sites=Counter();results={};invalid=orphan_end=replaced=0
    signatures=defaultdict(list)
    for index,r in enumerate(struct.iter_unpack('<16I',data)):
        if r[0]!=index+1 or r[1] not in payload.SITES or r[14]!=payload.SITES[r[1]]['rva']:
            invalid+=1;continue
        kind=r[1];sites[kind]+=1;family='grid' if kind in (1,2) else 'scan'
        key=(r[4],r[5],family)
        if kind in (1,3,4):
            replaced+=key in pending;pending[key]=r
            continue
        entry=pending.pop(key,None)
        if entry is None:orphan_end+=1;continue
        role=payload.SITES[entry[1]]['name']
        stat=results.setdefault(role,{'pairs':0,'snapshot_pairs':0,'input_changed_pairs':0,
                                     'aux_changed_pairs':0,'nonpositive_tsc_pairs':0,
                                     'elapsed_us':[],'return_al':Counter(),'observed_this':set()})
        stat['pairs']+=1;stat['return_al'][r[6]&255]+=1;stat['observed_this'].add(entry[6])
        if entry[15]&r[15]&1:
            stat['snapshot_pairs']+=1;stat['input_changed_pairs']+=entry[8:14]!=r[8:14]
            signatures[(entry[1],entry[6],entry[8:14])].append(r[6]&255)
        start=(entry[3]<<32)|entry[2];end=(r[3]<<32)|r[2]
        if entry[7]!=r[7]:stat['aux_changed_pairs']+=1
        elif end<=start:stat['nonpositive_tsc_pairs']+=1
        else:stat['elapsed_us'].append((end-start)*1e6/hz)
    repeated={key:values for key,values in signatures.items() if len(values)>1}
    changing={key:values for key,values in repeated.items() if len(set(values))>1}
    for role,stat in results.items():
        role_signatures={key:values for key,values in signatures.items()
                         if payload.SITES[key[0]]['name']==role}
        role_repeated={key:values for key,values in role_signatures.items() if len(values)>1}
        stat['observed_input_unique_groups']=len(role_signatures)
        stat['observed_input_repeated_groups']=len(role_repeated)
        stat['observed_input_entries_beyond_first']=sum(len(v)-1 for v in role_signatures.values())
        stat['same_observed_input_different_al_groups']=sum(len(set(v))>1 for v in role_repeated.values())
        stat['instrumented_elapsed_us']=summary(stat.pop('elapsed_us'))
        stat['return_al']=dict(stat['return_al']);stat['unique_this_values']=len(stat.pop('observed_this'))
    result={'scope':'SYNCHRONOUS_INPUT_RECURRENCE_AND_INSTRUMENTED_ELAPSED_NOT_CPU_COST',
            'data_status':'samples_present' if sum(sites.values()) else 'no_samples',
            'site_counts':{payload.SITES[k]['name']:sites[k] for k in payload.SITES},
            'paired_calls':sum(s['pairs'] for s in results.values()),
            'snapshot_pairs':sum(s['snapshot_pairs'] for s in results.values()),
            'input_changed_pairs':sum(s['input_changed_pairs'] for s in results.values()),
            'invalid_records':invalid,'target_mismatches':struct.unpack_from('<I',header,36)[0],
            'unpaired_begins':len(pending),'unpaired_ends':orphan_end,'replaced_begins':replaced,
            'by_path':results,'repeated_observed_input_groups':len(repeated),
            'same_observed_input_different_al_groups':len(changing),
            'limits':'Instrumented synchronous elapsed includes logger overhead, engine callbacks and preemption. AUX-changing pairs excluded. Stack vec3 values are partial copied inputs, not full engine state, simulation-frame identity, owner lifetime or async-safe snapshots.'}
    save(folder/'ANALYSIS.json',result);return result


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pid',type=int);parser.add_argument('--seconds',type=float,default=20)
    parser.add_argument('--delay',type=float,default=8);parser.add_argument('--analyze',type=Path)
    args=parser.parse_args()
    if args.analyze: print(json.dumps(analyze(args.analyze),indent=2));return 0
    if not 0<args.seconds<=30 or not 0<=args.delay<=30: raise ValueError('seconds in (0,30], delay in [0,30] required')
    out=ROOT/'temp'/'runs'/'ai-boundary-cost-20261021'/str(time.time_ns());out.mkdir(parents=True)
    print(f'Results: {out}',flush=True)
    allocation=None; started=False; cap={}
    try:
        clock=probe_clock();save(out/'CLOCK.json',clock)
        metadata=discover(args.pid);save(out/'DISCOVERY.json',metadata)
        with ProcessReader(metadata['pid'],metadata['process_started_utc']) as reader:
            identity,_=runtime_gate.attach(metadata,reader)
            if identity['profile_id']!='BF2-2907+V022-E896': raise ValueError('requires actual loaded V022 E896')
            image=runtime_gate.Image(Path(metadata['exe_path']).read_bytes(),metadata['exe_base'])
            windows=[(metadata['exe_base']+site['rva'],site['original']) for site in payload.SITES.values()]
            windows += [(metadata['exe_base']+rva,image.window(rva,size))
                        for rva,size in ((0x420D10,0x2D),(0x418A70,0x16B))]
            runtime_gate.recheck(reader,windows)
            save(out/'EXPECTATION.json',{'identity':identity,'record_variant':7,
                 'expected':'Measure paired synchronous boundaries and bounded stack vector snapshots; exact expected slot targets; native return PCs unchanged. Instrumented elapsed only, not exclusive CPU cost or offload proof.',
                 'delay_seconds':args.delay,'seconds':args.seconds,'capacity':payload.CAPACITY,
                 'record_fields':{'20':'native EBP call frame','24':'this at begin / EAX at end',
                                  '28':'RDTSCP AUX','32..52':'two vec3 raw words','60':'snapshot valid bit0'}})
            print(f'请切回未暂停的 BOT 地图；{args.delay:g} 秒后开始，保持游戏前台约30秒。',flush=True)
            if args.delay: time.sleep(args.delay)
            runtime_gate.recheck(reader,windows)
            pid,ticks=metadata['pid'],reader.creation_ticks
            allocation=invoke('--allocate',pid,ticks,payload.SIZE);save(out/'ALLOCATED.json',allocation)
            binary=out/'payload.bin';binary.write_bytes(payload.build(allocation['allocation_base'],metadata['exe_base']))
            command=[str(NATIVE),'--capture',str(pid),str(ticks),str(metadata['exe_base']),
                     str(allocation['allocation_base']),str(payload.ENTRY_RVA),payload.EXIT_RVA_ARGUMENT,
                     payload.ENTRY_ORIGINAL.hex(),payload.EXIT_HEX_ARGUMENT,str(binary),str(out),str(args.seconds)]
            p=subprocess.Popen(command,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,
                               creationflags=subprocess.CREATE_NEW_PROCESS_GROUP);started=True
            try: stdout,stderr=p.communicate(timeout=args.seconds+15)
            except KeyboardInterrupt:
                print('请等待观测器恢复完成。',flush=True);stdout,stderr=p.communicate(timeout=args.seconds+15)
            (out/'native.stdout.txt').write_text(stdout,encoding='utf-8');(out/'native.stderr.txt').write_text(stderr,encoding='utf-8')
            if (out/'CAPTURE.json').exists(): cap=json.loads((out/'CAPTURE.json').read_text())
            if p.returncode or not cap.get('restored') or not cap.get('freed'): raise RuntimeError(f'capture requires review: {cap}; {stderr}')
            if reader.alive():
                runtime_gate.recheck(reader,windows);save(out/'RESTORE_READBACK.json',{'original_windows_match':True})
            result=analyze(out)
            print(f"完整同步调用 {result['paired_calls']}，有效前后输入 {result['snapshot_pairs']}。五个观测点已恢复，临时内存已释放。",flush=True)
            if result['data_status']=='no_samples':
                print('未取得样本；请确认游戏未暂停、BOT正在活动。',flush=True);return 3
            if result['invalid_records'] or result['target_mismatches']: raise RuntimeError('record validity or actual-target mismatch; inspect capture')
            if not result['paired_calls']: raise RuntimeError('no paired synchronous calls; inspect coverage')
            if not result['snapshot_pairs']:
                print('未取得符合栈范围门的输入快照；本次只有边界经过时间和返回记录。',flush=True)
            return 0
    except BaseException as error:
        save(out/'ERROR.json',{'type':type(error).__name__,'error':str(error)})
        if allocation and not started: invoke('--free',allocation['pid'],allocation['creation_ticks'],allocation['allocation_base'])
        if started and not cap.get('restored'): print('未确认恢复，请退出BF2清除临时内存修改；磁盘DLL未改。',flush=True)
        raise
    finally: print(f'Results: {out}',flush=True)


if __name__=='__main__': sys.exit(main() or 0)
