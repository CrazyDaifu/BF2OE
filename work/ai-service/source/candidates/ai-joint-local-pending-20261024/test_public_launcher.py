"""Real diagnostic/lifecycle subprocess chain against owned artificial targets.

Only discovery is redirected to fixture metadata. The normal case executes the
unchanged public lifecycle body for its full 30 seconds with the real collector,
owners, workers, telemetry, numeric review and combined report. Never uses BF2.
"""
import contextlib
import io
import json
from pathlib import Path
import subprocess
import sys
import time
import types

import diagnose

HERE = Path(__file__).resolve().parent


def main():
    out = HERE/'launcher-results'/str(time.time_ns())
    out.mkdir(parents=True)
    results = []
    original_preflight = diagnose.joint.preflight
    original_subprocess = diagnose.subprocess
    original_root, original_argv = diagnose.ROOT, sys.argv
    try:
        for case in ('normal_30s','child_import_failure'):
            folder = out/case
            folder.mkdir()
            host = None
            console = io.StringIO()
            try:
                if case == 'normal_30s':
                    host = subprocess.Popen([str(HERE.parent/'ai-local-pending-fixture-20261024/fixture_joint.exe'),
                        str(folder/'host.json'),'60','endpoint_material_joint_cut'],stdout=subprocess.PIPE,
                        stderr=subprocess.PIPE,text=True)
                    metadata = json.loads(host.stdout.readline())
                    metadata_path = folder/'HOST.json'
                    diagnose.joint.save(metadata_path,metadata)
                    config = original_preflight(fixture=metadata_path)
                else:
                    host = subprocess.Popen([str(diagnose.COLLECTOR_HOME/'fixture_crash.exe')],
                        stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True)
                    pid,ticks = map(int,host.stdout.readline().split())
                    config = dict(pid=pid,creation_ticks=ticks)
                launched = []
                root = folder/'execution'
                root.mkdir()

                def popen(command,**kwargs):
                    if str(HERE/'lifecycle.py') in command:
                        ready = list(root.glob('temp/runs/ai-joint-local-pending-diagnostic-20261024/*/debugger/READY.json'))
                        if len(ready) != 1:
                            raise AssertionError('lifecycle was launched before real collector READY')
                        launched.append(True)
                        if case == 'normal_30s':
                            program = (
                                'from pathlib import Path; import sys,runpy; '
                                f'sys.path.insert(0,{str(HERE)!r}); import run; '
                                'original=run.preflight; '
                                f'run.preflight=lambda pid=None: original(fixture=Path({str(metadata_path)!r})); '
                                f'run.ROOT=Path({str(root)!r}); '
                                f'sys.argv={command[4:]!r}; '
                                f'runpy.run_path({str(HERE/"lifecycle.py")!r},run_name="__main__")')
                        else:
                            program = 'raise ImportError("injected lifecycle child import failure")'
                        return subprocess.Popen([sys.executable,'-X','utf8','-B','-c',program],**kwargs)
                    return subprocess.Popen(command,**kwargs)

                diagnose.subprocess = types.SimpleNamespace(Popen=popen,PIPE=subprocess.PIPE,
                    STDOUT=subprocess.STDOUT,CREATE_NO_WINDOW=subprocess.CREATE_NO_WINDOW,
                    TimeoutExpired=subprocess.TimeoutExpired)
                diagnose.joint.preflight = lambda supplied_pid=None: dict(config)
                diagnose.ROOT = root
                sys.argv = ['diagnose.py','--pid',str(config['pid']),'--delay','0']
                caught = None
                with contextlib.redirect_stdout(console):
                    try:
                        diagnose.main()
                    except RuntimeError as exc:
                        caught = str(exc)
                if bool(caught) != (case == 'child_import_failure'):
                    raise AssertionError('unexpected diagnostic verdict: '+str(caught))
                reports = list(root.glob('temp/runs/ai-joint-local-pending-diagnostic-20261024/*/COMBINED_REPORT.json'))
                if len(reports) != 1 or launched != [True]:
                    raise AssertionError('public chain/report did not execute exactly once')
                diagnostic = reports[0].parent
                combined = diagnose.joint.read(reports[0])
                result = diagnose.joint.read(diagnostic/'RESULT.json')
                collector = diagnose.joint.read(diagnostic/'debugger/CAPTURE.json')
                if not (result['collector_exit'] == 0 and result['target_alive'] is True
                        and not result['capture_lost'] and collector['detach_ok']
                        and combined['access_violation_records'] == 0):
                    raise AssertionError('collector cleanup/target identity was not preserved')
                if case == 'normal_30s':
                    if not combined['passed'] or result['lifecycle_exit'] != 0 or len(combined['sessions']) != 2:
                        raise AssertionError('full public 30-second chain failed')
                    sessions=combined['sessions']
                    if sum(s['simultaneous_seconds'] for s in sessions) < 29.8:
                        raise AssertionError('public formal window/telemetry did not pass')
                    for session in sessions:
                        pending=session['lanes']['local']['local_pending']
                        if not pending['held_ready'] or not pending['held_skip'] or pending['fault_counts']:
                            raise AssertionError('public local pending branch was not safely exercised')
                        if not session['live_telemetry']['passed']:
                            raise AssertionError('public session telemetry did not pass')
                        numeric = session['lanes']['local']['worker_preparation']['postStopNumericReview']
                        if not numeric['passed'] or numeric['checked_found'] <= 0 or numeric['wrong']:
                            raise AssertionError('public post-stop numeric oracle did not execute')
                        folder_session=Path(session['session'])
                        if not diagnose.joint.read(folder_session/'SUMMARY.json')['planned_explicit_stop']:
                            raise AssertionError('resident session did not stop explicitly')
                    if sessions[0]['live_telemetry']['sessionId']==sessions[1]['live_telemetry']['sessionId']:
                        raise AssertionError('restart reused the telemetry session identity')
                    if not sum(s['lanes']['local']['material_overlays']['counts']['override_success_adopted'] for s in sessions):
                        raise AssertionError('public material exercise had no actual overlay adoption')
                    if not sum(s['lanes']['cluster']['rare_coverage']['unreachable_cut_terminal']['terminal_adopted'] for s in sessions):
                        raise AssertionError('public cut branch was never owner-adopted')
                    stdout,stderr = host.communicate(timeout=30)
                    if host.returncode:
                        raise AssertionError('artificial host failed: '+stdout+stderr)
                    for lane in ('local','cluster'):
                        native = diagnose.joint.read(folder/f'host.json.{lane}.json')
                        if native['wrong_gp'] or native['wrong_fp'] or (lane=='local' and native['wrong_state']):
                            raise AssertionError('native GP/FP preservation failed')
                elif combined['passed'] or result['lifecycle_exit'] == 0 or result['lifecycle_results']:
                    raise AssertionError('failed child was not propagated after cleanup')
                results.append(dict(case=case,passed=True,diagnostic=str(diagnostic),
                    expectedExit=0 if caught is None else 1,collectorDetached=True,
                    formalSeconds=sum(s['simultaneous_seconds'] for s in combined['sessions'])))
            finally:
                (folder/'console.txt').write_text(console.getvalue(),encoding='utf-8')
                if host is not None and host.poll() is None:
                    host.terminate()  # This test owns only artificial targets.
                    host.communicate(timeout=6)
        diagnose.joint.save(out/'RESULT.json',dict(passed=True,cases=results,
            identity=diagnose.joint.identity(),
            scope='Real collector and public lifecycle subprocess, artificial targets only; no BF2 access.'))
        print(json.dumps(dict(passed=True,out=str(out),cases=results),ensure_ascii=False))
    finally:
        diagnose.joint.preflight = original_preflight
        diagnose.subprocess = original_subprocess
        diagnose.ROOT,sys.argv = original_root,original_argv


if __name__ == '__main__':
    main()
