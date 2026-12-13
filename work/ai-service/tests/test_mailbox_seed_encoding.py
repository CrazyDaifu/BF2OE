"""Frozen real-request seed/production-DLL differential; owned GEN bytes only."""
import argparse
import copy
import ctypes as C
import hashlib
import json
from pathlib import Path
import statistics
import struct
import sys
import time
import types
import unittest

SERVICE=Path(__file__).resolve().parents[1]
CANDIDATES=SERVICE/'source/candidates'
BACKEND=CANDIDATES/'ai-owned-cost-host-20261024/backend.py'
HELPER=CANDIDATES/'ai-worker-prepared-20261024/plan.py'
JOINT=CANDIDATES/'ai-joint-cancel-race-20261024'
FIXTURES=SERVICE/'tests/fixtures/mailbox_seed_19928.json'
DLL=CANDIDATES/'ai-owned-cost-host-20261024/native_mailbox.dll'
REFERENCE_BACKEND=REFERENCE_HELPER=None


def load(name,path,runtime_path=None):
    module=types.ModuleType(name);module.__file__=str(runtime_path or path)
    exec(compile(path.read_text(encoding='utf-8-sig'),str(path),'exec'),module.__dict__)
    return module


def native(module):
    lib=C.CDLL(str(DLL))
    lib.pack_mailbox.argtypes=[C.c_char_p,C.c_size_t,module._READ,C.c_void_p,C.c_size_t,
        C.POINTER(C.c_uint64),C.c_char_p,C.c_size_t]
    lib.pack_mailbox.restype=C.c_int
    return lib


class Reader:
    def __init__(self,sample,table=None,mode=None):
        self.base=sample['allocation'];self.table=bytes.fromhex(sample['generation_hex']) if table is None else bytes(table)
        self.mode=mode;self.trace=[]
    def read(self,address,size):
        self.trace.append((address,size))
        if (address,size)!=(self.base+0xB000,2048):raise AssertionError('unexpected read')
        if self.mode=='raise':raise OSError('injected owned GEN read failure')
        return self.table[:-4] if self.mode=='short' else self.table


class Capture:
    def __init__(self,lib):self.lib=lib;self.seed=None;self.calls=0
    def pack_mailbox(self,seed,*args):
        self.seed=seed;self.calls+=1;return self.lib.pack_mailbox(seed,*args)


class Encoding(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.samples=json.loads(FIXTURES.read_text(encoding='utf-8'))['samples']
        # Use the same path order and configuration function as the local
        # product lane, without entering main or starting a process.
        for path in (JOINT,CANDIDATES/'ai-path-expanded-20261023',CANDIDATES/'ai-local-controller-20261023'):
            sys.path.insert(0,str(path))
        cls.lane=load('seed_selected_lane',JOINT/'lane.py')
        cls.runtime=types.SimpleNamespace()
        cls.selected_publisher=cls.lane.configure_local_publisher(cls.runtime)
        cls.backend=cls.runtime.mailbox._backend
        cls.helper=cls.runtime.mailbox._plan_helper()
        cls.ref_backend=load('seed_reference_backend',REFERENCE_BACKEND,BACKEND) if REFERENCE_BACKEND else cls.backend
        cls.ref_helper=load('seed_reference_helper',REFERENCE_HELPER,HELPER) if REFERENCE_HELPER else types.SimpleNamespace(validation_spans=cls.helper.validation_spans)
        cls.dll=native(cls.backend);cls.ref_dll=native(cls.ref_backend)

    def test_actual_lane_selection_and_mailbox_binary_dispatch(self):
        selected=self.lane.runtime_components.path('local','plan').resolve()
        self.assertEqual(Path(self.helper.__file__).resolve(),selected)
        self.assertIs(self.runtime.plan_module,self.helper)
        self.assertIs(self.selected_publisher.plan_module,self.helper)
        self.assertIs(self.runtime.mailbox._plan_helper(),self.helper)
        self.assertEqual(Path(self.helper.build_plan.__code__.co_filename).resolve(),selected)
        self.assertEqual(Path(self.helper.validation_span_seed.__code__.co_filename).resolve(),HELPER.resolve())
        legacy=types.SimpleNamespace(validation_spans=self.helper.validation_spans)
        self.backend._LIB=self.dll
        for sample in self.samples:
            readers=[Reader(sample),Reader(sample)];packets=[]
            before=self.backend._METRICS['binary_span_seed_calls']
            for helper,reader in zip((legacy,self.helper),readers):
                self.runtime.mailbox._PLAN_HELPER=helper
                try:packets.append(self.runtime.mailbox.pack_plan(sample['plan'],sample['request'],reader,sample['allocation'],sample['slot']))
                finally:self.runtime.mailbox._PLAN_HELPER=self.helper
            self.assertEqual(self.backend._METRICS['binary_span_seed_calls']-before,1)
            self.assertEqual(packets[0],packets[1])
            self.assertEqual(readers[0].trace,readers[1].trace)
            self.assertEqual(readers[1].trace,[(sample['allocation']+0xB000,2048)])

    def compare(self,sample,table=None,mode=None,error=None):
        outcomes=[]
        for backend,helper,dll in ((self.ref_backend,self.ref_helper,self.ref_dll),(self.backend,self.helper,self.dll)):
            reader=Reader(sample,table,mode);capture=Capture(dll);backend._LIB=capture
            try:
                packet=backend.pack_plan(sample['plan'],sample['request'],reader,
                    sample['allocation'],sample['slot'],helper=helper)
                result=('ok',packet)
            except (ValueError,OSError,RuntimeError,struct.error) as exc:
                result=(type(exc).__name__,str(exc))
            outcomes.append((result,capture.seed,reader.trace,capture.calls))
        self.assertEqual(outcomes[0],outcomes[1])
        if error:self.assertIn(error,outcomes[0][0][1]);self.assertNotEqual(outcomes[0][0][0],'ok')
        else:self.assertEqual(outcomes[0][0][0],'ok')
        return outcomes[1]

    def test_five_real_requests_seed_packet_and_fresh_gen(self):
        for sample in self.samples:
            with self.subTest(request=sample['source_request_id'],nodes=sample['plan']['node_count']):
                result,seed,trace,calls=self.compare(sample)
                self.assertEqual(seed,bytes.fromhex(sample['expected_seed_hex']))
                self.assertEqual(hashlib.sha256(result[1]).hexdigest(),sample['expected_packet_sha256'])
                self.assertEqual(trace,[(sample['allocation']+0xB000,2048)])
                self.assertEqual(calls,1)

    def test_exact_duplicate_context_and_canonical_hex(self):
        sample=copy.deepcopy(self.samples[2]);context=copy.deepcopy(sample['plan']['path_contexts'][0])
        for key in ('row_hex','vertex_index_bytes_hex','neighbor_bytes_hex'):context[key]=context[key].upper()
        for corner in context['corners']:corner['row_hex']=corner['row_hex'].upper()
        sample['plan']['path_contexts'].extend([context,copy.deepcopy(context)])
        result,seed,_,_=self.compare(sample)
        self.assertEqual(seed,bytes.fromhex(self.samples[2]['expected_seed_hex']))

    def test_conflicting_same_address_remains_native_rejection(self):
        sample=copy.deepcopy(self.samples[0]);context=copy.deepcopy(sample['plan']['path_contexts'][0])
        raw=bytearray.fromhex(context['row_hex']);raw[0]^=1;context['row_hex']=raw.hex()
        sample['plan']['path_contexts'].append(context)
        _,_,trace,_=self.compare(sample,error='conflicting validation words')
        self.assertEqual(trace,[(sample['allocation']+0xB000,2048)])

    def test_unaligned_and_outside_pe32_spans(self):
        for field,value,error in (('neighbors',1,'validation'),('vertices',0x100000000,'requires')):
            with self.subTest(field=field):
                sample=copy.deepcopy(self.samples[0])
                sample['plan']['map_descriptor']['pointers'][field]+=value
                self.compare(sample,error=error)
        sample=copy.deepcopy(self.samples[0]);sample['plan']['map_descriptor']['tree']=0xFFFFFFFC
        self.compare(sample,error='validation address exceeds PE32 span')

    def test_word_and_byte_capacity_refusals(self):
        for count,error in ((1500,'path validation word capacity'),(850,'path validation byte capacity')):
            with self.subTest(count=count):
                sample=copy.deepcopy(self.samples[0]);context=sample['plan']['path_contexts'][0]
                context['corners'].extend(dict(vertex=1000000+i*256,row_hex='00'*12) for i in range(count))
                self.compare(sample,error=error)

    def test_fresh_generation_changes_after_warm_encoding(self):
        sample=self.samples[0];self.compare(sample)
        for offset in (4,8,12,24):
            with self.subTest(offset=offset):
                table=bytearray.fromhex(sample['generation_hex'])
                struct.pack_into('<I',table,offset,struct.unpack_from('<I',table,offset)[0]^4)
                _,_,trace,_=self.compare(sample,table,error='generation changed before publication')
                self.assertEqual(trace,[(sample['allocation']+0xB000,2048)])

    def test_duplicate_or_missing_generation(self):
        sample=self.samples[0];base=bytes.fromhex(sample['generation_hex'])
        duplicate=bytearray(base);duplicate[32:64]=duplicate[:32]
        for table in (duplicate,bytes(2048)):
            self.compare(sample,table,error='request generation slot unavailable')

    def test_callback_exception_and_short_read_are_preserved(self):
        for mode,error in (('raise','injected owned GEN read failure'),('short','short mailbox input read')):
            self.compare(self.samples[0],mode=mode,error=error)

    def test_node_and_configuration_refusals(self):
        sample=copy.deepcopy(self.samples[0]);sample['plan']['node_count']=202
        self.compare(sample,error='adoption node count')
        sample=copy.deepcopy(self.samples[0]);sample['plan']['request_echo']['alternate_goals']=[2,1]
        sample['plan']['request_echo']['config2c']=0x10000
        self.compare(sample,error='invalid owned configuration keys')


def benchmark(iterations):
    samples=Encoding.samples
    rounds={'reference':[],'binary':[]}
    for index in range(5):
        order=('reference','binary') if index%2==0 else ('binary','reference')
        for name in order:
            backend,helper,dll=(Encoding.ref_backend,Encoding.ref_helper,Encoding.ref_dll) if name=='reference' else (Encoding.backend,Encoding.helper,Encoding.dll)
            backend._LIB=dll
            # A real production packer call per iteration, with owned GEN data.
            readers=[Reader(s) for s in samples]
            for i in range(32):
                s=samples[i%len(samples)];backend.pack_plan(s['plan'],s['request'],readers[i%len(samples)],s['allocation'],s['slot'],helper=helper)
            cpu=time.process_time_ns();wall=time.perf_counter_ns()
            for i in range(iterations):
                s=samples[i%len(samples)];backend.pack_plan(s['plan'],s['request'],readers[i%len(samples)],s['allocation'],s['slot'],helper=helper)
            rounds[name].append(dict(cpu_ns=time.process_time_ns()-cpu,wall_ns=time.perf_counter_ns()-wall))
    old=statistics.median(r['cpu_ns'] for r in rounds['reference']);new=statistics.median(r['cpu_ns'] for r in rounds['binary'])
    ratios=[n['cpu_ns']/o['cpu_ns'] for o,n in zip(rounds['reference'],rounds['binary'])]
    paired=statistics.median(ratios)
    return dict(scope='Owned-memory host pack_plan CPU benchmark with real native_mailbox.dll; no gameplay/FPS result.',
        calls_per_round=iterations,rounds=rounds,reference_cpu_median_ns=old,binary_cpu_median_ns=new,
        independent_median_ratio=new/old,paired_round_cpu_ratios=ratios,
        binary_over_reference_cpu=paired,cpu_reduction_fraction=1-paired,
        total_cpu_ratio=sum(r['cpu_ns'] for r in rounds['binary'])/sum(r['cpu_ns'] for r in rounds['reference']))


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--fixtures',type=Path,default=FIXTURES)
    parser.add_argument('--dll',type=Path,default=DLL)
    parser.add_argument('--reference-backend',type=Path)
    parser.add_argument('--reference-helper',type=Path)
    parser.add_argument('--benchmark',type=int,default=0,metavar='CALLS_PER_ROUND')
    parser.add_argument('--result-json',type=Path)
    args,test_args=parser.parse_known_args()
    FIXTURES=args.fixtures.resolve();DLL=args.dll.resolve()
    REFERENCE_BACKEND=args.reference_backend;REFERENCE_HELPER=args.reference_helper
    if bool(REFERENCE_BACKEND)!=bool(REFERENCE_HELPER):parser.error('both reference paths are required together')
    if args.benchmark and args.benchmark<1000:parser.error('benchmark requires at least 1000 calls per round')
    program=unittest.main(argv=[sys.argv[0],*test_args],verbosity=2,exit=False)
    result=dict(passed=program.result.wasSuccessful(),test_methods=program.result.testsRun,
        fixtures=str(FIXTURES),fixture_sha256=hashlib.sha256(FIXTURES.read_bytes()).hexdigest(),
        native_mailbox=str(DLL),native_mailbox_sha256=hashlib.sha256(DLL.read_bytes()).hexdigest(),
        reference_backend=str(REFERENCE_BACKEND) if REFERENCE_BACKEND else 'retained legacy helper projection')
    result['reference_helper']=str(REFERENCE_HELPER) if REFERENCE_HELPER else 'actual-selected legacy dictionary projection'
    if result['passed']:
        result['selected_plan']=str(Encoding.helper.__file__)
        result['selected_span_provider']=str(Encoding.helper.validation_span_seed.__code__.co_filename)
    if result['passed'] and args.benchmark:result['benchmark']=benchmark(args.benchmark)
    if args.result_json:
        args.result_json.parent.mkdir(parents=True,exist_ok=True)
        args.result_json.write_text(json.dumps(result,indent=2),encoding='utf-8')
    print(json.dumps(result,indent=2))
    sys.exit(0 if result['passed'] else 1)
