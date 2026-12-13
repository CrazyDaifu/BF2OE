"""Lifetime adapter for owned-computation workers only; never native owners."""
import queue
import threading
import json

EXECUTION_PREFIX = b'BF2OE_WORKER_EXEC_V1 '


def execution_observation(service):
    """Optional, bounded normal-QUIT stderr metadata; never a lifecycle gate."""
    try:
        process = getattr(service, 'process', None)
        if process is None or process.poll() is None:
            return dict(status='pending', reason='worker_running_or_not_started')
        if process.poll() != 0 or getattr(service, 'acknowledged', False) is not True:
            return dict(status='unavailable', reason='normal_quit_not_confirmed')
        drain = getattr(service, 'stderr_thread', None)
        if drain is not None and drain.is_alive():
            return dict(status='unavailable', reason='stderr_not_drained')
        tail = bytes(getattr(service, 'stderr_tail', b''))[-65536:]
        lines = [line for line in tail.splitlines() if line.startswith(EXECUTION_PREFIX)]
        if len(lines) != 1:
            return dict(status='unavailable', reason='missing_or_duplicate_normal_quit_summary')
        raw = lines[0][len(EXECUTION_PREFIX):]
        if len(raw) > 32768:
            raise ValueError('execution summary length')
        value = json.loads(raw)
        if not isinstance(value, dict) or set(value) != {
                'schema', 'samplePolicy', 'lane', 'graphGeneration', 'completedBatches',
                'configuredThreads', 'untrackedThreadSlots', 'processorApiAvailable', 'process', 'threads'}:
            raise ValueError('execution summary fields')
        for key in ('schema', 'graphGeneration', 'completedBatches', 'configuredThreads', 'untrackedThreadSlots'):
            if type(value[key]) is not int or not 0 <= value[key] <= 0xffffffffffffffff:
                raise ValueError('execution summary identity type')
        if (value['schema'] != 1 or value['samplePolicy'] != 'first-job-per-active-thread-per-batch'
                or value['lane'] != ('local' if service.lane == 1 else 'cluster')
                or value['graphGeneration'] != service.graph_generation
                or value['configuredThreads'] != service.threads
                or value['completedBatches'] != service.completed
                or value['untrackedThreadSlots'] != 0 or type(value['processorApiAvailable']) is not bool):
            raise ValueError('execution summary identity')
        def integer(item, maximum=0xffffffffffffffff):
            if type(item) is not int or not 0 <= item <= maximum:
                raise ValueError('execution summary integer')
            return item
        threads = value['threads']
        if type(threads) is not list or not 1 <= len(threads) <= 4 or len(threads) != service.threads:
            raise ValueError('execution summary thread bound')
        for slot, thread in enumerate(threads):
            if type(thread) is not dict or set(thread) != {'slot', 'threadId', 'jobs', 'activeBatches',
                    'processorSamples', 'unavailable', 'overflow', 'logicalProcessors'}:
                raise ValueError('execution summary thread fields')
            if integer(thread['slot'], 3) != slot:
                raise ValueError('execution summary slot')
            integer(thread['threadId'], 0xffffffff)
            for name in ('jobs', 'activeBatches', 'processorSamples', 'unavailable', 'overflow'):
                integer(thread[name])
            if not (thread['activeBatches'] <= min(thread['jobs'], service.completed)
                    and thread['processorSamples'] + thread['unavailable'] == thread['activeBatches']):
                raise ValueError('execution summary counts')
            processors = thread['logicalProcessors']
            if type(processors) is not list or len(processors) > 64:
                raise ValueError('execution summary processor bound')
            seen = set(); samples = thread['overflow']
            for processor in processors:
                if type(processor) is not dict or set(processor) != {'group', 'number', 'samples'}:
                    raise ValueError('execution summary processor fields')
                key = (integer(processor['group'], 65535), integer(processor['number'], 63))
                count = integer(processor['samples'])
                if key in seen or not count:
                    raise ValueError('execution summary processor identity')
                seen.add(key); samples += count
            if samples != thread['processorSamples']:
                raise ValueError('execution summary sample total')
        metadata = value['process']
        if type(metadata) is not dict or set(metadata) != {'affinityAvailable', 'affinityError',
                'processMask', 'systemMask', 'defaultCpuSetsAvailable', 'defaultCpuSetsError',
                'defaultCpuSetsRequired', 'defaultCpuSetIds'}:
            raise ValueError('execution summary metadata')
        for key in ('affinityAvailable', 'defaultCpuSetsAvailable'):
            if type(metadata[key]) is not bool:
                raise ValueError('execution summary availability')
        for key in ('affinityError', 'defaultCpuSetsError', 'defaultCpuSetsRequired'):
            integer(metadata[key], 0xffffffff)
        for key in ('processMask', 'systemMask'):
            if type(metadata[key]) is not str or not metadata[key].startswith('0x') or len(metadata[key]) > 18:
                raise ValueError('execution summary mask')
            integer(int(metadata[key], 16))
        ids = metadata['defaultCpuSetIds']
        if type(ids) is not list or len(ids) > 256:
            raise ValueError('execution summary CPUsets bound')
        for cpu in ids:
            integer(cpu, 0xffffffff)
        if (metadata['defaultCpuSetsAvailable'] and len(ids) != metadata['defaultCpuSetsRequired']
                or not metadata['defaultCpuSetsAvailable'] and ids):
            raise ValueError('execution summary CPUsets shape')
        return dict(status='available', **value)
    except Exception as exc:
        return dict(status='unavailable', reason='invalid_execution_summary', errorType=type(exc).__name__[:64])


def service_class(base):
    """Keep the existing Service API, including queued replies after finish()."""
    class ManagedService(base):
        def __init__(self, *args, **kwargs):
            self.lifetime_receipt = None
            try:
                super().__init__(*args, **kwargs)
                ready = self.ready_value
                if not isinstance(ready, dict) or ready.get('ready') is not True:
                    raise ValueError('owned worker READY malformed')
                if ready.get('graph_generation') != self.graph_generation:
                    raise ValueError('owned worker READY generation mismatch')
            except BaseException as exc:
                try:
                    self._close_worker('constructor_error', abort=True)
                except BaseException as cleanup:
                    raise RuntimeError(f'{exc}; owned worker cleanup failed: {cleanup}') from exc
                raise

        def _close_worker(self, reason, abort):
            self.closed = True
            process = getattr(self, 'process', None)
            if process is not None:
                if abort and process.poll() is None:
                    process.terminate()
                if process.poll() is None:
                    try:
                        process.wait(timeout=3)
                    except Exception:
                        process.kill()
                        process.wait(timeout=3)
                else:
                    process.wait(timeout=3)
            # A failed finish may leave its writer blocked on Queue.get(). The
            # process has exited, so queued requests cannot still be delivered.
            inputs = getattr(self, 'inputs', None)
            if inputs is not None:
                while True:
                    try:
                        inputs.get_nowait()
                    except queue.Empty:
                        break
                inputs.put_nowait(None)
            threads = [getattr(self, name, None) for name in ('writer', 'reader')]
            for thread in threads:
                if thread is not None and thread is not threading.current_thread():
                    thread.join(timeout=3)
            close_errors = []
            if process is not None:
                for stream in (process.stdin, process.stdout, process.stderr):
                    if stream is not None:
                        try:
                            stream.close()
                        except OSError as exc:
                            # Buffered stdin may report a broken pipe on its
                            # final flush after an already reaped worker.
                            close_errors.append(str(exc))
            alive = [name for name in ('writer', 'reader')
                     if getattr(self, name, None) is not None and getattr(self, name).is_alive()]
            self.lifetime_receipt = dict(reason=reason,
                pid=process.pid if process is not None else None,
                returncode=process.returncode if process is not None else None,
                process_exited=process is None or process.poll() is not None,
                live_threads=alive, pipe_close_errors=close_errors,
                pipes_closed=process is None or all(
                    stream is None or stream.closed for stream in
                    (process.stdin, process.stdout, process.stderr)))
            if alive or not self.lifetime_receipt['process_exited'] or not self.lifetime_receipt['pipes_closed']:
                raise RuntimeError('owned worker exit not confirmed: ' + str(self.lifetime_receipt))
            return self.lifetime_receipt

        def finish(self):
            if self.lifetime_receipt is not None:
                return self.lifetime_receipt
            try:
                super().finish()
            except BaseException as exc:
                try:
                    self._close_worker('finish_error', abort=True)
                except BaseException as cleanup:
                    raise RuntimeError(f'{exc}; owned worker cleanup failed: {cleanup}') from exc
                raise
            return self._close_worker('finished', abort=False)

        def metrics(self):
            value = super().metrics()
            value['executionObservation'] = execution_observation(self)
            return value

    ManagedService.__name__ = 'Managed' + base.__name__
    return ManagedService


wrap_service = service_class
