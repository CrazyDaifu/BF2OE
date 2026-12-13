"""Capture real native numerical inputs/outputs and replay them as a batch in an external process."""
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
    p=subprocess.run([str(HERE.parent/'ai-boundary-cost-20261021'/'clock_probe.exe')],capture_output=True,text=True)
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
    if len(header)<40 or struct.unpack_from('<I',header,32)[0]!=payload.VARIANT:
        raise ValueError('record variant 9 required')
    data=(folder/'events.bin').read_bytes()
    if len(data)%128:raise ValueError('truncated logical event')
    pending={};cases=[];invalid=orphan=replaced=cw_changed=0;sites=Counter()
    for index,r in enumerate(struct.iter_unpack('<32I',data)):
        kind=r[1]
        if (r[0]!=2*index+1 or r[16]!=2*index+2 or kind not in payload.SITES
            or r[7]!=payload.SITES[kind]['rva']
            or any(r[i]!=r[i+16] for i in (1,2,3,4,5,7))):
            invalid+=1;continue
        sites[kind]+=1;key=(r[4],r[5]);w=r[8:16]+r[24:32]
        if kind==1:
            replaced+=key in pending;pending[key]=w
        else:
            start=pending.pop(key,None)
            if start is None:orphan+=1;continue
            cw_changed+=start[9]!=w[3]
            cases.append({'input_raw':list(start[:10]),'expected_raw':[r[6]&255,w[0],w[1]],
                          'fcw_after':w[3],'fpsw_before':start[14],'fpsw_after':w[14],
                          'helper_return_pc':hex(start[10]),'scan_return_pc':hex(start[11])})
    wire=b'BF2NUM01'+struct.pack('<I',len(cases))+b''.join(struct.pack('<10I',*c['input_raw']) for c in cases)
    (folder/'NUMERIC_INPUT.bin').write_bytes(wire)
    save(folder/'NATIVE_CASES.json',cases)
    result={'scope':'REAL_NATIVE_NUMERIC_LEAF_INPUT_OUTPUT_BATCH_REPLAY_NOT_ENGINE_REPLACEMENT',
            'data_status':'samples_present' if cases else 'no_samples',
            'paired_calls':len(cases),'site_counts':{s['name']:sites[k] for k,s in payload.SITES.items()},
            'invalid_records':invalid,'target_mismatches':struct.unpack_from('<I',header,36)[0],
            'unpaired_begins':len(pending),'unpaired_ends':orphan,'replaced_begins':replaced,
            'fcw_changed_pairs':cw_changed,
            'fcw_distribution':dict(Counter(hex(c['input_raw'][9]) for c in cases)),
            'native_al':dict(Counter(c['expected_raw'][0] for c in cases)),
            'native_output_changed_cases':sum(c['input_raw'][7:9]!=c['expected_raw'][1:] for c in cases),
            'limits':'Only bound scan68/helper lineage. Raw scalar/vector inputs and initial outputs are copied on the owner stack. External replay uses the original isolated x87 leaf algorithm, not an independent oracle. No game result commit, native skip, per-candidate RPC, deadline acceptance or FPS claim.'}
    save(folder/'ANALYSIS.json',result)
    return result


def replay(folder):
    cases=json.loads((folder/'NATIVE_CASES.json').read_text())
    if not cases:raise ValueError('no complete numerical calls to replay')
    output=folder/'NUMERIC_OUTPUT.bin'
    started=time.perf_counter()
    p=subprocess.run([str(HERE/'numeric_worker.exe'),str(folder/'NUMERIC_INPUT.bin'),str(output)],
                     capture_output=True,text=True,timeout=30)
    duration=time.perf_counter()-started
    (folder/'worker.stdout.txt').write_text(p.stdout,encoding='utf-8')
    (folder/'worker.stderr.txt').write_text(p.stderr,encoding='utf-8')
    if p.returncode:raise RuntimeError(f'numeric worker exit {p.returncode}: {p.stderr}')
    data=output.read_bytes()
    if len(data)!=12+12*len(cases) or data[:8]!=b'BF2OUT01' or struct.unpack_from('<I',data,8)[0]!=len(cases):
        raise ValueError('worker output shape mismatch')
    mismatches=[]
    for index,(actual,case) in enumerate(zip(struct.iter_unpack('<3I',data[12:]),cases)):
        if list(actual)!=case['expected_raw']:
            mismatches.append({'index':index,'actual':list(actual),'native':case['expected_raw']})
    result={'scope':'BATCHED_EXTERNAL_X87_BYTE_KERNEL_REPLAY_AGAINST_ACTUAL_NATIVE_OUTPUTS',
            'cases':len(cases),'exact_matches':len(cases)-len(mismatches),'mismatches':len(mismatches),
            'first_mismatches':mismatches[:20],'worker_process_wall_seconds':duration,
            'comparison':'AL plus both output DWORDs, including unmodified initial output fields',
            'limits':'Batch computed after capture in a separate process while BF2 may continue. No execution deadline or game application; process time is not AI time saved. This verifies isolated native-byte algorithm replay, not independent source-model equivalence.'}
    save(folder/'REPLAY_RESULT.json',result)
    return result


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pid',type=int);parser.add_argument('--seconds',type=float,default=20)
    parser.add_argument('--delay',type=float,default=8);parser.add_argument('--analyze',type=Path);parser.add_argument('--replay',type=Path)
    args=parser.parse_args()
    if args.analyze: print(json.dumps(analyze(args.analyze),indent=2));return 0
    if args.replay: print(json.dumps(replay(args.replay),indent=2));return 0
    if not 0<args.seconds<=30 or not 0<=args.delay<=30: raise ValueError('seconds in (0,30], delay in [0,30] required')
    out=ROOT/'temp'/'runs'/'ai-numeric-shadow-20261021'/str(time.time_ns());out.mkdir(parents=True)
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
                        for rva,size in ((0x326F40,0x448),(0x321D40,0x2EF),(0x3210E0,0xA5),(0x49D7C4,4),(0x53C850,4),(0x4EE510,4))]
            runtime_gate.recheck(reader,windows)
            save(out/'EXPECTATION.json',{'identity':identity,'record_variant':payload.VARIANT,
                 'expected':'Capture bound scan68 nested numerical leaf; preserve native return PC, AL branches, x87 state. Batch external replay compares AL and full output bits including initial unwritten fields. No engine result replacement.',
                 'delay_seconds':args.delay,'seconds':args.seconds,'capacity':payload.CAPACITY,
                 'record_fields':{'logical_bytes':128,'physical_records':2,'input':'6 vector words,radius,2 initial output words,FCW','output':'native AL,2 final output words,FCW,FPSW','lineage':'helper return3271CA and scan return418B1F'}, 'expectation':'Masked-x87 complete scalar input replay, not independent algorithm or game consumption.'})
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
            print(f"完整数值调用 {result['paired_calls']}。两个观测点已恢复，临时内存已释放。",flush=True)
            if result['data_status']=='no_samples':
                print('未取得样本；请确认游戏未暂停、BOT正在活动。',flush=True);return 3
            if any(result[k] for k in ('invalid_records','target_mismatches','replaced_begins','fcw_changed_pairs')): raise RuntimeError('record pairing invalid; inspect capture')
            if not result['paired_calls']: raise RuntimeError('no paired synchronous calls; inspect coverage')
            compared=replay(out)
            print(f"外部批量逐字匹配 {compared['exact_matches']}/{compared['cases']}。",flush=True)
            if compared['mismatches']:raise RuntimeError('external numeric replay differs from native; inspect REPLAY_RESULT.json')
            return 0
    except BaseException as error:
        save(out/'ERROR.json',{'type':type(error).__name__,'error':str(error)})
        if allocation and not started: invoke('--free',allocation['pid'],allocation['creation_ticks'],allocation['allocation_base'])
        if started and not cap.get('restored'): print('未确认恢复，请退出BF2清除临时内存修改；磁盘DLL未改。',flush=True)
        raise
    finally: print(f'Results: {out}',flush=True)


if __name__=='__main__': sys.exit(main() or 0)
