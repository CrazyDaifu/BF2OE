"""Native projection rejection boundaries over owned buffers; never opens a process."""
import copy
import ctypes as C
import importlib.util
from pathlib import Path
import struct
import unittest

HERE=Path(__file__).resolve().parent
spec=importlib.util.spec_from_file_location('native_projection_existing_models',HERE/'test_cluster_projection_encoding.py')
models=importlib.util.module_from_spec(spec);spec.loader.exec_module(models)
native=models.legacy._native_checks


def seed(*,counts=(3,2,2),pointers=(0x30000,0x31000,0x33000),enabled=b'\1\1\1',
         readsets=((),(),(),()),terminal=0xffffffff,extras=((0x40000,7),)):
    return (b'CLCHECK1'+struct.pack('<13I',*counts,*pointers,len(enabled),terminal,
        *map(len,readsets),len(extras))+b''.join(struct.pack('<'+str(len(row))+'I',*row) for row in readsets)+
        enabled+b''.join(struct.pack('<II',*row) for row in extras))


class NativeClusterProjectionTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        r,a,s=models.found();native.build(r,a,s,[(0x40000,7)])

    def call_seed(self,value,*,size=native.CAPACITY):
        output=C.create_string_buffer(native.CAPACITY);result=(C.c_uint32*2)();error=C.create_string_buffer(256)
        accepted=native._LIB.cluster_checks_v1(value,len(value),bytes(48),48,bytes(40),40,bytes(8),8,
            output,size,result,error,len(error))
        return accepted,error.value.decode('utf-8'),tuple(result)

    def test_seed_identity_truncation_trailing_dimensions_and_output_capacity(self):
        valid=seed();accepted,_,result=self.call_seed(valid)
        self.assertEqual((accepted,result),(1,(1,12)))
        invalid=[valid[:i] for i in (0,7,8,59,60,len(valid)-1)]
        invalid.extend((b'BADMAGIC'+valid[8:],valid+b'x',seed(enabled=b'\1\1'),seed(counts=(0,2,2),enabled=b''),
            seed(counts=(8193,2,2),enabled=bytes(8193)),seed(extras=tuple((0x40000+i*4,7) for i in range(65))),
            seed(enabled=b'\1\2\1')))
        for value in invalid:
            with self.subTest(size=len(value),prefix=value[:8]):
                accepted,error,_=self.call_seed(value);self.assertFalse(accepted);self.assertTrue(error)
        self.assertFalse(self.call_seed(valid,size=native.CAPACITY-1)[0])

    def test_native_indices_terminal_and_address_overflow_rejected(self):
        for lane,upper in enumerate((3,2,2,3)):
            rows=[(),(),(),()];rows[lane]=(upper,)
            self.assertFalse(self.call_seed(seed(readsets=tuple(rows)))[0])
        for value in (seed(terminal=3),seed(terminal=1),seed(extras=((0xffff,1),)),
                      seed(extras=((0x10001,1),)),seed(pointers=(0xfffffffc,0x31000,0x33000),readsets=((0,),(),(),()))):
            self.assertFalse(self.call_seed(value)[0])

    def test_selected_rows_require_entire_stride_including_ignored_tail(self):
        for key,stride in (('clusters',16),('portals',20),('weights',4)):
            for length in (0,stride-2,stride-1):
                r,a,s=models.found();a['read_indices']={k:[] for k in ('clusters','portals','weights','enabled')}
                a['read_indices'][key]=[0];s['raw'][key]=s['raw'][key][:length]
                with self.subTest(key=key,length=length):
                    with self.assertRaises(ValueError):native.build(r,a,s,[(0x40000,7)])

    def test_wrapper_rejects_noninteger_and_outside_read_indices(self):
        for key in ('clusters','portals','weights','enabled'):
            for index in (True,0.0,-1,0xffffffff,'0'):
                r,a,s=models.found();a['read_indices'][key]=[index]
                with self.subTest(key=key,index=index):
                    with self.assertRaises(ValueError):native.build(r,a,s,[(0x40000,7)])
        r,a,s=models.found();del a['read_indices']['enabled']
        with self.assertRaises(ValueError):native.build(r,a,s,[(0x40000,7)])
        r,a,s=models.found();a['read_indices']=None
        with self.assertRaises(ValueError):native.build(r,a,s,[(0x40000,7)])

    def test_duplicate_union_and_exact_projected_conflicts(self):
        r,a,s=models.found();original=native.build(r,a,s,[(0x40000,7)])
        for key in a['read_indices']:a['read_indices'][key]*=2
        self.assertEqual(native.build(r,a,s,[(0x40000,7),(0x40000,7)]),original)
        with self.assertRaisesRegex(ValueError,'conflict'):
            native.build(r,a,s,[(0x40000,7),(0x40000,8)])
        address=s['entry']['pointers']['clusters']+12
        # Owned row requires LOW16==0 and enabled BOOL_BYTE2==1.
        with self.assertRaisesRegex(ValueError,'conflict'):
            native.build(r,a,s,[(address,0)])


if __name__=='__main__':unittest.main()
