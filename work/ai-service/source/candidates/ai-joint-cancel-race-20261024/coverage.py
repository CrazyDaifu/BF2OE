"""Aggregate the actual exercise; unobserved rare branches stay unobserved."""
import json
from pathlib import Path
import struct
import runpy
from telemetry_review import review as review_telemetry
from migration_review import summarize as summarize_migration
from material_review import review as review_material


def read(path):
    return json.loads(Path(path).read_text(encoding='utf-8-sig'))


def summarize(session, joint):
    session = Path(session)
    lanes = {}
    for lane in ('local', 'cluster'):
        folder = session/lane
        summary = read(folder/'SUMMARY.json')
        workers = read(folder/'WORKER_EXIT.json')
        formal = folder/('capture' if lane == 'local' else 'formal')
        transport_path = (folder if lane == 'local' else formal)/'PUBLISHER_TRANSPORT.json'
        publisher = read(transport_path)
        cap=read(formal/'CAPTURE.json')
        if publisher.get('copy_policy')!='dirty-page-v1-full-proof':
            raise ValueError('joint candidate did not use the qualified dirty-page publisher')
        if (publisher['full_proof_read_bytes']!=publisher['proof_original_bytes']
                or publisher['local_copy_faults'] or publisher['partial_write_failures']
                or publisher['copy_fault_bytes_unknown']):
            raise ValueError('full proof bytes or dirty-page copy fault accounting did not pass')
        if (publisher.get('lock_policy')!='persistent-handle-bounded-batch-v1'
                or publisher['operation_mutex_create_calls']!=1
                or publisher['operation_mutex_handles_created']!=1
                or publisher['operation_mutex_close_calls']!=1
                or publisher['operation_mutex_handles_closed']!=1
                or publisher['operation_mutex_acquired']!=publisher['batches']+1
                or publisher['operation_mutex_released']!=publisher['batches']+1
                or publisher['operation_mutex_wait_calls']!=publisher['batches']+1
                or publisher['operation_mutex_release_calls']!=publisher['batches']+1
                or publisher['operation_mutex_timeouts'] or publisher['operation_mutex_abandoned']):
            raise ValueError('publisher did not complete one persistent-handle lock per batch and attach')
        config=read(session/'SESSION.json')
        if config.get('resident'):
            identity=read(folder/'PUBLISHER_IDENTITY.json')
            if (not cap.get('resident') or cap['requested_seconds']!=0
                    or cap['stop_reason']!='explicit_stop'
                    or cap['supervisor_pid']!=config['controller']['pid']
                    or cap['supervisor_creation_ticks']!=config['controller']['creation_ticks']
                    or cap['publisher_pid']!=identity['pid']
                    or cap['publisher_creation_ticks']!=identity['creation_ticks']):
                raise ValueError('native resident lifetime/process binding differs from the session')
        if lane == 'local':
            adoption = summary['adoption']
            publications = read(folder/'PUBLISHER.json')['publications']
            paths = [p['node_count'] for p in publications]
            releases = 0
            terminal_releases = 0
            with (folder/'PROOFS.bin').open('rb') as file:
                while True:
                    record = file.read(16)
                    if not record:
                        break
                    proof = file.read(0x10000)
                    if len(record) != 16 or len(proof) != 0x10000:
                        raise ValueError('local proof journal truncated')
                    if struct.unpack_from('<I', proof, 0xCC)[0]:
                        if struct.unpack_from('<I',proof,0xC4)[0]==0x3154474E:
                            terminal_releases += struct.unpack_from('<I', proof, 0xDC)[0] == 1
                        else:releases += struct.unpack_from('<I', proof, 0xDC)[0] == 1
            observed = dict(adopted=adoption['adopted'], output_verified=adoption['output_verified'],
                            released=releases)
            rare = dict(adoption.get('expanded_coverage', {}))
            terminal={k:adoption[k] for k in ('terminal_adopted','terminal_consumed','terminal_released')}
            if not (terminal['terminal_adopted']==terminal['terminal_consumed']==terminal['terminal_released']==terminal_releases):
                raise ValueError('local terminal adoption/consume/release totals differ')
            rare['negative_goal_terminal']=terminal
        else:
            requests = read(formal/'REQUESTS.json')
            paths = [len(r['reply']['nodes']) for r in requests if r.get('reply', {}).get('status') == 'found']
            proofs = read(formal/'PROOFS.json')
            observed = {k: summary[k] for k in ('adopted', 'output_verified', 'released')}
            terminal = {k: summary[k] for k in ('terminal_adopted','terminal_released','terminal_consumed')}
            if terminal['terminal_adopted']!=terminal['terminal_released']:
                raise ValueError('cluster terminal adoption/release totals differ')
            # Retained packets are exact bytes used by the native owner. Do not
            # infer a larger validation workload from path length alone.
            counts = [struct.unpack_from('<I', p.read_bytes(), 56)[0] for p in formal.glob('packet-*.bin')]
            rare = dict(long_path_replies_over_201=sum(n > 201 for n in paths),
                long_path_adopted_over_201=sum(p['adopted'] and p['node_count'] > 201 for p in proofs),
                maximum_validation_words=max(counts, default=0),
                packets_over_old_6000_word_capacity=sum(n > 6000 for n in counts))
            rare['finite_terminal_total']=terminal
            for kind,label in ((1,'disabled_goal_terminal'),(2,'unreachable_cut_terminal')):
                selected=[p for p in proofs if p['result_kind']==kind]
                rare[label]=dict(terminal_adopted=sum(p['adopted'] for p in selected),
                    terminal_consumed=sum(p['terminal_consumed'] for p in selected),
                    terminal_released=sum(p['released'] for p in selected))
            rare['dynamic_input'] = dict(
                requests_with_retry=sum(bool(r.get('retry_count')) for r in requests),
                redispatched=summary['counters'].get('redispatched', 0),
                stale_replies=summary['counters'].get('stale_reply', 0),
                rejection_reasons=summary['rejection_reasons'],
                refresh_events=[dict(request_id=r['request_id'], **e)
                    for r in requests for e in r.get('refresh_events', [])])
        if not (observed['adopted'] == observed['output_verified'] == observed['released']):
            raise ValueError(lane+' adopted/output/release totals differ')
        shared = publisher.get('transport') == 'shared-memory-v1'
        if (publisher['protocol'] != 'PWB2' or
                (not shared and publisher['proof_original_bytes'] and not publisher['proof_wire_bytes']) or
                (shared and any(publisher[k] for k in ('sent_bytes','received_bytes','remote_read_calls','remote_write_calls')))):
            raise ValueError(lane+' publisher transport proof counters invalid')
        old_hex_payload = publisher['proof_original_bytes']*2
        lanes[lane] = dict(**observed, maximum_reply_or_publication_nodes=max(paths, default=0),
            rare_coverage=rare, publisher_transport=publisher,
            proof_wire_fraction_of_old_hex_payload=(publisher['proof_wire_bytes']/old_hex_payload if old_hex_payload else None),
            worker_transport=workers['transport'], worker_exit_codes=workers['exit_codes'],
            worker_cleanup_errors=workers['errors'])
        lanes[lane]['shared_reader'] = read(folder/'SHARED_READER_METRICS.json')
        if lane == 'local':
            pending=summary['local_pending']
            if not pending['final_header_observed'] or pending['fault_counts'] or pending['failure']:
                raise ValueError('local pending final owner evidence is missing or rejected')
            lanes[lane]['local_pending']=pending
            lanes[lane]['native_plan']=read(folder/'NATIVE_PLAN_METRICS.json')
            plan = lanes[lane]['native_plan']
            if plan['native_build_ns'] != 0 or plan['worker_prepared_relocations'] <= 0:
                raise ValueError('local did not exercise worker-prepared numeric nodes')
            lanes[lane]['worker_preparation'] = dict(
                relocatedPlans=plan['worker_prepared_relocations'],
                preparedNodes=plan['worker_prepared_nodes'],hostNumericBuildNs=plan['native_build_ns'],
                replyNumericBytesPerNode=20,
                scope='Worker portal/slope/cost/F32 preparation; host verifies structure and relocates integers.')
            reviewer = runpy.run_path(str(Path(__file__).resolve().parent.parent/
                'ai-local-material-20261024/numeric_review.py'))
            try:
                numeric = reviewer['review'](folder)
            except reviewer['ReviewError'] as exc:
                (folder/'WORKER_PREPARED_NUMERIC_REVIEW.json').write_text(
                    json.dumps(exc.report,ensure_ascii=False,indent=2),encoding='utf-8')
                raise
            (folder/'WORKER_PREPARED_NUMERIC_REVIEW.json').write_text(
                json.dumps(numeric,ensure_ascii=False,indent=2),encoding='utf-8')
            lanes[lane]['worker_preparation']['postStopNumericReview'] = numeric
            lanes[lane]['native_mailbox']=read(folder/'NATIVE_MAILBOX_METRICS.json')
            mailbox_metrics = lanes[lane]['native_mailbox']
            stages=('generation','cost_object','cost_pointer','cost_record')
            calls=sum(mailbox_metrics[k+'_read_calls'] for k in stages)
            byte_count=sum(mailbox_metrics[k+'_read_bytes'] for k in stages)
            publication=read(folder/'PUBLISHER.json')
            failures=read(folder/'PACK_FAILURES.json')
            if (failures['total']!=publication['counters'].get('plan_rejected',0)
                    or sum(failures['counts'].values())!=failures['total']
                    or failures['retained']>failures['capacity']
                    or failures['retained']+failures['droppedDetails']!=failures['total']):
                raise ValueError('bounded pack failure evidence differs from actual caught failures')
            lanes[lane]['pack_failure_evidence']=dict(total=failures['total'],retained=failures['retained'],
                droppedDetails=failures['droppedDetails'],counts=failures['counts'])
            if (mailbox_metrics['geometry_read_calls'] != 0
                    or mailbox_metrics['unclassified_read_calls'] != 0
                    or mailbox_metrics['unclassified_read_bytes'] != 0
                    or calls != mailbox_metrics['reader_calls']
                    or byte_count != mailbox_metrics['reader_bytes']
                    or mailbox_metrics['snapshot_adopted_verified'] != adoption['adopted']
                    or adoption['owner_snapshots_verified'] != adoption['adopted']
                    or mailbox_metrics['snapshot_words_verified'] != adoption['owner_snapshot_words_verified']
                    or publication['counters']['owner_snapshot_verified'] != adoption['adopted']
                    or publication['counters']['owner_snapshot_words'] != adoption['owner_snapshot_words_verified']):
                raise ValueError('owner snapshots were not verified for every adopted successful route')
            lanes[lane]['owner_snapshots'] = dict(verified=adoption['owner_snapshots_verified'],
                wordsVerified=adoption['owner_snapshot_words_verified'],geometryRemoteReadCalls=0,
                readFaults=mailbox_metrics['snapshot_read_faults'],
                semanticMismatches=mailbox_metrics['snapshot_word_mismatches'],
                unsafeReadsets=mailbox_metrics['snapshot_unsafe_readsets'])
            if (any(mailbox_metrics[k] for k in ('cost_object_read_calls','cost_pointer_read_calls',
                    'cost_record_read_calls','cost_object_read_bytes','cost_pointer_read_bytes',
                    'cost_record_read_bytes','virtual_query_ex_calls'))
                    or mailbox_metrics['cost_snapshot_adopted_verified']!=adoption['adopted']
                    or publication['counters'].get('owner_cost_verified',0)!=adoption['adopted']
                    or mailbox_metrics['cost_snapshot_words_verified']!=2*publication['counters'].get('owner_cost_count',0)):
                raise ValueError('owner cost witnesses or zero success-pack cost RPM contract failed')
            lanes[lane]['owner_cost_snapshots']=dict(
                verified=mailbox_metrics['cost_snapshot_adopted_verified'],
                wordsVerified=mailbox_metrics['cost_snapshot_words_verified'],
                successPackCostRemoteReadCalls=0,
                readFaults=mailbox_metrics['cost_snapshot_read_faults'],
                mismatches=mailbox_metrics['cost_snapshot_mismatches'],
                boundsRejections=mailbox_metrics['cost_snapshot_bounds_rejections'])
            lanes[lane]['failure_coverage']=read(folder/'FAILURE_COVERAGE.json')
            material=review_material(folder)
            (folder/'MATERIAL_OVERLAY_REVIEW.json').write_text(json.dumps(material,ensure_ascii=False,indent=2),encoding='utf-8')
            lanes[lane]['material_overlays']=material
    telemetry = review_telemetry(session,joint)
    (session/'TELEMETRY_REVIEW.json').write_text(json.dumps(telemetry,ensure_ascii=False,indent=2),encoding='utf-8')
    migration = summarize_migration(session,joint)
    (session/'AI_MIGRATION_COVERAGE.json').write_text(json.dumps(migration,ensure_ascii=False,indent=2),encoding='utf-8')
    return dict(lanes=lanes,live_telemetry=telemetry,migration_coverage=migration,simultaneous_seconds=joint['formal_overlap_seconds'],
        worker_threads=joint['worker_threads'], all_native_owners_restored_freed=all(joint['restore_free'].values()),
        checks=['two concurrent search lanes', 'binary worker replies', 'shared mapping packets and exact proofs',
                'local finite negative-goal certificate and original failure consumer',
                'owned prepared cost descriptor and guarded original-owner current cost witness',
                'zero success-pack cost RPM/VQE and one persistent operation mutex per batch',
                'worker-owned portal/numeric node preparation and host integer relocation',
                'live 1Hz session/lane telemetry matched to final consume/release proofs',
                'original-owner actual word snapshots with finite range/SEH rejection',
                'host proof validation with zero geometry/cost RPM in success packets and fresh GEN',
                'unique cross-run/session identity and real rate consumer',
                'native packet construction', 'ordered small-batch operations',
                'coalesced fresh native control reads',
                'original-owner semantic validation and owned enabled revision',
                'dynamic input refresh and retry counters', 'native output', 'matched release', 'final ring drain',
                'permanent dispatch activation/deactivation', 'cooperative stop and target view unmapping'],
        limitations=['Long cluster paths and rare local branches require observed counters; zero means not exercised.',
                     'Wire byte comparison is a representation comparison, not measured latency, CPU saving or FPS.',
                     'One finite map session; no seamless map replacement or custom-kit-enabled compatibility claim.'])
