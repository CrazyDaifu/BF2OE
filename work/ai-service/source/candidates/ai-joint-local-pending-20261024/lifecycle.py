"""One comprehensive joint exercise, with optional finite restart rounds."""
import argparse
from pathlib import Path
import subprocess
import sys
import time
import run
from identity_component import new_run_id

HERE = Path(__file__).resolve().parent
qualify = run.bridge_support.load('_joint_lifecycle_qualification',HERE/'qualification.py').qualify
summarize = run.bridge_support.load('_joint_lifecycle_coverage',HERE/'coverage.py').summarize


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pid', type=int)
    parser.add_argument('--rounds', type=int, default=2)
    parser.add_argument('--seconds', type=float, default=15)
    parser.add_argument('--delay', type=float, default=8)
    args = parser.parse_args()
    if not 1 <= args.rounds <= 3 or not 1 <= args.seconds <= 30 or not 0 <= args.delay <= 30:
        raise ValueError('bounded lifecycle rounds/duration/delay')
    run.require_validation()
    for lane in run.SOURCES:
        check = subprocess.run([sys.executable, '-X', 'utf8', '-B', str(run.HERE/'lane.py'),
            lane, '--validate'], capture_output=True, text=True)
        if check.returncode:
            raise RuntimeError('基础验证门失败：' + lane + ':' + check.stderr)
    out = run.ROOT/'temp/runs/ai-joint-local-pending-20261024'/str(time.time_ns())
    out.mkdir(parents=True)
    print('Results: ' + str(out), flush=True)
    print(f'{args.delay:g}秒后开始{args.rounds}轮，每轮正式{args.seconds:g}秒；'
          '原生owner持续运行至主控显式STOP；轮间完整释放并重新准备。准备时间另计，请保持同一地图及BOT活动。', flush=True)
    time.sleep(args.delay)
    first = None
    run_id = new_run_id()
    results = []
    try:
        for index in range(args.rounds):
            if (out/'STOP').exists():
                break
            config = run.preflight(first['pid'] if first else args.pid)
            target = dict(pid=config['pid'], creation_ticks=config['creation_ticks'])
            if first is not None and target != first:
                raise RuntimeError('游戏进程实例已变化，不继续安装')
            first = target
            config.update(seconds=args.seconds, identity=run.identity(),run_id=run_id,resident=True)
            session = out/f'round-{index+1}'
            print(f'第{index+1}/{args.rounds}轮：重新准备及启动。', flush=True)
            summary = run.execute(session, config)
            result = qualify(summary, args.seconds, (session/'STOP').exists())
            if result['functional_passed']:
                run.save(session/'COVERAGE.json', summarize(session, summary))
            run.save(session/'FUNCTIONAL_RESULT.json', result)
            results.append(dict(session=str(session), **result))
            run.save(out/'PROGRESS.json', dict(target=target, rounds=results))
            if result['status'] != 'passed':
                break
        passed = len(results) == args.rounds and all(r['functional_passed'] for r in results)
        run.save(out/'RESULT.json', dict(passed=passed, target=first, rounds=results,
            requested_formal_seconds=args.rounds*args.seconds,
            scope='Two explicit-stop single-map resident activations with finite test windows; not unbounded retention, seamless map-switch or FPS acceptance.'))
        print('联合功能与通信结果：' + ('passed' if passed else '未完整通过，见各轮恢复和原因'), flush=True)
        if not passed:
            raise RuntimeError('生命周期测试未完整通过，请回传Results')
    except BaseException as exc:
        run.save(out/'ERROR.json', dict(type=type(exc).__name__, error=str(exc)))
        raise
    finally:
        print('Results: ' + str(out), flush=True)


if __name__ == '__main__':
    main()
