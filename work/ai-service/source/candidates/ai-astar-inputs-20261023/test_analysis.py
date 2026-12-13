import json,struct,tempfile,unittest
from pathlib import Path
import observe,payload

BASE=0x20000000


def run(items,invalid=0,start_sequence=1):
    with tempfile.TemporaryDirectory() as name:
        p=Path(name);h=bytearray(256);h[:8]=b'BF2HSP01'
        struct.pack_into('<II',h,32,20,invalid);(p/'header.bin').write_bytes(h)
        (p/'CLOCK.json').write_text(json.dumps(dict(estimated_tsc_hz=1000000)))
        (p/'EXPECTATION.json').write_text(json.dumps(dict(identity=dict(aidll_base=BASE))))
        raw=bytearray()
        for i,(k,w) in enumerate(items):
            e=[0]*32
            for off in (0,16):
                e[off]=start_sequence+i*2+off//16;e[off+1]=k;e[off+2]=1000+i*1000
                e[off+4]=77;e[off+7]=payload.SITES[k]['rva']
            e[22]=1;e[8:16]=w[:8];e[24:32]=w[8:]
            raw.extend(struct.pack('<32I',*e))
        (p/'events.bin').write_bytes(raw)
        return observe.analyze(p)


def words(**changes):
    w=[0]*16;w[0]=0x100000
    for k,v in changes.items():w[int(k[1:])]=v
    return w


class Contracts(unittest.TestCase):
    def test_inputs_ready_and_runway(self):
        r=run([(1,words(w1=46,w2=0x120000,w3=0x130000,w4=1,w5=2,w12=0x140000)),
               (2,words(w1=0x130000,w2=5,w5=1,w6=2,w13=0x140000)),
               (3,words(w1=1,w2=20,w12=0x150000)),
               (4,words(w1=2,w2=40,w12=0x150000))])
        self.assertEqual(r['errors'],{})
        self.assertEqual((r['request_inputs'],r['ready_requests'],r['complete_advance_pairs']),(1,1,1))
        self.assertEqual(r['ready_to_first_advance_us_including_observer']['median'],1000)

    def test_same_polygon_no_ready(self):
        r=run([(1,words(w4=5,w5=5))]);self.assertEqual(r['same_polygon_inputs'],1)
        self.assertEqual(r['ready_requests'],0)

    def test_cancel_release_bridge(self):
        nav=0x180000
        r=run([(8,words(w0=nav,w1=1)),
               (6,words(w3=46,w9=nav+0x4c,w10=46,w11=BASE+0xb2f02,w12=0x150000)),
               (7,words(w9=nav+0x4c,w10=46,w11=BASE+0xb2f02,w12=0x150000-8))])
        self.assertEqual(r['cancel_entry_to_clear_pairs'],1)
        self.assertEqual(r['release_routes'],dict(navigation_cancel=1))
        self.assertEqual(r['errors'],{})

    def test_cancel_without_local_slot(self):
        r=run([(8,words(w1=0xffffffff))]);self.assertEqual(r['cancel_entries_with_local_slot'],0)

    def test_invalid_snapshot_exposed(self):
        r=run([],invalid=1);self.assertEqual(r['errors']['invalid_extra_snapshot'],1)

    def test_capture_tail(self):
        r=run([(3,words(w12=0x160000))]);self.assertEqual(r['pending_at_end'],1)

    def test_wrapped_ring_sequence(self):
        r=run([(3,words(w1=1,w2=4,w12=0x160000)),
               (4,words(w1=2,w2=8,w12=0x160000))],start_sequence=65539)
        self.assertEqual(r['complete_advance_pairs'],1)
        self.assertEqual(r['errors'],{})


if __name__=='__main__':unittest.main()
