"""Lifetime adapter for owned-computation workers only; never native owners."""
import queue
import threading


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

    ManagedService.__name__ = 'Managed' + base.__name__
    return ManagedService


wrap_service = service_class
