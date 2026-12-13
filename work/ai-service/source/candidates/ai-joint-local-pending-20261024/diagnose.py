"""Joint native packet/control-read test after crash capture is armed."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import threading
import time
import uuid

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
ENGINE = HERE
COLLECTOR_HOME = HERE.parent/'ai-crash-diagnostic-20261023'
sys.path.append(str(COLLECTOR_HOME))
sys.path.insert(0, str(ENGINE))
import run as joint
from process_guard import ProcessGuard
from memory_budget import survey
from final_report import collect


def wait_ready(child, folder):
    end = time.monotonic() + 15
    while not (folder/'READY.json').exists():
        if child.poll() is not None:
            raise RuntimeError('异常采集器未就绪，未启动AI实验；见debugger输出')
        if time.monotonic() > end:
            raise TimeoutError('异常采集器附加超时，未启动AI实验')
        time.sleep(.02)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pid', type=int)
    parser.add_argument('--delay', type=float, default=8)
    args = parser.parse_args()
    if not 0 <= args.delay <= 30:
        raise ValueError('delay bounds')
    joint.require_validation()
    qualification = joint.read(COLLECTOR_HOME/'VALIDATION.json')
    actual = hashlib.sha256((COLLECTOR_HOME/'crash_capture.exe').read_bytes()).hexdigest()
    if not qualification.get('passed') or qualification.get('collector_sha256') != actual:
        raise RuntimeError('异常采集器缺少匹配的人工验证')
    out = ROOT/'temp/runs/ai-joint-local-pending-diagnostic-20261024'/(str(time.time_ns())+'-'+uuid.uuid4().hex[:8])
    out.mkdir(parents=True)
    debugger = out/'debugger'
    debugger.mkdir()
    stop = out/'STOP_DEBUGGER'
    guard = None
    collector = None
    experiment = None
    log = None
    paths = []
    error = None
    combined_passed = False
    finished = threading.Event()
    watcher = None
    print('Results: ' + str(out), flush=True)
    try:
        config = joint.preflight(args.pid)
        guard = ProcessGuard(config['pid'], config['creation_ticks'])
        joint.save(out/'MEMORY_BEFORE.json', survey(config['pid'], config['creation_ticks']))
        joint.save(out/'EXPECTATION.json', dict(target=dict(pid=config['pid'],
            creation_ticks=config['creation_ticks']), engine_identity=joint.identity(),
            collector_sha256=actual,
            scope='Independent directed-closure failure, endpoint materials, RES5 worker echo, full owner proof and migration coverage; independent crash capture; not FPS acceptance.'))
        print(f'{args.delay:g}秒后先附加异常采集器；就绪后验证局部寻路异步等待、逐请求状态账、两路worker与完整owner采用，正式15秒×2轮。'
              '准备时间另计，请保持原地图、BOT和装备设置。', flush=True)
        time.sleep(args.delay)
        log = (out/'debugger.stdout.txt').open('w', encoding='utf-8')
        collector = subprocess.Popen([str(COLLECTOR_HOME/'crash_capture.exe'), '--pid', str(config['pid']),
            '--ticks', str(config['creation_ticks']), '--seconds', '150', '--out', str(debugger),
            '--stop-file', str(stop)], stdout=log, stderr=subprocess.STDOUT,
            creationflags=subprocess.CREATE_NO_WINDOW)
        wait_ready(collector, debugger)
        if collector.poll() is not None:
            raise RuntimeError('异常采集器已提前退出，未启动AI实验')
        if not guard.alive():
            raise RuntimeError('游戏在异常采集器就绪前退出，未启动AI实验')
        print('异常采集器已就绪，开始重现；异常会交回游戏处理。', flush=True)
        # Start this new candidate only after independent collector READY.
        experiment = subprocess.Popen([sys.executable, '-X', 'utf8', '-B', str(ENGINE/'lifecycle.py'),
            '--pid', str(config['pid']), '--rounds', '2', '--seconds', '15', '--delay', '0'],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding='utf-8')
        def monitor_capture():
            while not finished.wait(.05):
                if collector.poll() is not None and guard.alive() and experiment.poll() is None:
                    joint.save(out/'CAPTURE_LOST.json', dict(collector_exit=collector.returncode,
                        reason='Debugger ended while game and AI controller remained alive.'))
                    for value in list(paths):
                        root = Path(value)
                        (root/'STOP').touch()
                        for session in root.glob('round-*'):
                            (session/'STOP').touch()
        watcher = threading.Thread(target=monitor_capture, daemon=True)
        watcher.start()
        with (out/'lifecycle.stdout.txt').open('w', encoding='utf-8') as stream:
            for line in experiment.stdout:
                print(line, end='', flush=True)
                stream.write(line)
                stream.flush()
                if line.startswith('Results: '):
                    candidate = line[len('Results: '):].strip()
                    if candidate not in paths:
                        paths.append(candidate)
                    joint.save(out/'LIFECYCLE_RESULTS.json', paths)
            experiment.wait()
    except BaseException as exc:
        error = dict(type=type(exc).__name__, error=str(exc))
        joint.save(out/'ERROR.json', error)
        raise
    finally:
        if experiment is not None and experiment.poll() is None:
            # Do not terminate native owners or their controller during retirement.
            for path in paths:
                root = Path(path)
                (root/'STOP').touch()
                for session in root.glob('round-*'):
                    (session/'STOP').touch()
            try:
                experiment.wait(timeout=45)
            except subprocess.TimeoutExpired:
                print('原AI控制器仍在清理，恢复未确认；保留原件。', flush=True)
        stop.touch()
        if collector is not None:
            try:
                collector.wait(timeout=45)
            except subprocess.TimeoutExpired:
                print('异常采集器退出未确认，见debugger目录。', flush=True)
        if log is not None:
            log.close()
        finished.set()
        if watcher is not None:
            watcher.join(timeout=2)
        alive = guard.alive() if guard is not None else None
        if alive:
            try:
                joint.save(out/'MEMORY_AFTER.json', survey(guard.pid, guard.creation_ticks))
            except (OSError, ValueError, RuntimeError) as exc:
                joint.save(out/'MEMORY_AFTER_ERROR.json', dict(error=str(exc)))
        if guard is not None:
            guard.close()
        result = dict(diagnostic_finished=collector is not None and collector.poll() is not None,
            collector_exit=collector.poll() if collector else None,
            lifecycle_exit=experiment.poll() if experiment else None,
            target_alive=alive, lifecycle_results=paths, error=error,
            capture_lost=(out/'CAPTURE_LOST.json').exists(),
            scope='Crash evidence only. A reproduced crash is not a successful AI test.')
        joint.save(out/'RESULT.json', result)
        try:
            combined = collect(out, result)
            combined_passed = combined['passed']
            joint.save(out/'COMBINED_REPORT.json', combined)
            for session in combined['sessions']:
                if session.get('coverage_available'):
                    print('共同正式时长：'+str(round(session['simultaneous_seconds'], 3))+'秒。', flush=True)
                    for lane, data in session['lanes'].items():
                        transport=data['publisher_transport']
                        if transport.get('copy_policy')=='dirty-page-v1-full-proof':
                            print(f'  差分页发布：完整/差分={transport["publish_full_count"]}/{transport["publish_sparse_count"]}，'
                                f'实际payload复制={transport["publish_payload_bytes"]}字节；完整proof读取={transport["full_proof_read_bytes"]}字节。',flush=True)
                        print(f'{lane}: 采用/原生输出/释放={data["adopted"]}/{data["output_verified"]}/{data["released"]}，'
                              f'复用={data["slot_reuses"]}。', flush=True)
                        if transport.get('transport') == 'shared-memory-v1':
                            print(f'  共享映射：{transport["calls"]}项操作；本地读'
                                  f'{transport["shared_read_bytes"]}字节、写{transport["shared_write_bytes"]}字节；'
                                  'publisher无管道和远程读写。', flush=True)
                            print(f'  批次锁：{transport["calls"]}项操作/{transport["batches"]}批，'
                                f'锁获取/释放={transport["operation_mutex_acquired"]}/{transport["operation_mutex_released"]}'
                                '（各含1次attach）；句柄仅创建/关闭各1次。',flush=True)
                            reader=data['shared_reader']
                            print(f'  reader：共享读取{reader["shared_read_calls"]}次，'
                                  f'引擎对象远程读取{reader["remote_read_calls"]}次。', flush=True)
                        else:
                            print(f'  通信：{transport["calls"]}项操作合为{transport["batches"]}批，'
                                  f'packet传输={transport["packet_wire_bytes"]}字节。', flush=True)
                        print(f'  publisher远程I/O：读{transport["remote_read_calls"]}次/'
                              f'{transport["remote_read_requested_bytes"]}字节，'
                              f'写{transport["remote_write_calls"]}次/'
                              f'{transport["remote_write_requested_bytes"]}字节（API请求量）。', flush=True)
                        if lane=='local':
                            preparation=data['worker_preparation']
                            snapshot=data['owner_snapshots']
                            print(f'  原owner快照={snapshot["verified"]}份/'
                                  f'{snapshot["wordsVerified"]}DWORD已核；host geometry RPM={snapshot["geometryRemoteReadCalls"]}。',flush=True)
                            print(f'  安全读故障/内容变化/无效读集={snapshot["readFaults"]}/'
                                  f'{snapshot["semanticMismatches"]}/{snapshot["unsafeReadsets"]}。',flush=True)
                            pending=data['local_pending']
                            print(f'  局部异步：原owner准入{pending["held_ready"]}次、等待跳过原生推进{pending["held_skip"]}次、故障{pending["fault_counts"]}次。',flush=True)
                            print(f'  worker准备路径={preparation["relocatedPlans"]}份/'
                                  f'{preparation["preparedNodes"]}节点；host数值重建={preparation["hostNumericBuildNs"]}ns。',flush=True)
                            print(f'  路径验证/重定位={data["native_plan"]["plan_calls"]}次；'
                                  '失败结果/取消/退休覆盖见FAILURE_COVERAGE.json。', flush=True)
                            print(f'  native封包={data["native_mailbox"]["pack_succeeded"]}/'
                                  f'{data["native_mailbox"]["pack_calls"]}次，'
                                  f'封包reader调用={data["native_mailbox"]["reader_calls"]}次。', flush=True)
                            batch=data['native_mailbox']
                            cost=data['owner_cost_snapshots']
                            print(f'  原owner成本快照={cost["verified"]}份/{cost["wordsVerified"]}DWORD已核；'
                                  f'成功封包成本RPM={cost["successPackCostRemoteReadCalls"]}，'
                                  f'VirtualQueryEx={batch["virtual_query_ex_calls"]}。',flush=True)
                            print(f'  成本读取故障/不匹配/无效范围={cost["readFaults"]}/{cost["mismatches"]}/{cost["boundsRejections"]}。',flush=True)
                            terminal=data['rare_coverage']['negative_goal_terminal']
                            print(f'  负成本目标终态：采用{terminal["terminal_adopted"]}次、原生消费{terminal["terminal_consumed"]}次、'
                                  f'匹配释放{terminal["terminal_released"]}次。',flush=True)
                        else:
                            terminal=data['rare_coverage']['finite_terminal_total']
                            print(f'  区域失败终态合计：采用{terminal["terminal_adopted"]}次、原生消费{terminal["terminal_consumed"]}次、'
                                  f'匹配释放{terminal["terminal_released"]}次。',flush=True)
                            cut=data['rare_coverage']['unreachable_cut_terminal']
                            print(f'  其中不可达闭包：采用{cut["terminal_adopted"]}次、原生消费{cut["terminal_consumed"]}次、匹配释放{cut["terminal_released"]}次。',flush=True)
                            dynamic=data['rare_coverage']['dynamic_input']
                            print(f'  动态输入：{dynamic["requests_with_retry"]}个请求重算，'
                                  f'重派{dynamic["redispatched"]}次，旧回复丢弃{dynamic["stale_replies"]}次。',flush=True)
                    if session.get('live_telemetry'):
                        print('  AI实时遥测已与最终消费/释放账核对：'+session['live_telemetry']['path'],flush=True)
                        print('  每秒速率监测：'+str(Path(session['live_telemetry']['path']).with_name('AI_MONITOR.json'))+'（非FPS）。',flush=True)
            print('综合结果：'+('passed' if combined['passed'] else '未完整通过，见COMBINED_REPORT.json'), flush=True)
        except (OSError, ValueError, KeyError, TypeError) as report_error:
            joint.save(out/'REPORT_ERROR.json', dict(error=str(report_error)))
            print('自动汇总失败，原始采集保留：'+str(report_error), flush=True)
        print('诊断结束，请回传最外层Results；是否捕获异常以debugger记录为准。', flush=True)
        print('Results: ' + str(out), flush=True)

    if not combined_passed:
        raise RuntimeError('综合AI测试未通过，请回传最外层Results；原游戏与采集器清理状态已记录。')


if __name__ == '__main__':
    main()
