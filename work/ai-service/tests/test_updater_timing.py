"""Exact V022 windows and generated x86 hooks in owned Unicorn memory only."""
import importlib.util
from pathlib import Path
import struct
import tempfile
import unittest
import sys
import json

import pefile
from capstone import Cs, CS_ARCH_X86, CS_MODE_32
from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, UC_HOOK_CODE
from unicorn.x86_const import *

HERE = Path(__file__).resolve().parents[1]
PATH = HERE/'source/candidates/ai-native-timing-20261028/updater_timing.py'
spec = importlib.util.spec_from_file_location('updater_fixture', PATH)
timing = importlib.util.module_from_spec(spec); spec.loader.exec_module(timing)
BASE, DATA, CODE, OBJECT, STACK = 0x10000000, 0x191000, 0x192000, 0x20000000, 0x30008000
REGS = (UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDX,
        UC_X86_REG_ESI, UC_X86_REG_EDI, UC_X86_REG_EBP, UC_X86_REG_ESP, UC_X86_REG_EFLAGS,
        *range(UC_X86_REG_XMM0, UC_X86_REG_XMM7+1), UC_X86_REG_FPCW,
        UC_X86_REG_FPSW, UC_X86_REG_FPTAG, UC_X86_REG_MXCSR,
        *range(UC_X86_REG_FP0, UC_X86_REG_FP7+1))


class Machine:
    def __init__(self, active=True):
        self.uc = Uc(UC_ARCH_X86, UC_MODE_32)
        self.uc.mem_map(0, 0x1000)
        self.uc.mem_map(BASE, 0x200000)
        self.uc.mem_map(OBJECT, 0x1000)
        self.uc.mem_map(0x30000000, 0x10000)
        self.uc.mem_write(0x24, struct.pack('<I', 444))
        self.uc.mem_write(BASE+DATA+20, struct.pack('<I', int(active)))
        self.code, data, self.windows, _ = timing.build(CODE, DATA, BASE)
        self.uc.mem_write(BASE+CODE, self.code)
        self.uc.mem_write(BASE+DATA+timing.DATA_OFFSET, bytes(data))
        self.stamp, self.aux = 1000, 3
        def stamp(uc, address, size, _):
            if bytes(uc.mem_read(address, 3)) == bytes.fromhex('0f01f9'):
                uc.reg_write(UC_X86_REG_EAX, self.stamp & 0xffffffff)
                uc.reg_write(UC_X86_REG_EDX, self.stamp >> 32)
                uc.reg_write(UC_X86_REG_ECX, self.aux)
                uc.reg_write(UC_X86_REG_EIP, address+3)
        self.uc.hook_add(UC_HOOK_CODE, stamp)

    def prepare(self, function, ending=False, caller=None, queue=2):
        uc=self.uc
        for i, reg in enumerate(REGS[:7]):uc.reg_write(reg, 0x12345600+i)
        uc.reg_write(UC_X86_REG_ECX, OBJECT)
        uc.reg_write(UC_X86_REG_EFLAGS, 0x246)
        for i,reg in enumerate(range(UC_X86_REG_XMM0,UC_X86_REG_XMM7+1)):
            uc.reg_write(reg, 0xabcde123456789+i)
        for i,reg in enumerate(range(UC_X86_REG_FP0,UC_X86_REG_FP7+1)):
            uc.reg_write(reg, (0x8000000000000042+i,0x4000+i))
        uc.reg_write(UC_X86_REG_FPCW, 0x27f)
        uc.reg_write(UC_X86_REG_FPSW, 0x3000)
        uc.reg_write(UC_X86_REG_FPTAG, 0)
        uc.reg_write(UC_X86_REG_MXCSR, 0x3f80)
        uc.mem_write(OBJECT+0x24, struct.pack('<I',queue))
        uc.mem_write(OBJECT+0x34, struct.pack('<II',OBJECT,OBJECT))
        uc.mem_write(STACK, struct.pack('<III', BASE+(caller or 0x12345), 0, 0x40240000))
        if ending:
            uc.reg_write(UC_X86_REG_EBP, STACK-4)
            uc.reg_write(UC_X86_REG_ESP, STACK-(20 if function['name']=='tick' else 64))
        else:uc.reg_write(UC_X86_REG_ESP, STACK)

    def run(self, function, ending=False, instrument=True):
        name=function['name']+('_exit' if ending else '_entry')
        window=next(w for w in self.windows if w['name']==name)
        original=bytes.fromhex(window['original_hex'])
        if instrument:
            self.uc.emu_start(BASE+window['target_rva'], BASE+window['rva']+len(original), count=5000)
        else:
            self.uc.mem_write(BASE+window['rva'], original)
            self.uc.emu_start(BASE+window['rva'], BASE+window['rva']+len(original), count=5000)
        return tuple(self.uc.reg_read(r) for r in REGS)

    def snapshot(self):
        return timing.decode(bytes(self.uc.mem_read(BASE+DATA+timing.DATA_OFFSET,timing.SNAPSHOT_SIZE)))


class NativeHooks(unittest.TestCase):
    def test_exact_v022_windows_all_ret8_exits_and_relocations(self):
        pe=pefile.PE(str(HERE/'releases/published/V022/AIDLL.dll'))
        original_relocs={e.rva for b in pe.DIRECTORY_ENTRY_BASERELOC for e in b.entries if e.type}
        code,data,windows,relocs=timing.build(CODE, DATA, BASE)
        self.assertLess(len(code),4096)
        self.assertLess(timing.DATA_OFFSET+len(data),4096)
        for w in windows:
            original=bytes.fromhex(w['original_hex'])
            self.assertEqual(pe.get_data(w['rva'],len(original)),original)
            self.assertEqual({v for v in original_relocs if w['rva']<=v<w['rva']+len(original)},set(w['original_relocations']))
        for f in timing.FUNCTIONS:
            self.assertEqual(pe.get_data(f['exit']+len(bytes.fromhex(f['exit_bytes'])),3), bytes.fromhex('c20800') if f['name']=='tick' else bytes.fromhex('5dc208'))
            end=f['exit']+len(bytes.fromhex(f['exit_bytes']))+(3 if f['name']=='tick' else 4)
            ins=list(Cs(CS_ARCH_X86,CS_MODE_32).disasm(pe.get_data(f['entry'],end-f['entry']),f['entry']))
            self.assertEqual([(i.mnemonic,i.op_str) for i in ins if i.mnemonic.startswith('ret')],[('ret','8')])
        self.assertEqual(len(relocs),1)
        self.assertEqual(struct.unpack_from('<I',code,relocs[0]-CODE)[0],BASE+0x160e50)

    def test_register_flags_fpu_control_and_sse_preserved_on_all_paths(self):
        for function in timing.FUNCTIONS:
            for ending in (False,True):
                for active in (False,True):
                    for locked in (False,True):
                        with self.subTest(function=function['name'],ending=ending,active=active,locked=locked):
                            a,b=Machine(active),Machine(active)
                            a.prepare(function,ending);b.prepare(function,ending)
                            if locked:a.uc.mem_write(BASE+DATA+timing.DATA_OFFSET+20,struct.pack('<I',1))
                            self.assertEqual(a.run(function,ending),b.run(function,ending,instrument=False))

    def test_budget_sync_other_empty_and_64bit_elapsed(self):
        for function in timing.FUNCTIONS:
            cases=[(0x12345,function['bucket']+(2 if function['name']!='tick' else 0))]
            cases.extend((r,function['bucket']) for r in function['budget'])
            cases.extend((r,function['bucket']+1) for r in function['sync'])
            for caller,bucket in cases:
                for queue in (0,2):
                    with self.subTest(function=function['name'],caller=hex(caller),queue=queue):
                        m=Machine();m.prepare(function,caller=caller,queue=queue);m.run(function)
                        m.stamp+=(1<<32)+19
                        m.prepare(function,True,caller=caller,queue=queue);m.run(function,True)
                        r=m.snapshot()['buckets'][timing.BUCKETS[bucket]]
                        self.assertEqual((r['calls'],r['completed'],r['elapsedTsc'],r['maxElapsedTsc']),(1,1,(1<<32)+19,(1<<32)+19))
                        self.assertEqual((r['emptyCalls'],r['emptyCompleted'],r['emptyElapsedTsc']),(int(queue==0),int(queue==0),((1<<32)+19)*int(queue==0)))
                        self.assertEqual(r['queueSum'],queue*(2 if function['name']=='tick' else 1))

    def test_aux_backwards_full_contexts_reentry_and_disabled(self):
        f=timing.FUNCTIONS[1]
        for reason in ('crossAux','backwards'):
            m=Machine();m.prepare(f);m.run(f)
            if reason=='crossAux':m.aux+=1
            else:m.stamp-=1
            m.prepare(f,True);m.run(f,True)
            r=m.snapshot()['buckets']['local_other']
            self.assertEqual(r[reason],1);self.assertEqual(r['elapsedTsc'],0)
        m=Machine();m.prepare(f);m.run(f);m.prepare(f);m.run(f)
        self.assertEqual(m.snapshot()['replacedContexts'],1)
        # Occupy all contexts with distinct live keys. No unbounded allocation.
        for i in range(timing.CONTEXTS):
            m.uc.mem_write(BASE+DATA+timing.DATA_OFFSET+timing.CONTEXT_OFFSET+i*32,struct.pack('<I',0x70000000+i))
        m.prepare(f);m.run(f)
        self.assertEqual(m.snapshot()['contextDrops'],1)
        m=Machine(False);m.prepare(f);m.run(f);m.prepare(f,True);m.run(f,True)
        self.assertEqual(m.snapshot()['sequence'],0)

    def test_nested_and_two_thread_contexts_remain_separate(self):
        f=timing.FUNCTIONS[1];m=Machine()
        m.prepare(f);m.run(f)
        m.uc.mem_write(0x24,struct.pack('<I',445))
        m.prepare(f);m.run(f)
        m.stamp=1100;m.prepare(f,True);m.run(f,True)
        m.uc.mem_write(0x24,struct.pack('<I',444))
        m.stamp=1300;m.prepare(f,True);m.run(f,True)
        r=m.snapshot()['buckets']['local_other']
        self.assertEqual((r['calls'],r['completed'],r['elapsedTsc'],r['maxElapsedTsc']),(2,2,400,300))

    def test_omitted_entry_never_adopts_old_same_stack_context(self):
        f=timing.FUNCTIONS[1]
        for omission in ('lock_drop','off_on','off_on_then_lock_drop'):
            with self.subTest(omission=omission):
                m=Machine();m.prepare(f);m.run(f)  # abandoned old invocation
                stats=BASE+DATA+timing.DATA_OFFSET
                if omission.startswith('off_on'):
                    m.uc.mem_write(BASE+DATA+20,struct.pack('<I',0))
                    m.prepare(f,True);m.run(f,True)  # omitted old exit
                    m.uc.mem_write(BASE+DATA+20,struct.pack('<I',1))
                if omission!='off_on':
                    m.uc.mem_write(stats+20,struct.pack('<I',1))
                else:
                    # A new invocation begins while OFF, then enables before
                    # its exit: there was no successfully observed new entry.
                    m.uc.mem_write(BASE+DATA+20,struct.pack('<I',0))
                m.stamp=900000;m.prepare(f);m.run(f)
                m.uc.mem_write(stats+20,struct.pack('<I',0))
                m.uc.mem_write(BASE+DATA+20,struct.pack('<I',1))
                m.stamp=900100;m.prepare(f,True);m.run(f,True)
                saved=m.snapshot();r=saved['buckets']['local_other']
                self.assertEqual((r['completed'],r['elapsedTsc'],r['maxElapsedTsc']),(0,0,0))
                self.assertEqual(saved['invalidatedContexts'],1)
                self.assertEqual(saved['orphanExits'],1)
                self.assertFalse(saved['invalidationPending'])
                # A later fully observed call resumes accurately.
                m.prepare(f);m.run(f)
                m.stamp+=17;m.prepare(f,True);m.run(f,True)
                r=m.snapshot()['buckets']['local_other']
                self.assertEqual((r['completed'],r['elapsedTsc']),(1,17))

    def test_concurrent_omission_during_invalidation_remains_pending(self):
        f=timing.FUNCTIONS[1];m=Machine();m.prepare(f);m.run(f)
        stats=BASE+DATA+timing.DATA_OFFSET
        m.uc.mem_write(stats+40,struct.pack('<I',1))
        injected=[]
        def concurrent_omission(uc,address,size,_):
            # Another thread posts an omitted boundary after XCHG claimed the
            # old flag, while the lock owner is clearing its first context.
            if not injected and bytes(uc.mem_read(address,6))==bytes.fromhex('c70000000000'):
                uc.mem_write(stats+40,struct.pack('<I',1));injected.append(address)
        m.uc.hook_add(UC_HOOK_CODE,concurrent_omission)
        m.prepare(f);m.run(f)
        self.assertEqual(len(injected),1)
        self.assertTrue(m.snapshot()['invalidationPending'])
        m.stamp=9000;m.prepare(f,True);m.run(f,True)
        saved=m.snapshot();r=saved['buckets']['local_other']
        self.assertEqual((r['completed'],r['elapsedTsc']),(0,0))
        self.assertEqual(saved['invalidatedContexts'],2)
        self.assertFalse(saved['invalidationPending'])
        # Same-thread recursive call with a deeper native stack.
        m=Machine();m.prepare(f);m.run(f)
        m.prepare(f);m.uc.reg_write(UC_X86_REG_ESP,STACK-256)
        m.uc.mem_write(STACK-256,struct.pack('<I',BASE+0x12345));m.run(f)
        m.stamp=1100;m.prepare(f,True)
        m.uc.reg_write(UC_X86_REG_EBP,STACK-260)
        m.uc.reg_write(UC_X86_REG_ESP,STACK-320);m.run(f,True)
        m.stamp=1300;m.prepare(f,True);m.run(f,True)
        r=m.snapshot()['buckets']['local_other']
        self.assertEqual((r['calls'],r['completed'],r['elapsedTsc'],r['maxElapsedTsc']),(2,2,400,300))

    def test_relocated_generated_code_and_static_pe(self):
        # Full builder runs only against the frozen disk input and writes to an
        # isolated test output. Never replaces product/generated identity files.
        path=HERE/'source/candidates/ai-aidll-bridge-20261024/build_bridge.py'
        spec=importlib.util.spec_from_file_location('updater_bridge_fixture',path)
        builder=importlib.util.module_from_spec(spec);spec.loader.exec_module(builder)
        destination=HERE.parents[1]/'temp/ai-fixed-cost-r17-20261029/implementation'
        destination.mkdir(parents=True,exist_ok=True)
        with tempfile.TemporaryDirectory(prefix='native-',dir=destination) as folder:
            folder=Path(folder)
            builder.main(output=folder,layout_path=folder/'bridge_layout.hpp')
            pe=pefile.PE(str(folder/'AIDLL.dll'))
            delta=0x4000000;pe.relocate_image(BASE+delta)
            mapped=pe.get_memory_mapped_image()
            # Execute a relocated tick entry/exit using its real generated PE.
            uc=Uc(UC_ARCH_X86,UC_MODE_32)
            uc.mem_map(0,4096);uc.mem_map(BASE+delta,0x200000)
            uc.mem_write(BASE+delta,mapped);uc.mem_map(OBJECT,4096);uc.mem_map(0x30000000,0x10000)
            uc.mem_write(0x24,struct.pack('<I',9));uc.mem_write(BASE+delta+DATA+20,struct.pack('<I',1))
            uc.mem_write(OBJECT+0x24,struct.pack('<I',0));uc.mem_write(OBJECT+0x34,struct.pack('<II',OBJECT,OBJECT))
            uc.reg_write(UC_X86_REG_ECX,OBJECT);uc.reg_write(UC_X86_REG_ESP,STACK)
            uc.mem_write(STACK,struct.pack('<I',BASE+delta+0x12345))
            stamps=iter((4000,4200))
            def timestamp(u,address,size,_):
                if bytes(u.mem_read(address,3))==bytes.fromhex('0f01f9'):
                    u.reg_write(UC_X86_REG_EAX,next(stamps));u.reg_write(UC_X86_REG_EDX,0)
                    u.reg_write(UC_X86_REG_ECX,4);u.reg_write(UC_X86_REG_EIP,address+3)
            uc.hook_add(UC_HOOK_CODE,timestamp)
            uc.emu_start(BASE+delta+0x4C5A0,BASE+delta+0x4C5AA,count=5000)
            self.assertEqual(uc.reg_read(UC_X86_REG_ESI),struct.unpack_from('<I',mapped,0x160e50)[0])
            uc.reg_write(UC_X86_REG_ESP,STACK-20)
            uc.emu_start(BASE+delta+0x4C610,BASE+delta+0x4C615,count=5000)
            r=timing.decode(bytes(uc.mem_read(BASE+delta+DATA+256,timing.SNAPSHOT_SIZE)))['buckets']['tick_all']
            self.assertEqual((r['calls'],r['completed'],r['elapsedTsc']),(1,1,200))


class Reader(unittest.TestCase):
    def test_bounded_reader_success_race_and_failure(self):
        data=bytes(timing.initial_data()[:timing.SNAPSHOT_SIZE])
        class Source:
            calls=[]
            def read(self,address,size):
                self.calls.append((address,size))
                return data if size==timing.SNAPSHOT_SIZE else data[16:24]
        s=Source();o=timing.UpdaterTiming(s,BASE,dict(schema='native-updater-aggregate-v1',data_rva=DATA+256,snapshot_size=timing.SNAPSHOT_SIZE))
        first=o.sample()
        self.assertEqual(first['buckets']['tick_all']['calls'],0)
        self.assertEqual(first['moduleBase'],BASE)
        self.assertIn('module-residency',first['scope'])
        self.assertEqual(len(s.calls),2)
        s.read=lambda address,size: data if size==timing.SNAPSHOT_SIZE else struct.pack('<II',2,0)
        raced=o.sample()
        self.assertEqual(raced['unavailable'],'concurrent_update')
        self.assertEqual(raced['moduleBase'],BASE)
        self.assertEqual(raced['last']['moduleBase'],BASE)
        s.read=lambda *_:None
        self.assertIn('unavailable',o.sample())
        self.assertIsNotNone(o.sample()['last'])
        with self.assertRaises(ValueError):timing.decode(data[:-1])

    def test_native_aggregate_survives_low_frequency_lane_and_supervisor_json(self):
        sys.path.insert(0,str(HERE/'source/candidates/ai-session-telemetry-20261024'))
        from session_telemetry import LaneTelemetry,SessionTelemetry
        destination=HERE.parents[1]/'temp/ai-fixed-cost-r17-20261029/implementation'
        destination.mkdir(parents=True,exist_ok=True)
        with tempfile.TemporaryDirectory(prefix='telemetry-',dir=destination) as folder:
            aggregate=timing.decode(bytes(timing.initial_data()[:timing.SNAPSHOT_SIZE]))
            clock=lambda:5.0
            lane=LaneTelemetry(folder,pid=42,creation_ticks=567,nonce='fixture',lane='local',clock=clock)
            calls=[]
            def sample():calls.append(1);return dict(updaterTiming=aggregate)
            self.assertTrue(lane.emit_due(sample).written)
            self.assertFalse(lane.emit_due(sample).written)
            self.assertEqual(len(calls),1)
            self.assertEqual(json.loads((Path(folder)/'local.json').read_text())['updaterTiming'],aggregate)
            supervisor=SessionTelemetry(folder,pid=42,creation_ticks=567,nonce='fixture',clock=clock)
            supervisor.emit_due(force=True)
            saved=json.loads((Path(folder)/'AI_TELEMETRY.json').read_text())
            self.assertEqual(saved['lanes']['local']['updaterTiming'],aggregate)


if __name__=='__main__':unittest.main()
