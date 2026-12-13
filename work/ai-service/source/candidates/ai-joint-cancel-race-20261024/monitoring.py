"""1 Hz rate view of the existing aggregate; no engine or worker reads."""
import json
import math
import os
from pathlib import Path

from identity_component import RateConsumer
from telemetry_component import SessionTelemetry as _SessionTelemetry

UINT64_MAX = 2**64-1
SAMPLE_LIMIT = 4096
EVIDENCE_LIMIT = 8192
MONITOR_LIMIT = 65536


def _json_uint64(value):
    if isinstance(value,bool) or not isinstance(value,int) or not 0<=value<=UINT64_MAX:
        raise ValueError('AI rate evidence counter outside uint64')
    return str(value) if value>2**53 else value


def _raw_uint64(value):
    if value is None:return None
    if isinstance(value,str) and value.isascii() and value.isdecimal():
        if str(int(value))!=value:raise ValueError('rate witness integer is not canonical')
        value=int(value)
    _json_uint64(value)
    return value


def _encoded(value,limit):
    raw=(json.dumps(value,ensure_ascii=False,allow_nan=False,
        separators=(',',':'))+'\n').encode('utf-8')
    if len(raw)>limit:
        raise ValueError('AI rate evidence/monitor JSON exceeds its bounded size')
    return raw


def _write_atomic(path,value,limit):
    raw=_encoded(value,limit)
    temporary=path.with_name(path.name+'.tmp')
    temporary.write_bytes(raw)
    os.replace(temporary,path)


class SessionTelemetry(_SessionTelemetry):
    def __init__(self,*args,**kwargs):
        super().__init__(*args,**kwargs)
        self.rate_consumer = RateConsumer()
        self.monitor_path = self.path.with_name('AI_MONITOR.json')
        self.monitor_error = None
        self.monitor_writes = 0
        self.rate_evidence_path = self.path.with_name('AI_RATE_EVIDENCE.json')
        self.valid_rate_intervals = 0
        self.last_valid_rate_sample = None
        self.rate_evidence_error = None
        self.rate_evidence_error_count = 0
        self._rate_counter_baseline = None

    @staticmethod
    def _capture_rate_counters(snapshot,rates):
        if not snapshot['snapshotComplete']:return None
        values={}
        for section,rate_section in (('lanes','ratesPerSecond'),('transport','transportRatesPerSecond')):
            for lane in ('local','cluster'):
                source=snapshot['lanes'][lane]['counters'] if section=='lanes' else snapshot['transport'].get(lane,{})
                for metric in rates[rate_section][lane]:
                    values[section,lane,metric]=_raw_uint64(source.get(metric))
        return dict(sessionId=snapshot['sessionId'],process=snapshot['process'],
                    monotonicNs=snapshot['monotonicNs'],values=values)

    def _counter_witness(self,snapshot,rates,current):
        previous=self._rate_counter_baseline
        if (previous is None or previous['sessionId']!=snapshot['sessionId']
                or previous['process']!=snapshot['process']):
            raise ValueError('AI rate evidence missing its matching raw counter baseline')
        elapsed=(int(snapshot['monotonicNs'])-int(previous['monotonicNs']))/1e9
        if elapsed<=0 or elapsed!=rates['intervalSeconds']:
            raise ValueError('AI rate witness interval differs from its receiver')
        lanes={}
        for lane in ('local','cluster'):
            selected=None
            for section,rate_section in (('lanes','ratesPerSecond'),('transport','transportRatesPerSecond')):
                metrics=rates[rate_section][lane]
                priority=('successAdopted','replies','published','dispatched') if section=='lanes' else ()
                ordered=(*priority,*(name for name in metrics if name not in priority))
                for metric in ordered:
                    path=(section,lane,metric)
                    before=previous['values'].get(path)
                    now=current['values'].get(path)
                    if metrics.get(metric) is None or before is None or now is None:continue
                    if now<before or (now-before)/elapsed!=metrics[metric]:
                        raise ValueError('AI rate witness does not reproduce its selected rate')
                    selected=dict(section=section,metric=metric,
                                  previous=_json_uint64(before),current=_json_uint64(now))
                    break
                if selected is not None:break
            lanes[lane]=selected
        if not any(value is not None for value in lanes.values()):
            raise ValueError('AI rate evidence has no independently checkable counter')
        return dict(previousMonotonicNs=previous['monotonicNs'],lanes=lanes)

    def _remember_rate(self,snapshot,rates,current):
        interval=rates['intervalSeconds']
        if interval is None:
            return
        if isinstance(interval,bool) or not isinstance(interval,(int,float)) or not math.isfinite(interval) or interval<=0:
            raise ValueError('AI rate evidence requires a positive finite interval')
        known=False
        for section in ('ratesPerSecond','transportRatesPerSecond'):
            for lane in ('local','cluster'):
                for value in rates[section][lane].values():
                    if value is None:
                        continue
                    if (isinstance(value,bool) or not isinstance(value,(int,float))
                            or not math.isfinite(value) or value<0):
                        raise ValueError('AI rate evidence contains an invalid numeric rate')
                    known=True  # Zero is a real measured rate, not missing data.
        if not known:
            return
        if self.valid_rate_intervals==UINT64_MAX:
            raise ValueError('AI valid-rate interval counter overflow')
        sample={key:snapshot[key] for key in ('schemaVersion','sourceKind','sessionId',
            'process','sequence','monotonicNs','emittedUtc','state')}
        sample.update(intervalSeconds=interval,
            expiresMonotonicNs=str(int(snapshot['monotonicNs'])+self.rate_consumer.stale_ns),
            ratesPerSecond=rates['ratesPerSecond'],
            transportRatesPerSecond=rates['transportRatesPerSecond'],
            counterWitness=self._counter_witness(snapshot,rates,current))
        # Round-trip gives this one retained sample independent ownership.
        sample=json.loads(_encoded(sample,SAMPLE_LIMIT))
        self.valid_rate_intervals+=1
        self.last_valid_rate_sample=sample

    def _rate_evidence(self):
        return dict(validRateIntervals=_json_uint64(self.valid_rate_intervals),
            lastValidSample=self.last_valid_rate_sample,
            errorCount=_json_uint64(self.rate_evidence_error_count),
            error=self.rate_evidence_error)

    def _publish_rate_evidence(self,snapshot,rates,current):
        try:
            self._remember_rate(snapshot,rates,current)
            evidence={key:snapshot[key] for key in ('schemaVersion','sourceKind',
                'sessionId','process','sequence','monotonicNs','emittedUtc','state')}
            evidence.update(self._rate_evidence())
            evidence['error']=None
            _write_atomic(self.rate_evidence_path,evidence,EVIDENCE_LIMIT)
            self.rate_evidence_error=None
        except (OSError,ValueError,TypeError,KeyError,OverflowError) as exc:
            self.rate_evidence_error=f'{type(exc).__name__}: {exc}'[:1024]
            self.rate_evidence_error_count=min(UINT64_MAX,self.rate_evidence_error_count+1)

    def emit_due(self,*,force=False):
        result = super().emit_due(force=force)
        if not result.written:
            return result
        try:
            snapshot = json.loads(self.path.read_text(encoding='utf-8'))
            rates = self.rate_consumer.accept(snapshot)
            if not rates['accepted']:
                raise ValueError('AI monitor rejected a new local aggregate: '+rates['reason'])
            current=self._capture_rate_counters(snapshot,rates)
            self._publish_rate_evidence(snapshot,rates,current)
            # Match the receiver even if an optional file publication fails.
            # Same-tick updates also replace the raw baseline; incomplete
            # snapshots explicitly clear it rather than inventing zeros.
            self._rate_counter_baseline=current
            view = {key:snapshot[key] for key in ('schemaVersion','sourceKind','sessionId',
                'sequence','monotonicNs','emittedUtc','process','state','reason','error','validationMode',
                'snapshotComplete','telemetryHealth','workerThreads','lanes','transport')}
            view.update(receiver=rates,
                expiresMonotonicNs=str(int(snapshot['monotonicNs'])+self.rate_consumer.stale_ns),
                ratesAreFrameRate=False,rateEvidence=self._rate_evidence())
            _write_atomic(self.monitor_path,view,MONITOR_LIMIT)
            self.monitor_writes += 1
            self.monitor_error = self.rate_evidence_error
        except (OSError,ValueError,TypeError,KeyError) as exc:
            self.monitor_error = f'{type(exc).__name__}: {exc}'
        return result
