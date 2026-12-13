"""Native artificial-host gate for restart and controller-loss recovery."""
import argparse
import json
from pathlib import Path
import subprocess
import sys
import time
import uuid
import run
from coverage import summarize
from process_guard import ProcessGuard
from session_lock import SessionLease

HERE = Path(__file__).resolve().parent
CASES = ('normal', 'goal_terminal', 'local_terminal', 'prepare', 'grow', 'empty', 'stop', 'peer_failure_local', 'peer_failure_cluster',
         'restart', 'resident_restart', 'resident_stop','resident_limit', 'controller_loss_armed', 'controller_loss_active','resident_controller_loss_active',
         'material_reopen','material_block','material_stale','material_nonendpoint','cut_terminal','cut_reopen','local_pending','local_pending_blocked')
MATERIAL_MODES=dict(material_reopen='endpoint_material',material_block='endpoint_material_block',
    material_stale='endpoint_material_after_ready',material_nonendpoint='nonendpoint_material')


def until(predicate, timeout, message):
    end = time.monotonic() + timeout
    while not predicate():
        if time.monotonic() > end:
            raise TimeoutError(message)
        time.sleep(.02)


def assert_reaped(session):
    children = run.read(session/'CHILDREN.json')
    for lane in run.SOURCES:
        until(lambda: (session/lane/'WORKER_EXIT.json').exists(), 18, lane + ' worker exit')
        workers = run.read(session/lane/'WORKER_EXIT.json')
        assert not workers['errors'] and all(c is not None for c in workers['exit_codes']), workers
        # Process handles are latched during the running session by the harness.
        # Saved PIDs are evidence only; do not infer exited identity from PID reuse.
        assert (session/lane/'READY.json').exists()
    return children


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('case', choices=CASES)
    args = parser.parse_args()
    out = HERE/'fixture-results'/(str(time.time_ns())+'-'+uuid.uuid4().hex[:8])
    out.mkdir(parents=True)
    host = None
    controller = None
    guards = []
    logs = []
    try:
        loss_case=args.case.removeprefix('resident_')
        is_loss=loss_case.startswith('controller_loss')
        duration = 20 if args.case in ('restart','resident_restart') else 12 if is_loss or args.case == 'prepare' else 8
        fixture_mode=MATERIAL_MODES.get(args.case,args.case if args.case in ('grow', 'empty', 'goal_terminal', 'local_terminal','cut_terminal','cut_reopen','local_pending','local_pending_blocked') else 'normal')
        host = subprocess.Popen([str(HERE.parent/'ai-local-pending-fixture-20261024/fixture_joint.exe'), (out/'host.json').as_posix(),
            str(duration), fixture_mode],
            stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        metadata = json.loads(host.stdout.readline())
        run.save(out/'HOST.json', metadata)
        identity = run.identity()
        from identity_component import new_run_id
        outer_run_id = new_run_id()
        summaries = []
        if is_loss:
            session = out/'session'
            log = (out/'controller.stdout.txt').open('w', encoding='utf-8')
            logs.append(log)
            controller = subprocess.Popen([sys.executable, '-X', 'utf8', '-B', str(HERE/'run.py'),
                '--fixture-metadata', str(out/'HOST.json'), '--out', str(session),
                '--seconds', '10', '--delay', '0', '--case', loss_case,
                *(['--resident'] if args.case.startswith('resident_') else [])], stdout=log, stderr=subprocess.STDOUT)
            until(lambda: (session/'FAULT_READY.json').exists() or controller.poll() is not None,
                  20, 'fault checkpoint')
            assert controller.poll() is None, 'controller failed before fault checkpoint'
            config = run.read(session/'SESSION.json')
            for lane in run.SOURCES:
                child = run.read(session/'CHILDREN.json')[lane]
                guards.append(ProcessGuard(child['pid']))
                for pid in run.read(session/lane/'READY.json')['worker_pids']:
                    guards.append(ProcessGuard(pid))
            # Duplicate supervisor rejected while the first one owns the session.
            try:
                duplicate = SessionLease(config['pid'], config['creation_ticks'])
            except RuntimeError:
                pass
            else:
                duplicate.close()
                raise AssertionError('duplicate live supervisor was admitted')
            controller.terminate()  # Artificial Python supervisor only.
            controller.wait(timeout=5)
            for lane in run.SOURCES:
                capture = run.capture_path(session, lane)
                until(lambda: (capture/'CAPTURE.json').exists(), 25, lane + ' capture restoration')
                cap = run.read(capture/'CAPTURE.json')
                assert cap['restored'] and cap['freed'], cap
                until(lambda: (session/lane/'CONTROLLER_LOST.json').exists(), 5, lane + ' controller loss')
            until(lambda: all(not g.alive() for g in guards), 18, 'lane/worker objects must exit')
            assert_reaped(session)
            lease = SessionLease(config['pid'], config['creation_ticks'])
            lease.close()
            run.preflight(fixture=out/'HOST.json')  # All 17 original windows, same host.
            summaries.append(dict(controller_killed=True, both_lanes_restored=True,
                all_lanes_workers_exited=True, duplicate_rejected=True, lease_reacquired=True))
        else:
            rounds = 2 if args.case in ('restart','resident_restart') else 1
            for index in range(rounds):
                config = run.preflight(fixture=out/'HOST.json')
                config.update(seconds=0 if args.case in ('resident_stop','resident_limit') else 2,identity=identity,run_id=outer_run_id,
                    resident=args.case in ('resident_restart','resident_stop','resident_limit','material_reopen','material_block','material_stale','material_nonendpoint','cut_terminal','cut_reopen','local_pending','local_pending_blocked'))
                if args.case=='resident_limit':config['resource_limits']=dict(max_requests=1)
                if args.case == 'prepare':
                    config.update(exercise_preparation=True, preparation_seconds=1)
                session = out/f'session-{index+1}'
                summary = run.execute(session, config,
                    'normal' if args.case in ('restart','resident_restart','resident_limit') or args.case in MATERIAL_MODES else 'stop' if args.case=='resident_stop' else args.case)
                assert host.poll() is None, 'host ended before restoration'
                assert summary['restore_free'] == dict(local=True, cluster=True), summary
                assert summary['worker_threads'] == 4, summary
                if args.case=='resident_limit':
                    assert summary['resident'] and summary['session_guard'] and not summary['planned_explicit_stop'],summary
                    assert any(v['reason']=='max_requests_exceeded' for v in summary['session_guard'].values()),summary
                if args.case=='resident_stop':
                    assert summary['resident'] and not summary['planned_explicit_stop'],summary
                    assert summary['formal_overlap_seconds']>=.5,summary
                    for lane in run.SOURCES:
                        cap=run.read(run.capture_path(session,lane)/'CAPTURE.json')
                        assert cap['resident'] and cap['requested_seconds']==0,cap
                if args.case.startswith('peer_failure') or args.case=='local_pending_blocked':
                    assert not summary['passed'], summary
                    if args.case=='local_pending_blocked':
                        assert (session/'local/PENDING_ABORT.json').exists(),summary
                else:
                    assert summary['passed'], summary
                if args.case in ('normal', 'goal_terminal', 'local_terminal', 'prepare', 'grow', 'empty', 'restart','resident_restart'):
                    assert summary['both_lanes_adopted'], summary
                    assert summary['formal_overlap_seconds'] >= 1.8, summary
                if args.case in ('material_reopen','material_block'):
                    assert summary['both_lanes_adopted'] and summary['formal_overlap_seconds']>=1.8,summary
                    publication=run.read(session/'local/PUBLISHER.json')
                    changed=[p for p in publication['proofs'] if p['material_overrides'] and p['adopted']]
                    assert changed,'no actual adopted material overlay'
                    if args.case=='material_reopen':assert any(p['kind']=='found' for p in changed),changed
                    else:assert any(p['kind']=='negative_goal' for p in changed),changed
                if args.case in ('material_stale','material_nonendpoint'):
                    assert summary['session_guard'].get('local',{}).get('reason')=='owner_snapshot_invalid',summary
                    assert not summary['planned_explicit_stop'],summary
                    publication=run.read(session/'local/PUBLISHER.json')
                    rejected=[p for p in publication['proofs'] if not p['adopted'] and p.get('owner_snapshot',{}).get('status')=='word_mismatch']
                    assert rejected,'changed path bytes were not rejected by original owner'
                if args.case=='local_pending':
                    pending=run.read(session/'local/SUMMARY.json')['local_pending']
                    assert pending['held_ready']>0 and pending['held_skip']>0 and not pending['fault_counts'],pending
                if args.case=='cut_reopen':
                    cluster_summary=run.read(session/'cluster/SUMMARY.json')
                    assert cluster_summary['counters'].get('redispatched',0)>0,cluster_summary
                    assert cluster_summary['rejection_reasons'].get('20',0)>0,cluster_summary
                if args.case in ('goal_terminal','cut_terminal'):
                    terminal = run.read(session/'cluster/SUMMARY.json')
                    assert terminal['terminal_adopted'] > 0, terminal
                    assert terminal['terminal_adopted'] == terminal['terminal_released'], terminal
                    assert terminal['terminal_consumed'] == terminal['terminal_adopted'], terminal
                    if args.case=='cut_terminal':assert terminal['terminal_types']['2']['adopted']>0,terminal
                    assert terminal['adopted'] == terminal['output_verified'] == terminal['released'] > 0, terminal
                if args.case == 'local_terminal':
                    terminal = run.read(session/'local/ADOPTION_REVIEW.json')
                    assert terminal['terminal_adopted'] > 0, terminal
                    assert terminal['terminal_adopted'] == terminal['terminal_consumed'] == terminal['terminal_released'], terminal
                    # Local success release totals are read from exact PROOFS.bin
                    # by summarize() below, rather than a nonexistent summary key.
                    assert terminal['adopted'] == terminal['output_verified'] > 0, terminal
                assert all(c is not None for c in summary['child_exit_codes'].values())
                if summary['both_lanes_adopted']:
                    run.save(session/'COVERAGE.json', summarize(session, summary))
                assert_reaped(session)
                run.preflight(fixture=out/'HOST.json')
                summaries.append(summary)
            if args.case in ('restart','resident_restart'):
                sessions=[run.read(out/f'session-{i}/SESSION.json') for i in (1,2)]
                assert all(s['run_id']==outer_run_id for s in sessions)
                assert sessions[0]['session_id']!=sessions[1]['session_id']
                if args.case=='resident_restart':
                    for i in (1,2):
                        session=out/f'session-{i}'
                        assert run.read(session/'SUMMARY.json')['planned_explicit_stop']
                        assert not run.read(session/'SUMMARY.json')['session_guard']
                        for lane in run.SOURCES:
                            cap=run.read(run.capture_path(session,lane)/'CAPTURE.json')
                            assert cap['resident'] and cap['requested_seconds']==0,cap
        allocations = [dict(path=str(p), **run.read(p)) for p in out.glob('session*/**/ALLOCATED.json')]
        assert len(allocations) >= 2 and all(a['mapping_size'] == 0x491000
            and a['mapping_offset'] == 0x1000 and a['mapping_name'] for a in allocations), allocations
        assert len({a['mapping_name'] for a in allocations}) == len(allocations)
        stdout, stderr = host.communicate(timeout=23)
        assert host.returncode == 0, dict(exit=host.returncode, stdout=stdout, stderr=stderr)
        joint = run.read(out/'host.json')
        local = run.read(out/'host.json.local.json')
        cluster = run.read(out/'host.json.cluster.json')
        assert joint['local_exit'] == joint['cluster_exit'] == 0, joint
        assert not any(local[k] for k in ('wrong_gp', 'wrong_fp', 'wrong_pc', 'wrong_args', 'wrong_state')), local
        assert cluster['wrong_fp'] == cluster['wrong_gp'] == 0, cluster
        if args.case=='local_pending':assert local['pending_steps']>0 and local['pending_polls_verified']>0,local
        if args.case=='cut_reopen':assert cluster['cut_reopens']>0,cluster
        if args.case in ('goal_terminal','cut_terminal'):
            assert cluster['fixture_case'] == args.case, cluster
            assert cluster['terminal_adopted'] > 0 and cluster['terminal_consumed'] >= cluster['terminal_adopted'], cluster
            assert cluster['terminal_reuses'] > 0, cluster
            if args.case=='cut_terminal':assert cluster['cut_adopted']>0,cluster
            assert cluster['bounded_navigation_cleanup_calls'] == cluster['terminal_consumed'], cluster
            assert cluster['terminal_no_output'] and cluster['terminal_result_preserved'], cluster
            assert cluster['consumes'] > 0 and cluster['adopted_cycles'] > 0, cluster
            assert cluster['fp_config_mask'] == 63, cluster
        if args.case == 'local_terminal':
            assert local['fixture_case'] == 'local_terminal', local
            assert local['terminal_adopted'] > 0 and local['terminal_consumed'] >= local['terminal_adopted'], local
            assert local['terminal_resets'] == local['terminal_consumed'] and local['terminal_reuses'] > 0, local
            assert local['terminal_no_output'] and local['terminal_result_preserved'], local
            assert local['original_B4150_raw3'] and local['original_46C70_raw3'] and local['original_47DE0_release'] and local['original_44E60_reset'], local
            assert not local['full_B2ED0_tested'] and local['bounded_container_helpers'], local
            assert local['consumes'] > 0 and local['adopted_cycles'] > 0 and local['fp_config_mask'] == 63, local
        run.save(out/'RESULT.json', dict(passed=True, case=args.case, identity=identity,
            summaries=summaries, allocations=allocations, shared_bridge_passed=True,
            host=dict(joint=joint, local=local, cluster=cluster),
            scope='Artificial lifetime/restart/controller-loss gate; not game/map-switch/FPS acceptance.'))
        print(json.dumps(dict(passed=True, case=args.case, out=str(out)), ensure_ascii=False), flush=True)
    except BaseException as exc:
        run.save(out/'ERROR.json', dict(type=type(exc).__name__, error=str(exc)))
        raise
    finally:
        if controller is not None and controller.poll() is None:
            # Ask the controller's lanes to retire; leave native owners untouched.
            (out/'session'/'STOP').touch()
            try:
                controller.wait(timeout=40)
            except subprocess.TimeoutExpired:
                pass
        for guard in guards:
            guard.close()
        for log in logs:
            log.close()
        if host is not None and host.poll() is None:
            try:
                host.communicate(timeout=23)
            except subprocess.TimeoutExpired:
                host.terminate()  # Bounded artificial process, never BF2.
                host.wait(timeout=5)


if __name__ == '__main__':
    main()
