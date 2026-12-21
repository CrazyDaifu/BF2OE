"""Offline byte-level validation of the four transactional BF2 patch seams."""
from pathlib import Path
import importlib.util
import struct
import pefile

root=Path(__file__).resolve().parents[3]
source=root/'work/native/collision_batch_metrics_patch.py'
spec=importlib.util.spec_from_file_location('collision_batch_metrics_patch',source)
patch=importlib.util.module_from_spec(spec)
spec.loader.exec_module(patch)
image=root/'work/artifacts/bf2-native-v440/baseline.exe'
original=image.read_bytes()
pe=pefile.PE(data=original)
assert len(patch.SITES)==4
assert patch.SITES[3]==(0x30c3ae,bytes.fromhex('e87d21fdff'),'OrderedBotRoot')
assert 0x30c3ae+5+struct.unpack_from('<i',patch.SITES[3][1],1)[0]==0x2de530
assert patch.SITES[2]==(0x30c402,bytes.fromhex('8b4f0485c9'),'CollisionCandidateMetricsExitHook')
for base in (0x400000,0x10000000,0x14000000):
    class Layout:
        OPTIONAL_HEADER=type('Optional',(),dict(ImageBase=base))()
        get_offset_from_rva=pe.get_offset_from_rva
    targets={name:base+0x900000+index*0x100 for index,(_,_,name) in enumerate(patch.SITES)}
    data=bytearray(original)
    records=patch.apply(data,Layout(),targets)
    assert len(records)==4
    for (rva,before,name),record in zip(patch.SITES,records):
        after=bytes.fromhex(record['After'])
        assert record['Group']=='ai-enhancement' and record['Before']==before.hex()
        assert len(after)==len(before) and after[0]==(0xe8 if name=='OrderedBotRoot' else 0xe9)
        assert base+rva+5+struct.unpack_from('<i',after,1)[0]==targets[name]
        assert not any(entry.type==3 and rva<=entry.rva<rva+len(before)
                       for block in pe.DIRECTORY_ENTRY_BASERELOC for entry in block.entries)
        at=record['Offset']
        assert data[at:at+len(after)]==after
        data[at:at+len(before)]=before
    assert data==original
for broken in range(len(patch.SITES)):
    data=bytearray(original)
    data[pe.get_offset_from_rva(patch.SITES[broken][0])]^=1
    before=bytes(data)
    try:
        patch.apply(data,pe,{name:0x1300000+index*0x100 for index,(_,_,name) in enumerate(patch.SITES)})
    except ValueError:
        pass
    else:
        raise AssertionError('broken original site was accepted')
    assert data==before,'a failed patch must leave every site untouched'
print('PASS three bases, four original windows and atomic failure controls')
