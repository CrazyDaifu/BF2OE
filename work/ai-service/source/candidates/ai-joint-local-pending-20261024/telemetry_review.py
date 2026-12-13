"""Post-stop reconciliation of live counters with the existing verified ledger."""
import json
from pathlib import Path
from identity_component import session_nonce


def read(path):
    return json.loads(Path(path).read_text(encoding='utf-8-sig'))


def review(session, joint):
    session = Path(session)
    config = read(session/'SESSION.json')
    monitor = read(session/'telemetry/AI_TELEMETRY.json')
    session_nonce(config)
    session_id = config['session_id']
    if (monitor['sourceKind'] != 'reference-live' or monitor['state'] != 'stopped'
            or monitor['validationMode'] != 'qualified-full' or not monitor['snapshotComplete']
            or monitor['sessionId'] != session_id
            or monitor['process'] != dict(pid=config['pid'],creationTicks=str(config['creation_ticks']))
            or monitor['workerThreads'] != dict(configured=4,live=0)):
        raise ValueError('final live telemetry identity/state/worker receipt mismatch')
    stages = [value['state'] for value in monitor['stateHistory']]
    if not all(state in stages for state in ('preparing','running','stopping','stopped')):
        raise ValueError('live telemetry did not record the complete session stages')
    rate_view = read(session/'telemetry/AI_MONITOR.json')
    if (rate_view['sessionId'] != session_id or rate_view['sequence'] != monitor['sequence']
            or rate_view['state'] != 'stopped' or not rate_view['receiver']['accepted']
            or rate_view['receiver']['sequence'] != monitor['sequence']):
        raise ValueError('AI rate view did not consume the final matching aggregate')
    evidence=read(session/'telemetry/AI_RATE_EVIDENCE.json')
    if (evidence['sessionId']!=session_id or evidence['process']!=monitor['process']
            or evidence['error'] is not None or int(evidence['validRateIntervals'])<1):
        raise ValueError('retained rate evidence identity/count/write mismatch')
    sample=evidence['lastValidSample']
    if sample is None or sample['sessionId']!=session_id or sample['intervalSeconds']<=0:
        raise ValueError('no retained accepted non-null rate interval')
    witness=sample['counterWitness']
    seconds=(int(sample['monotonicNs'])-int(witness['previousMonotonicNs']))/1e9
    if seconds<=0 or abs(seconds-sample['intervalSeconds'])>1e-9:
        raise ValueError('rate evidence interval differs from its timestamps')
    checked_rates=0
    for lane,value in witness['lanes'].items():
        if value is None:continue
        section='ratesPerSecond' if value['section']=='lanes' else 'transportRatesPerSecond'
        expected_rate=(int(value['current'])-int(value['previous']))/seconds
        actual=sample[section][lane][value['metric']]
        if actual is None or abs(actual-expected_rate)>max(1e-9,abs(expected_rate)*1e-9):
            raise ValueError('retained rate differs from its exact counter witness')
        checked_rates+=1
    if checked_rates<1:
        raise ValueError('no independently checkable retained rate')
    results = {}
    for lane in ('local','cluster'):
        detail = monitor['lanes'][lane]
        summary = read(session/lane/'SUMMARY.json')
        c = detail['counters']
        adoption = summary['adoption'] if lane == 'local' else summary
        expected = dict(requestsObserved=summary['requests_seen'],
            dispatched=summary['counters']['dispatched'],replies=summary['counters']['replies'],
            successAdopted=adoption['adopted'],successOutput=adoption['output_verified'],
            successfulNodes=adoption['adopted_nodes'],terminalAdopted=adoption['terminal_adopted'],
            terminalConsumed=adoption['terminal_consumed'],terminalReleased=adoption['terminal_released'],
            workerPendingBatches=0,publishedAwaitingProof=0)
        if lane == 'local':
            publication = read(session/lane/'PUBLISHER.json')
            expected.update(published=len(publication['publications']),
                successReleased=publication['counters']['released'])
            pending=summary['local_pending']
            expected.update(localHeldReady=pending['held_ready'],localHeldSkips=pending['held_skip'],
                localHeldFaults=pending['fault_counts'],localHeldRequests=pending['actual_held_requests'],
                localActiveHeld=pending['active_held'])
        else:
            expected.update(published=summary['published'],successReleased=summary['released'])
            expected.update(cutTerminalAdopted=summary['terminal_types']['2']['adopted'],
                disabledGoalAdopted=summary['terminal_types']['1']['adopted'])
        wrong = {key:dict(live=c.get(key),verified=value) for key,value in expected.items()
            if c.get(key) != value}
        if wrong:
            raise ValueError(lane+' live telemetry ledger mismatch: '+str(wrong))
        if detail['sampleStatus'] != 'ok' or detail['cleanupConfirmed'] is not True:
            raise ValueError(lane+' live telemetry snapshot/cleanup is unconfirmed')
        if not detail['workerExitCodes'] or any(detail['workerExitCodes']):
            raise ValueError(lane+' live telemetry workers did not exit normally')
        if not (c['successAdopted'] == c['successOutput'] == c['successReleased']
                and c['terminalAdopted'] == c['terminalConsumed'] == c['terminalReleased']):
            raise ValueError(lane+' live consume/release counters differ')
        sample = read(session/'telemetry'/f'{lane}.json')
        workers = read(session/lane/'WORKER_EXIT.json')
        if (sample['sessionId'] != session_id or sample['process'] != monitor['process']
                or sample['lane'] != lane or detail['workerExitCodes'] != workers['exit_codes']
                or detail['cleanupConfirmed'] != joint['restore_free'][lane]):
            raise ValueError(lane+' final telemetry nonce/exit/cleanup binding differs')
        if sample['sequence'] < 2:
            raise ValueError(lane+' live telemetry never progressed beyond its first sample')
        results[lane] = dict(finalCountersMatch=True,samples=sample['sequence'],
            successfulAdoptions=c['successAdopted'],terminalAdoptions=c['terminalAdopted'])
    return dict(passed=True,sourceKind='reference-live',states=stages,lanes=results,
        runId=config['run_id'],sessionId=session_id,rateViewFinalMatches=True,
        validRateIntervals=int(evidence['validRateIntervals']),retainedRatesChecked=checked_rates,
        retainedRatePath=str(session/'telemetry/AI_RATE_EVIDENCE.json'),
        path=str(session/'telemetry/AI_TELEMETRY.json'),
        scope='Actual controller counters reconciled after cleanup; no new engine scan or FPS inference.')
