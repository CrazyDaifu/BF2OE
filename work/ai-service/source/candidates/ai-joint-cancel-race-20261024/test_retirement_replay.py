"""Replay saved game mailbox bytes through the current Publisher, without a process.

The proof bytes for request 2101 are real. The negative cases below deliberately
mutate a copy; they are policy counterexamples, not additional native evidence.
"""
import copy
import hashlib
import json
from pathlib import Path
import struct
import tempfile
import unittest

import bridge_support
import publisher
import runtime_components

HERE=Path(__file__).resolve().parent
ROOT=HERE.parents[2]
SOURCE=ROOT/'temp/runs/ai-joint-local-pending-20261024/1792817278216677400/round-1/local'
RID=2101
RECORD=struct.Struct('<IIQ')
SIZE=0x10000
PLAN=bridge_support.load('_retirement_replay_plan',runtime_components.path('local','plan'))
MAILBOX=bridge_support.load('_retirement_replay_mailbox',runtime_components.path('local','mailbox'))
MAILBOX.REASONS.update(runtime_components.MAILBOX_REASONS)
CONTROLLER=bridge_support.load('_retirement_replay_tracker',runtime_components.path('local','controller'))


def read(name):return json.loads((SOURCE/name).read_text(encoding='utf-8'))


def save(path,value):Path(path).write_text(json.dumps(value,indent=2),encoding='utf-8')


def journal(name):
    raw=(SOURCE/name).read_bytes();stride=RECORD.size+SIZE
    if len(raw)%stride:raise ValueError('incomplete actual mailbox journal')
    result={}
    for offset in range(0,len(raw),stride):
        slot,cookie,rid=RECORD.unpack_from(raw,offset)
        data=raw[offset+RECORD.size:offset+stride]
        if not 0<=slot<8 or not cookie or rid in result:raise ValueError('invalid actual journal identity')
        if struct.unpack_from('<I',data,4)[0]!=cookie:raise ValueError('actual journal cookie mismatch')
        result[rid]=dict(slot=slot,cookie=cookie,request_id=rid,data=data)
    return result


class OwnedReader:
    """Only journal-backed slot headers and an explicitly running STOP=0 flag."""
    def __init__(self,base):self.base=base;self.slots={};self.reads=[]
    def read(self,address,size):
        self.reads.append((address,size))
        if (address,size)==(self.base+0x4c,4):return bytes(4)
        relative=address-self.base-0x410000
        if size==8 and 0<=relative<8*SIZE and relative%SIZE==0:
            return struct.pack('<2I',*self.slots[relative//SIZE])
        raise AssertionError(('unexpected read; replay has no process',address,size))


class OwnedHarvest:
    def __init__(self,reader):self.reader=reader;self.proofs={};self.calls=[]
    def call_many(self,ops,raise_on_error=False):
        self.calls.append(copy.deepcopy(ops));result=[]
        for op in ops:
            if op['op']!=2:raise AssertionError('offline replay may only harvest')
            key=(op['slot'],op['cookie']);data=self.proofs.pop(key)
            result.append(dict(ok=True,proof=data));self.reader.slots[op['slot']]=(0,0)
        return result


def active_copy(request):
    result=copy.deepcopy(request)
    # Reproduce the actual race: final proof is visible before this host has
    # processed its corresponding cancellation/clear ring events.
    for key in ('retired','canceled','pending_host_failure','publication_outcome'):
        result.pop(key,None)
    return result


class RetirementReplayTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.packets=journal('PACKETS.bin');cls.proofs=journal('PROOFS.bin')
        cls.requests={r['request_id']:r for r in read('STREAM_REQUESTS.json')}
        cls.events=read('STREAM_EVENTS.json')
        cls.publications={r['request_id']:r for r in read('PUBLISHER.json')['publications']}
        cls.allocation=read('capture/ALLOCATED.json')
        cls.geometries={}
        for i,entry in enumerate(read('before/SNAPSHOT.json')['maps']):
            cls.geometries[entry['tree'],entry['cost_object']]=PLAN.load_geometry(SOURCE/'before',i)
        cls.metrics={}

    def setUp(self):
        self.temp=tempfile.TemporaryDirectory();self.addCleanup(self.temp.cleanup)
        self.outputs=[];self.addCleanup(self.close_outputs)

    def close_outputs(self):
        for p in self.outputs:
            for file in (p.packet_file,p.proof_file):
                if not file.closed:file.close()

    def make(self):
        out=Path(self.temp.name)/str(len(self.outputs));out.mkdir()
        reader=OwnedReader(self.allocation['allocation_base'])
        p=publisher.Publisher(reader,self.allocation,self.geometries,out,None,save,MAILBOX)
        p.connection=OwnedHarvest(reader);self.outputs.append(p)
        tracker=CONTROLLER.Tracker({},self.allocation['module_base'],reader).bind(self.allocation)
        p._tracker=tracker
        return p,tracker,reader

    def stage(self,p,tracker,reader,rid,proof=None):
        packet=self.packets[rid];proof=self.proofs[rid]['data'] if proof is None else proof
        r=active_copy(self.requests[rid]);slot=packet['slot'];cookie=packet['cookie']
        terminal=publisher.terminal_mailbox.is_terminal(packet['data'])
        if terminal:
            plan=dict(node_count=0,request_echo=dict(owner=r['input_event']['w1']));snapshot=None
        else:
            nodes_base=MAILBOX.slot_address(self.allocation['allocation_base'],slot)+MAILBOX.NODES
            plan=PLAN.build_plan(r,r['reply'],self.geometries[r['tree'],r['cost_object']],nodes_base,r['map_generation'])
            snapshot=MAILBOX.prepare(plan,r,packet['data'])
        entry=dict(slot=slot,cookie=cookie,request_id=rid,resource=r['resource'],request=r,
            kind='negative_goal' if terminal else 'found',answer=r['reply'],plan=plan,
            snapshot=snapshot,material_overrides=r['material_overrides'])
        self.assertNotIn(slot,p.slots)
        p.slots[slot]=entry;reader.slots[slot]=struct.unpack_from('<2I',proof)
        p.connection.proofs[slot,cookie]=proof
        tracker.requests[rid]=r;tracker.active[r['resource']]=r
        p.flow.mark(r,'published_awaiting_proof',slot=slot,cookie=cookie,kind=entry['kind'])
        return r

    def test_actual_identity_terminal_certificate_and_matched_cancel_chain(self):
        self.assertEqual(len(self.packets),126);self.assertEqual(set(self.packets),set(self.proofs))
        self.assertEqual(set(self.packets),set(self.publications))
        packet,proof=self.packets[RID],self.proofs[RID]
        self.assertEqual((packet['slot'],packet['cookie']),(2,RID))
        self.assertEqual((packet['slot'],packet['cookie']),(proof['slot'],proof['cookie']))
        r=self.requests[RID]
        decoded=publisher.terminal_mailbox.verify_terminal(proof['data'],r['reply'])
        self.assertEqual([decoded[k] for k in ('state','reject_reason','adoption_attempts',
            'adopt_committed','skip_count','consume_post_count','release_count','proof_error')],[5,10,0,0,0,0,0,0])
        self.assertEqual(packet['data'][4:0x80],proof['data'][4:0x80])
        self.assertEqual(packet['data'][0xc4:0xcc],proof['data'][0xc4:0xcc])
        self.assertEqual(r['ready_event']['sequence'],2103)
        # No advance/consumer for this generation intervenes between ready and
        # the matched release. raw1, iteration0 and result0 are actual rows.
        chain=[e for e in self.events if 2103<e['sequence']<=2111]
        self.assertEqual([(e['sequence'],e['kind']) for e in chain],[(2105,8),(2107,8),(2109,6),(2111,7)])
        release,clear=chain[-2:]
        self.assertEqual([release[k] for k in ('w0','w1','w2','w3','w4','w7','w10')],
            [r['resource'],1,0,33,0,r['input_event']['w2'],33])
        self.assertEqual(release['w11'],self.allocation['module_base']+0xb2f02)
        self.assertEqual([clear[k] for k in ('w0','w1','w2','w4','w7','w10')],
            [r['resource'],1,0,0,r['input_event']['w2'],33])
        self.metrics['actual_request2101']=dict(kind=r['reply']['status'],slot=2,cookie=RID,
            readySequence=2103,releaseSequence=2109,clearSequence=2111,raw=1,iteration=0,
            result=0,reason=10,attempts=0,commit=0,skips=0,releaseReturnRva='0xB2F02')

    def test_all_126_actual_proofs_harvest_before_retirement_log_without_stop(self):
        p,tracker,reader=self.make()
        for rid in self.proofs:
            r=self.stage(p,tracker,reader,rid)
            self.assertIs(tracker.active[r['resource']],r)
            self.assertNotIn('retired',r);self.assertNotIn('canceled',r)
            p.harvest()
            self.assertIsNone(p.pending_abort);self.assertFalse(p.stopping)
            self.assertNotIn('pending_host_failure',r)
            if rid==RID:
                record=p.proofs[-1]
                self.assertTrue(record['native_retired_unused'])
                self.assertFalse(record['stopping']);self.assertFalse(record['adopted'])
                self.assertEqual(p.flow.rows[RID]['state'],'native_retired_unused')
                # The proof classification itself must not invent ring rows.
                self.assertIs(tracker.active[r['resource']],r)
                self.assertNotIn('retired',r);self.assertNotIn('canceled',r)
                events=[e for e in self.events if e['sequence'] in (2107,2109,2111)]
                tracker.process(events,lambda *args:self.fail('cancel should not submit'),lambda:0)
                self.assertEqual(r['canceled']['sequence'],2109)
                self.assertEqual(r['retired']['sequence'],2111)
                self.assertNotIn(r['resource'],tracker.active)
        self.assertEqual(len(p.proofs),126);self.assertFalse(p.slots)
        self.assertEqual(p.counters['adopted'],116);self.assertEqual(p.counters['terminal_adopted'],9)
        self.assertEqual(p.counters['native_retired_unused'],1)
        self.assertEqual(p.rejections['retired_unused'],1)
        self.assertEqual(p.proof_file.tell(),126*(SIZE+RECORD.size))
        p.done=True
        ledger=p.finalize(tracker)
        self.assertTrue(ledger['finalized']);self.assertEqual(ledger['requests'],126)
        self.assertEqual(ledger['unclosed'],0)
        self.assertEqual(ledger['counts'],dict(adopted_success=116,adopted_terminal=9,native_retired_unused=1))
        self.metrics['actual126Replay']=dict(proofs=126,success=116,terminal=9,nativeRetiredUnused=1,
            unclosed=0,pendingAbort=None,stopFlag=0,engineReads=0,
            sourcePackets=126,sourceProofs=126,sourceEvents=len(self.events),ledger=ledger['counts'])

    def test_mutated_real_terminal_proof_faults_and_attempts_are_not_exempt(self):
        cases=(('wordcheck',0x9c,5),('release_identity',0x9c,9),('attempted',0xa0,1),
            ('release_count',0xdc,1),('proof_error',0xec,1))
        for name,offset,value in cases:
            with self.subTest(name=name):
                data=bytearray(self.proofs[RID]['data']);struct.pack_into('<I',data,offset,value)
                p,tracker,reader=self.make();r=self.stage(p,tracker,reader,RID,bytes(data));p.harvest()
                self.assertIn('native adoption rejected',p.pending_abort)
                self.assertTrue(p.stopping);self.assertEqual(p.flow.rows[RID]['state'],'owner_rejected')
                self.assertFalse(p.proofs[-1].get('native_retired_unused',False))
                self.assertEqual(p.counters['native_retired_unused'],0)
                self.assertIn('pending_host_failure',r)
        self.metrics['mutatedCounterexamples']=dict(cases=[c[0] for c in cases],allStop=True,
            source='copies of real request2101 proof with one specified DWORD changed; synthetic policy tests')

    def test_mutated_skip_or_commit_fails_full_terminal_verifier(self):
        for name,offset in (('skip',0xa4),('commit',0xcc),('consumer',0x80)):
            with self.subTest(name=name):
                data=bytearray(self.proofs[RID]['data']);struct.pack_into('<I',data,offset,1)
                p,tracker,reader=self.make();self.stage(p,tracker,reader,RID,bytes(data))
                with self.assertRaises(AssertionError):p.harvest()
                self.assertEqual(p.flow.rows[RID]['state'],'proof_invalid')
                self.assertEqual(p.counters['native_retired_unused'],0)
        self.metrics['fullVerifierCounterexamples']=['skip','commit','consumer']


if __name__=='__main__':
    suite=unittest.defaultTestLoader.loadTestsFromTestCase(RetirementReplayTests)
    result=unittest.TextTestRunner(verbosity=2).run(suite)
    marker=dict(passed=result.wasSuccessful(),testsRun=result.testsRun,failures=len(result.failures),
        errors=len(result.errors),source=str(SOURCE),requestId=RID,
        evidenceLevel='offline replay of unchanged actual game journals; mutated cases are synthetic',
        validation=RetirementReplayTests.metrics,
        identity={name:hashlib.sha256((HERE/name).read_bytes()).hexdigest()
            for name in ('publisher.py','flow_ledger.py','test_retirement_replay.py')},
        scope='Actual terminal verifier, success readset/cost verifier and Publisher.harvest/finalize. '
            'Journal-backed reader only, no BF2 attach, target access, native execution or new game acceptance.')
    (HERE/'RETIREMENT_REPLAY_VALIDATION.json').write_text(json.dumps(marker,indent=2),encoding='utf-8')
    if not marker['passed']:raise SystemExit(1)
