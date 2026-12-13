"""1 Hz rate view of the existing aggregate; no engine or worker reads."""
import json
import os
from pathlib import Path

from identity_component import RateConsumer
from telemetry_component import SessionTelemetry as _SessionTelemetry


class SessionTelemetry(_SessionTelemetry):
    def __init__(self,*args,**kwargs):
        super().__init__(*args,**kwargs)
        self.rate_consumer = RateConsumer()
        self.monitor_path = self.path.with_name('AI_MONITOR.json')
        self.monitor_error = None
        self.monitor_writes = 0

    def emit_due(self,*,force=False):
        result = super().emit_due(force=force)
        if not result.written:
            return result
        try:
            snapshot = json.loads(self.path.read_text(encoding='utf-8'))
            rates = self.rate_consumer.accept(snapshot)
            if not rates['accepted']:
                raise ValueError('AI monitor rejected a new local aggregate: '+rates['reason'])
            view = {key:snapshot[key] for key in ('schemaVersion','sourceKind','sessionId',
                'sequence','monotonicNs','emittedUtc','process','state','reason','error','validationMode',
                'snapshotComplete','telemetryHealth','workerThreads','lanes','transport')}
            view.update(receiver=rates,
                expiresMonotonicNs=str(int(snapshot['monotonicNs'])+self.rate_consumer.stale_ns),
                ratesAreFrameRate=False)
            temporary = self.monitor_path.with_suffix('.tmp')
            temporary.write_text(json.dumps(view,ensure_ascii=False,allow_nan=False,
                separators=(',',':'))+'\n',encoding='utf-8')
            os.replace(temporary,self.monitor_path)
            self.monitor_writes += 1
            self.monitor_error = None
        except (OSError,ValueError,TypeError,KeyError) as exc:
            self.monitor_error = f'{type(exc).__name__}: {exc}'
        return result
