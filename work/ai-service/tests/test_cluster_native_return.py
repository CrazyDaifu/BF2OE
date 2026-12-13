"""Focused host + actual private x86 owner return; never attaches to BF2."""
import ast
import collections
import copy
import importlib.util
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import time
import types
import unittest

SERVICE=Path(__file__).resolve().parents[1]
CANDIDATES=SERVICE/'source/candidates'
ACTIVE=SERVICE.parents[1]
TEMP=Path(os.environ.get('BF2OE_TEST_TEMP',ACTIVE/'temp/ai-audio-r32-20261101/cluster-return'))
TEMP.mkdir(parents=True,exist_ok=True)
def load(name,path):
    s=importlib.util.spec_from_file_location(name,path);m=importlib.util.module_from_spec(s);s.loader.exec_module(m);return m
mailbox=load('_cnr_mailbox',CANDIDATES/'ai-cluster-cut-host-20261024/mailbox.py')
native=load('_cnr_native_fixture',CANDIDATES/'ai-cluster-cut-20261024/test_native.py')
payload=native.payload

def model():
    xyz=list(struct.unpack('<6I',struct.pack('<6f',0,0,0,10,0,0)))
    r=dict(request_id=1,generation=1,start=0,goal=2,selector=0,max_iterations=0,max_depth=0xffffffff,
        xyz_bits=xyz,input_revision=1,resource=native.RESOURCE,manager=native.MANAGER,owner=13,tid=7,
        ready_sequence=3,start_pointer=native.START,goal_pointer=native.GOAL,graph=native.GRAPH,
        tree=native.TREE,async_held=True,enabled_overlay=[1,0,1])
    a={k:copy.deepcopy(r[k]) for k in ('request_id','generation','start','goal','selector','max_iterations','max_depth','xyz_bits','input_revision')}
    a.update(status='disconnected',nodes=[],cluster_path=[],incoming_portals=[],node_words=[],
        cut_node_count=0,cut_member_count=0,cut_edge_count=0,cut_bitmap_hex='')
    return r,a

class ClusterReturn(unittest.TestCase):
    def test_host_json_and_refusals(self):
        r,a=model();p=mailbox.pack(r,json.loads(json.dumps(a)),None,None,native.BASE,0,9)
        self.assertEqual(len(p),payload.SLOT_STRIDE)
        for key in ('nodes','cluster_path','incoming_portals','node_words'):
            bad=copy.deepcopy(a);bad[key]=[0]
            with self.assertRaises(ValueError):mailbox.pack(r,bad,None,None,native.BASE,0,9)
        for key in ('cut_node_count','cut_member_count','cut_edge_count'):
            bad=copy.deepcopy(a);bad[key]=1
            with self.assertRaises(ValueError):mailbox.pack(r,bad,None,None,native.BASE,0,9)
        for key in ('generation','start','goal','selector','input_revision','max_iterations'):
            bad=copy.deepcopy(a);bad[key]+=1
            with self.assertRaises(ValueError):mailbox.pack(r,bad,None,None,native.BASE,0,9)
        bad=dict(r,retired=True)
        with self.assertRaises(ValueError):mailbox.pack(bad,a,None,None,native.BASE,0,9)

    def test_real_planning_branch_does_not_stop_on_disconnected(self):
        source=CANDIDATES/'ai-joint-cancel-race-20261024/cluster_runtime.py'
        tree=ast.parse(source.read_text(encoding='utf-8-sig'))
        phase=next(n for n in tree.body if isinstance(n,ast.FunctionDef) and n.name=='phase')
        branch=next(n for n in ast.walk(phase) if isinstance(n,ast.If)
            and ast.unparse(n.test)=='maps and abort_reason is None')
        r,a=model();r['reply']=a
        tracker=types.SimpleNamespace(requests={1:r},active={r['resource']:r},reply_ids={1},counts=collections.Counter(),record=lambda *args:None)
        calls=[]
        connection=types.SimpleNamespace(call=lambda *args:calls.append(args),call_many=lambda ops,**kw:[dict(ok=True) for _ in ops])
        ns=dict(maps={(r['graph'],0):{}},abort_reason=None,pending={},nextcookie=1,tracker=tracker,
            mailbox=mailbox,payload=payload,reader=None,base=native.BASE,connection=connection,
            VALIDATION_DEBUG=False,published=[],publish_rejections=[],online=types.SimpleNamespace(published=lambda slot:None),time=time)
        exec(compile(ast.fix_missing_locations(ast.Module(body=[copy.deepcopy(branch)],type_ignores=[])),str(source),'exec'),ns)
        self.assertIsNone(ns['abort_reason']);self.assertEqual(calls,[])
        self.assertEqual(len(ns['pending']),1)
        entry=ns['pending'][0]
        self.assertEqual(entry['native_return_packet'],entry['evidence_packet'])
        self.assertEqual(tracker.counts['unsupported_result'],0)

    def test_compact_receipt_and_telemetry_do_not_count_adoption(self):
        r,a=model();p=mailbox.pack(r,a,None,None,native.BASE,0,9)
        h=bytearray(p[:256])
        for offset,value in ((0,5),(84,0x100),(0xB8,1),(0x80,0xabcdef00),(0xC0,0xabcdef00)):
            struct.pack_into('<I',h,offset,value)
        joint=CANDIDATES/'ai-joint-cancel-race-20261024'
        def extracted(path,name,cls):
            tree=ast.parse(path.read_text(encoding='utf-8-sig'))
            node=next(n for n in tree.body if isinstance(n,cls) and n.name==name)
            ns=dict(Counter=collections.Counter,word=lambda b,o:struct.unpack_from('<I',b,o)[0])
            exec(compile(ast.fix_missing_locations(ast.Module(body=[copy.deepcopy(node)],type_ignores=[])),str(path),'exec'),ns)
            return ns[name]
        verify=extracted(joint/'product_receipts.py','cluster',ast.FunctionDef)
        d=verify(types.SimpleNamespace(header=bytes(h)),dict(native_return_packet=p),mailbox)
        counters=extracted(joint/'runtime_telemetry.py','ClusterCounters',ast.ClassDef)()
        counters.proof(d)
        self.assertEqual(counters.counts['nativeFallbackReturned'],1)
        self.assertEqual(counters.counts['successAdopted'],0);self.assertEqual(counters.counts['terminalAdopted'],0)
        self.assertEqual(dict(counters.rejections),{})
        struct.pack_into('<I',h,84,0x101);counters.proof(verify(types.SimpleNamespace(header=bytes(h)),dict(native_return_packet=p),mailbox))
        self.assertEqual(counters.counts['nativeReturnDuplicates'],1)
        self.assertEqual(counters.counts['nativeFallbackReturned'],1)
        struct.pack_into('<I',h,84,1);counters.proof(verify(types.SimpleNamespace(header=bytes(h)),dict(native_return_packet=p),mailbox))
        self.assertEqual(counters.counts['nativeReturnRejected'],1)
        tampered=bytearray(h);struct.pack_into('<I',tampered,16,99)
        with self.assertRaises(ValueError):verify(types.SimpleNamespace(header=bytes(tampered)),dict(native_return_packet=p),mailbox)

    def test_actual_harvest_branch_and_nonce(self):
        joint=CANDIDATES/'ai-joint-cancel-race-20261024'
        src=joint/'product_receipts.py';tree=ast.parse(src.read_text(encoding='utf-8-sig'))
        functions=[copy.deepcopy(n) for n in tree.body if isinstance(n,ast.FunctionDef) and n.name in ('word','parse','cluster')]
        def receipt(raw,variant,slot,cookie,nonce):
            return types.SimpleNamespace(raw=raw,header=raw[32:288],variant=variant,slot=slot,cookie=cookie,nonce=nonce)
        ns=dict(struct=struct,SIZE=1024,MAGIC=0x31435241,VERSION=1,Receipt=receipt)
        exec(compile(ast.fix_missing_locations(ast.Module(body=functions,type_ignores=[])),str(src),'exec'),ns)
        receipts=types.SimpleNamespace(parse=ns['parse'],cluster=ns['cluster'])
        src=joint/'cluster_runtime.py';tree=ast.parse(src.read_text(encoding='utf-8-sig'))
        phase=next(n for n in tree.body if isinstance(n,ast.FunctionDef) and n.name=='phase')
        branch=next(n for n in ast.walk(phase) if isinstance(n,ast.If) and isinstance(n.test,ast.Name)
            and n.test.id=='ready' and 'call_many' in ast.unparse(n))
        code=compile(ast.fix_missing_locations(ast.Module(body=[copy.deepcopy(branch)],type_ignores=[])),str(src),'exec')
        for compact in (False,True):
            for reason in (0x100,0x101,1):
                r,a=model();p=mailbox.pack(r,a,None,None,native.BASE,0,9);proof=bytearray(p)
                for offset,value in ((0,5),(84,reason),(0xB8,1)):struct.pack_into('<I',proof,offset,value)
                raw=bytearray(1024);struct.pack_into('<6IQ',raw,0,0x31435241,1,1024,payload.VARIANT,0,9,123)
                raw[32:288]=proof[:256]
                if compact:
                    response=dict(ok=True,receipt=bytes(raw))
                    wrong=bytearray(raw);struct.pack_into('<Q',wrong,24,124)
                    with self.assertRaises(ValueError):receipts.parse(bytes(wrong),variant=payload.VARIANT,slot=0,cookie=9,nonce=123)
                else:response=dict(ok=True,proof=bytes(proof))
                entry=dict(rid=1,cookie=9,answer=a,native_return_packet=p,evidence_packet=p)
                calls=[];tracked=[]
                connection=types.SimpleNamespace(view=types.SimpleNamespace(nonce=123),call_many=lambda *args,**kw:[response],call=lambda *args:calls.append(args))
                tracker=types.SimpleNamespace(requests={1:r},counts=collections.Counter(),record=lambda *args:None,
                    refresh=lambda *args:(_ for _ in ()).throw(AssertionError('native return must not redispatch overlay')))
                ns=dict(ready=[(0,entry)],pending={0:entry},connection=connection,tracker=tracker,
                    product_receipts=receipts,payload=payload,mailbox=mailbox,VALIDATION_DEBUG=False,
                    stopping=False,abort_reason=None,reader=types.SimpleNamespace(read=lambda *args:bytes(4)),base=native.BASE,
                    evidence=types.SimpleNamespace(record=lambda *args:tracked.append(args)),online=types.SimpleNamespace(proof=lambda d:None),proofs=[],struct=struct)
                exec(code,ns)
                self.assertEqual(ns['pending'],{})
                if reason in (0x100,0x101):
                    self.assertIsNone(ns['abort_reason']);self.assertIn('native_returned',r);self.assertEqual(calls,[])
                    self.assertIsNone(tracked[0][-1])
                else:self.assertIsNotNone(ns['abort_reason']);self.assertEqual(calls,[(4,)])

    def test_actual_x86_owner(self):
        with tempfile.TemporaryDirectory(dir=TEMP) as temporary:
            out=Path(temporary);image=bytearray(payload.build(native.BASE,native.MODULE))
            struct.pack_into('<3I',image,payload.HOLD_ACTIVE,1,1,native.TREE)
            struct.pack_into('<2I',image,payload.HOLD_ACTIVE+12,native.GRAPH,0)
            struct.pack_into('<I',image,12,1);struct.pack_into('<I',image,0x44,2)
            c=payload.Code(0x9000);payload.generation(c,native.BASE,native.MODULE);c.emit('c3')
            blob=c.finish(native.BASE);image[0x9000:0x9000+len(blob)]=blob
            (out/'payload.bin').write_bytes(image)
            data=native.assets();(out/'data.bin').write_bytes(data[:0x10000]);(out/'full-data.bin').write_bytes(data)
            process=subprocess.Popen([str(native.HERE/'fixture_owner.exe'),str(out/'payload.bin'),str(out/'data.bin')],
                stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,creationflags=subprocess.CREATE_NO_WINDOW)
            reader=None
            def response():
                line=process.stdout.readline()
                if not line:raise RuntimeError('private fixture failed: '+process.stderr.read())
                return json.loads(line)
            def cmd(command):
                process.stdin.write(command+'\n');process.stdin.flush();return response()
            def send(p):
                (out/'packet.bin').write_bytes(p);cmd('PACKET '+str(out/'packet.bin'));result=cmd('ADOPT')
                self.assertEqual(result['gp_errors'],0);self.assertTrue(all(result[k] for k in ('fp_same','fs_same','esp_same')))
                proof=reader.read(native.BASE+payload.SLOTS,payload.SLOT_STRIDE)
                d=(mailbox.verify_return_header(proof[:256],p) if native.word(proof,0)==5
                   else dict(native_returned=False,state=native.word(proof,0)))
                return result,d,proof
            ticket=1
            def ready():
                nonlocal ticket
                cmd('LOAD '+str(out/'full-data.bin'));cmd(f'READY {ticket}');ticket+=2
                r,a=model();gen=struct.unpack('<8I',reader.read(native.BASE+payload.GEN,32))
                self.assertEqual(gen[7],1)
                r.update(resource=gen[0],tid=gen[1],ready_sequence=gen[2],owner=gen[3],start_pointer=gen[4],goal_pointer=gen[5],manager=gen[6])
                return r,a,mailbox.pack(r,a,None,None,native.BASE,0,ticket)
            try:
                meta=response();reader=native.Reader(meta['pid'])
                for mode in range(6):
                    cmd(f'FP {mode}');r,a,p=ready();before=reader.read(native.RESOURCE,0x80)
                    result,d,proof=send(p)
                    self.assertEqual(result['adopted'],0);self.assertTrue(d['native_return_accepted'])
                    self.assertEqual(reader.read(native.RESOURCE,0x80),before)
                    self.assertEqual(struct.unpack('<I',reader.read(native.BASE+payload.GEN+28,4))[0],2)
                    # Same generation duplicate does not rewrite ownership/state.
                    cmd(f'SET {native.RESOURCE} 2');result,d,_=send(p)
                    self.assertTrue(d['native_return_duplicate']);self.assertEqual(result['raw'],2)
                # Production pending emits the same no-hold decision after return.
                r,a,p=ready();_,d,_=send(p)
                retained=reader.read(native.BASE,payload.SIZE)
                c=payload.Code(payload.ADOPT_HELPER);payload.pending(c,native.BASE)
                c.emit('c3');probe=c.finish(native.BASE)
                probe_image=bytearray(retained);probe_image[payload.ADOPT_HELPER:payload.ADOPT_HELPER+len(probe)]=probe
                (out/'probe.bin').write_bytes(probe_image);cmd('IMAGE '+str(out/'probe.bin'))
                self.assertEqual(cmd('ADOPT')['adopted'],0)
                # Restore real production code/state then reject a stale success packet.
                (out/'retained.bin').write_bytes(retained);cmd('IMAGE '+str(out/'retained.bin'))
                cut=dict(a,status='unreachable_cut',cut_node_count=3,cut_member_count=1,cut_edge_count=1,cut_bitmap_hex='01')
                snapshot=dict(entry=dict(graph=native.GRAPH,tree=native.TREE,
                    counts=dict(cluster_polygons=3,clusters=3,portals=4,weights=1),
                    pointers=dict(cluster_polygons=native.DATA+0x8000,clusters=native.CLUSTERS,portals=native.PORTALS,weights=native.WEIGHTS)),
                    raw=dict(clusters=bytes(data[0x1000:0x1030]),portals=bytes(data[0x5000:0x5050]),weights=bytes(data[0x7000:0x7004])))
                stale=mailbox.pack(r,cut,snapshot,reader,native.BASE,0,99)
                (out/'packet.bin').write_bytes(stale);cmd('PACKET '+str(out/'packet.bin'));result=cmd('ADOPT')
                proof=reader.read(native.BASE+payload.SLOTS,256)
                self.assertEqual(struct.unpack_from('<I',proof,84)[0],1);self.assertEqual(result['raw'],1)
                self.assertEqual(struct.unpack_from('<I',proof,0x90)[0],3)
                # The same certificate on a fresh held generation still adopts.
                r,a,_=ready();cut.update({k:copy.deepcopy(a[k]) for k in ('request_id','generation','start','goal','selector','max_iterations','max_depth','xyz_bits','input_revision')})
                valid=mailbox.pack(r,cut,snapshot,reader,native.BASE,0,101)
                (out/'packet.bin').write_bytes(valid);cmd('PACKET '+str(out/'packet.bin'));result=cmd('ADOPT')
                self.assertEqual(result['adopted'],1);self.assertEqual(result['raw'],3)
                # Every failure must leave hold1 and native request bytes unchanged.
                cases=[('owner',20,99),('tid',12,99),('ready',16,99),('manager',24,native.MANAGER+4),
                    ('start_pointer',64,native.START+4),('graph',28,native.GRAPH+4),('selector',40,1),
                    ('xyz',0xD0,0x3f800000),('limits',0xE8,1),('tag',0xF0,0),('version',0xF4,2),('reserved',0xFC,1),
                    ('check_format',0x8C,0),('revision',0x88,0),('checks',0x38,1)]
                for name,offset,value in cases:
                    r,a,p=ready();bad=bytearray(p);struct.pack_into('<I',bad,offset,value)
                    before=reader.read(native.RESOURCE,0x80);result,d,_=send(bytes(bad))
                    self.assertFalse(d['native_returned'],name);self.assertEqual(reader.read(native.RESOURCE,0x80),before,name)
                    self.assertEqual(struct.unpack('<I',reader.read(native.BASE+payload.GEN+28,4))[0],1,name)
                for offset,value in ((0,2),(0x10,1),(8,1),(12,3)):
                    r,a,p=ready();cmd(f'SET {native.RESOURCE+offset} {value}')
                    result,d,_=send(p);self.assertFalse(d['native_returned'])
                r,a,old=ready();ready();result,d,_=send(old);self.assertFalse(d['native_returned'])
                r,a,p=ready();cmd('GENCLEAR');result,d,_=send(p);self.assertFalse(d['native_returned'])
                # Stop prevents a new transfer even if an old worker reply arrives.
                r,a,p=ready();stopped=bytearray(reader.read(native.BASE,payload.SIZE));struct.pack_into('<I',stopped,0x4C,1)
                (out/'stopped.bin').write_bytes(stopped);cmd('IMAGE '+str(out/'stopped.bin'))
                result,d,_=send(p);self.assertFalse(d['native_returned'])
            finally:
                if reader:reader.close()
                if process.poll() is None:
                    process.stdin.write('QUIT\n');process.stdin.flush();process.wait(timeout=5)
                self.assertEqual(process.returncode,0)
                process.stdin.close();process.stdout.close();process.stderr.close()

if __name__=='__main__':unittest.main()
