"""Sequential native/offload CPU observation; does not measure FPS."""
import argparse
import json
from pathlib import Path
import subprocess
import sys
import time
import run

HERE=Path(__file__).resolve().parent


def compare(native,offload,out):
    a,b=(run.read(Path(p)/'PROCESS_CPU.json') for p in (native,offload))
    if (a['mode'],b['mode'])!=('native','offload'):raise ValueError('expected native then offload metrics')
    ap,bp=a['processes']['bf2'],b['processes']['bf2']
    same=(ap['pid'],ap['creation_ticks'])==(bp['pid'],bp['creation_ticks'])
    def row(m):
        game=m['processes']['bf2']
        return dict(game_cpu_seconds=game['cpu_seconds'],game_wall_seconds=game['elapsed_seconds'],
            game_core_equivalents=game['core_equivalents'],game_cycles=game['cycles'],
            measured_subset_core_equivalents=m['observed_total_core_equivalents'],
            helper_cpu_seconds=sum(v['cpu_seconds'] for k,v in m['processes'].items() if k!='bf2'))
    report=dict(native_results=str(native),offload_results=str(offload),same_game_process=same,
        native=row(a),offload=row(b),
        game_core_equivalent_difference=bp['core_equivalents']-ap['core_equivalents'] if same else None,
        measured_subset_core_difference=b['observed_total_core_equivalents']-a['observed_total_core_equivalents'] if same else None,
        limitations='Sequential windows, different bot states and task mix. Observed process subset excludes native owner helper and snapshot preparation. CPU/cycles are not FPS or a same-frame causal saving.')
    report['astar_activity']={}
    for label,path in (('native',native),('offload',offload)):
        summary=Path(path)/'ASYNC_SUMMARY.json'
        if summary.exists():report['astar_activity'][label]=run.read(summary)['requests_seen']
    report['both_phases_have_astar_work']=all(report['astar_activity'].get(k,0)>0 for k in ('native','offload'))
    run.save(Path(out)/'CPU_COMPARISON.json',report)
    return report


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--seconds',type=float,default=15,help='seconds per mode; default 15+15 formal seconds')
    parser.add_argument('--pid',type=int)
    parser.add_argument('--native-results',type=Path);parser.add_argument('--offload-results',type=Path)
    args=parser.parse_args()
    if bool(args.native_results)!=bool(args.offload_results):raise ValueError('supply both saved result paths')
    out=run.ROOT/'temp/runs/ai-path-expanded-ab-20261023'/str(time.time_ns());out.mkdir(parents=True)
    print('Results: '+str(out),flush=True)
    try:
        if args.native_results:
            a,b=args.native_results,args.offload_results
        else:
            if not 0<args.seconds<=120:raise ValueError('seconds per mode outside (0,120]')
            run.native.require_validation()
            metadata=run.native.helper.discover(args.pid);pid=metadata['pid'];results=[]
            print(f'顺序对照：原生{args.seconds:g}秒，再外部计算{args.seconds:g}秒。请保持同地图、BOT数量和相近视角。',flush=True)
            for mode,delay in (('native',8),('offload',3)):
                command=[sys.executable,'-X','utf8','-B',str(HERE/'run.py'),'--pid',str(pid),
                    '--mode',mode,'--seconds',str(args.seconds),'--delay',str(delay)]
                if mode=='offload':command.extend(['--prepared-from',str(results[0])])
                child=subprocess.Popen(command,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,encoding='utf-8')
                lines=[];result=None
                for line in child.stdout:
                    print(line,end='',flush=True);lines.append(line)
                    if line.startswith('Results: '):result=Path(line[len('Results: '):].strip())
                child.wait();(out/(mode+'.stdout.txt')).write_text(''.join(lines),encoding='utf-8')
                if child.returncode or result is None:raise RuntimeError(f'{mode} phase failed; see {out}')
                results.append(result)
            a,b=results
        report=compare(a,b,out)
        if not args.native_results and not report['same_game_process']:raise RuntimeError('game process changed between phases')
        print(json.dumps(report,ensure_ascii=False,indent=2))
    except BaseException as exc:
        run.save(out/'ERROR.json',dict(type=type(exc).__name__,error=str(exc)));raise
    finally:print('Results: '+str(out),flush=True)


if __name__=='__main__':main()
