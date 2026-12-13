"""User entry with explicit functional qualification of the tested joint engine."""
import argparse
from pathlib import Path
import subprocess
import sys
import time
import run
from qualification import qualify


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--pid', type=int)
    p.add_argument('--seconds', type=float, default=30)
    p.add_argument('--delay', type=float, default=8)
    args = p.parse_args()
    if not 1 <= args.seconds <= 120 or not 0 <= args.delay <= 30:
        raise ValueError('duration/delay bounds')
    run.require_validation()
    for lane in run.SOURCES:
        process = subprocess.run([sys.executable, '-X', 'utf8', '-B', str(run.HERE/'lane.py'), lane, '--validate'],
                                 capture_output=True, text=True)
        if process.returncode:
            raise RuntimeError('基础候选验证门失败：' + lane + ':' + process.stderr)
    out = run.ROOT/'temp/runs/ai-joint-offload-20261023'/str(time.time_ns())
    out.mkdir(parents=True)
    print('Results: ' + str(out), flush=True)
    print(f'{args.delay:g}秒后串行准备两路地图；随后共同正式{args.seconds:g}秒。请保持BOT活动、未暂停。', flush=True)
    time.sleep(args.delay)
    config = run.preflight(args.pid)
    config.update(seconds=args.seconds, identity=run.identity())
    summary = run.execute(out, config)
    result = qualify(summary, args.seconds, (out/'STOP').exists())
    run.save(out/'FUNCTIONAL_RESULT.json', result)
    print('联合结果：' + result['status'], flush=True)
    print('Results: ' + str(out), flush=True)
    if result['status'] == 'failed':
        raise RuntimeError('联合实验失败，恢复状态及原因见Results')
    if result['status'] == 'insufficient':
        print('本轮覆盖不足，不能判定联合AI功能通过；请回传Results。', flush=True)


if __name__ == '__main__':
    main()
