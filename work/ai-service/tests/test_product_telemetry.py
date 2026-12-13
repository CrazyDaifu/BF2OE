"""Synthetic local JSON producer/receiver test; no process or native DLL I/O."""
from pathlib import Path
import json
import sys
import tempfile
import unittest

S=Path(__file__).resolve().parents[1];J=S/'source/candidates/ai-joint-cancel-race-20261024'
sys.path.insert(0,str(J))
import telemetry_component
from identity_component import create_session_identity,session_nonce,RateConsumer

class ProductTelemetry(unittest.TestCase):
    def test_schema_mode_identity_rates_and_staleness(self):
        with tempfile.TemporaryDirectory(dir=S/'tests') as directory:
            clock=[100.0];identity=create_session_identity(42,123456789)
            config=dict(pid=42,creation_ticks=123456789,**identity)
            kw=dict(pid=42,creation_ticks=123456789,nonce=session_nonce(config),clock=lambda:clock[0])
            lanes={lane:telemetry_component.LaneTelemetry(directory,lane=lane,source_kind='product-live',**kw) for lane in ('local','cluster')}
            aggregate=telemetry_component.SessionTelemetry(directory,source_kind='product-live',validation_mode='normal-compact',**kw)
            counter=10
            def sample():
                counts={name:counter for name in telemetry_component._module.COUNTERS}
                return dict(counters=counts,transport=dict(publisherCompactReceiptBytes=1024*counter,publisherFullProofBytes=0))
            for writer in lanes.values():self.assertTrue(writer.emit_due(sample,force=True).written)
            self.assertTrue(aggregate.emit_due(force=True).written)
            path=Path(directory)/'AI_TELEMETRY.json';first=json.loads(path.read_text())
            self.assertEqual(first['schemaVersion'],2);self.assertEqual(first['sourceKind'],'product-live')
            self.assertEqual(first['validationMode'],'normal-compact')
            receiver=RateConsumer(clock_ns=lambda:int(clock[0]*1e9))
            rates=receiver.accept(first);self.assertTrue(rates['accepted'])
            self.assertIsNone(rates['ratesPerSecond']['local']['dispatched'])
            clock[0]+=1;counter=15
            for writer in lanes.values():writer.emit_due(sample,force=True)
            aggregate.emit_due(force=True);second=json.loads(path.read_text())
            rates=receiver.accept(second);self.assertTrue(rates['accepted'])
            self.assertEqual(rates['ratesPerSecond']['local']['dispatched'],5)
            self.assertEqual(rates['transportRatesPerSecond']['local']['publisherCompactReceiptBytes'],5120)
            self.assertEqual(rates['transportRatesPerSecond']['local']['publisherFullProofBytes'],0)
            clock[0]+=3
            self.assertFalse(receiver.accept(second)['accepted'])
            old_schema=dict(second,schemaVersion=1)
            self.assertEqual(receiver.accept(old_schema)['reason'],'unsupported_schema')

if __name__=='__main__':unittest.main(verbosity=2)
