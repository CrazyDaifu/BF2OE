"""Pinned-byte x86 numerical replay fixtures; no BF2 process access.
The replay is NOT an independent algorithm oracle. Analytical simple geometry
fixtures separately check success and the native output write mask.
"""
from pathlib import Path
import argparse, hashlib, json, math, struct, subprocess, time
HERE=Path(__file__).resolve().parent
IDENTITY='2907aed2358f3ba03c05f584927f1d80c7cc191f1b7d8be74211d935f49fe334'
EXPECTED=bytes.fromhex('558bec51d94208d84908d94204d84904dec1d901d80adec1dcc0d95dfcd94108d94104d901d945fcd84dfcd9c1d8cad9c3d8ccdec1d9c4d8cddec1d94508d84d08dee9d80dc4d78900dee9dddbddd8ddd8d81550c89300dfe0f6c441753dd9fa8b4510d945fcd8e9d80d10e58e00d9c0d918d81d50c89300dfe0f6c441751cd945fc8b4d0cd9e0b001d8e1d80d10e58e00d919ddd88be55dc20c0032c0ddd88be55dc20c00')
CONSTANTS=((0x89d7c4,0x40800000),(0x93c850,0),(0x8ee510,0x3f000000))
def generate():
    binary=Path('G:/BF2/BF2.exe').read_bytes()
    assert hashlib.sha256(binary).hexdigest()==IDENTITY,'unsupported EXE identity'
    pe=struct.unpack_from('<I',binary,0x3c)[0]
    assert binary[pe:pe+4]==b'PE\0\0' and struct.unpack_from('<H',binary,pe+4)[0]==0x14c
    sections=struct.unpack_from('<H',binary,pe+6)[0]
    table=pe+24+struct.unpack_from('<H',binary,pe+20)[0]
    def read(rva,size):
        for i in range(sections):
            va,raw_size,raw=struct.unpack_from('<III',binary,table+i*40+12)
            if va<=rva and rva+size<=va+raw_size:return binary[raw+rva-va:raw+rva-va+size]
        raise ValueError(f'unmapped RVA {rva:x}')
    kernel=read(0x3210e0,165);assert kernel==EXPECTED,'kernel bytes mismatch'
    patches=[]
    for index,(va,bits) in enumerate(CONSTANTS):
        assert read(va-0x400000,4)==struct.pack('<I',bits),'constant bits mismatch'
        needle=struct.pack('<I',va)
        positions=[i for i in range(len(kernel)-3) if kernel[i:i+4]==needle]
        assert len(positions)==(1 if index==0 else 2)
        patches.extend((i,index) for i in positions)
    content=f'// Generated from EXE SHA256 {IDENTITY}\n// RVA 0x3210E0, 165 bytes. Only five absolute constant operands are relocated.\n#pragma once\n'
    content+='static const unsigned char kernel_bytes[] = {'+','.join(f'0x{x:02x}' for x in kernel)+'};\n'
    content+='struct ConstantPatch { unsigned offset, index; };\nstatic const ConstantPatch constant_patches[] = {'+','.join('{%d,%d}'%p for p in sorted(patches))+'};\n'
    (HERE/'kernel_bytes.h').write_text(content,encoding='utf-8')

def raw(value):return struct.unpack('<I',struct.pack('<f',value))[0]
def flt(value):return struct.unpack('<f',struct.pack('<I',value))[0]
def main():
    out=HERE/'worker-fixture-results'/str(time.time_ns());out.mkdir(parents=True)
    # delta = ray origin minus sphere center. Unit directions in analytical cases.
    cases=[
      ('front_hit',(-5,0,0),(1,0,0),1,1,4.,6.),
      ('miss',(-5,2,0),(1,0,0),1,0,None,None),
      ('tangent',(-5,1,0),(1,0,0),1,0,None,None),
      ('behind',(5,0,0),(1,0,0),1,0,None,-4.),
      ('inside',(0,0,0),(1,0,0),1,1,-1.,1.),
      ('exit_at_zero',(1,0,0),(1,0,0),1,0,None,0.),
      ('nan_delta',(float('nan'),0,0),(1,0,0),1,0,None,None),
      ('nan_radius',(-5,0,0),(1,0,0),float('nan'),0,None,None),
      ('axis_z',(0,0,-5),(0,0,1),1,1,4.,6.),
    ]
    sentinels=(0x7fc12345,0xff800000)
    inputs=[];expected=[]
    for cw in (0x007f,0x027f,0x037f):
        for name,d,v,r,al,o1,o2 in cases:
            inputs.append(tuple(map(raw,(*d,*v,r)))+sentinels+(cw,))
            expected.append((name,cw,al,sentinels[0] if o1 is None else raw(o1),sentinels[1] if o2 is None else raw(o2)))
    # Cancellation near tangency distinguishes x87 precision control settings.
    for cw in (0x007f,0x027f,0x037f):
        inputs.append(tuple(map(raw,(-1000,1,0,1,0,0,1.001)))+sentinels+(cw,))
    source=out/'input.bin';dest=out/'output.bin'
    source.write_bytes(b'BF2NUM01'+struct.pack('<I',len(inputs))+b''.join(struct.pack('<10I',*x) for x in inputs))
    result=subprocess.run([str(HERE/'numeric_worker.exe'),str(source),str(dest)],capture_output=True,text=True)
    assert result.returncode==0,result.stderr
    output=dest.read_bytes();assert output[:12]==b'BF2OUT01'+struct.pack('<I',len(inputs))
    assert len(output)==12+12*len(inputs)
    rows=list(struct.iter_unpack('<3I',output[12:]))
    for actual,(name,cw,*wanted) in zip(rows,expected):
        assert actual==tuple(wanted),(name,hex(cw),actual,wanted)
    precision=rows[len(expected):]
    assert precision[0]!=precision[1],precision
    assert precision[1]==precision[2],precision
    malformed=[('bad_magic',b'BADMAGIC'+source.read_bytes()[8:]),('truncated',source.read_bytes()[:-1]),('count_mismatch',b'BF2NUM01'+struct.pack('<I',100)+source.read_bytes()[12:]),('unmasked_cw',b'BF2NUM01'+struct.pack('<I',1)+struct.pack('<10I',*inputs[0][:-1],0)),('reserved_precision',b'BF2NUM01'+struct.pack('<I',1)+struct.pack('<10I',*inputs[0][:-1],0x017f))]
    rejected=[]
    for name,data in malformed:
        path=out/(name+'.bin');path.write_bytes(data)
        target=out/(name+'.out')
        failed=subprocess.run([str(HERE/'numeric_worker.exe'),str(path),str(target)],capture_output=True,text=True)
        assert failed.returncode!=0 and not target.exists(),name
        rejected.append({'case':name,'error':failed.stderr.strip()})
    report={'status':'PASS','evidence':'ARTIFICIAL_BYTE_REPLAY_AND_ANALYTICAL_SIMPLE_GEOMETRY','identity':IDENTITY,'kernel_rva':'0x3210E0','kernel_size':len(EXPECTED),'analytical_cases':len(expected),'precision_cases':len(precision),'precision_results':[{'cw':hex(cw),'AL':row[0],'out1':hex(row[1]),'out2':hex(row[2])} for cw,row in zip((0x7f,0x27f,0x37f),precision)],'rejected':rejected,'abi':'Every call checks callee-saved EBX ESI EDI EBP, ESP, requested FCW, pre-existing x87 sentinel and restored TOP; caller x87 environment saved/restored.','limits':'Exact-byte replay is not an independent algorithm oracle, native replacement, game validation or performance evidence.'}
    (out/'RESULT.json').write_text(json.dumps(report,indent=2),encoding='utf-8')
    print(out/'RESULT.json')
if __name__=='__main__':
    parser=argparse.ArgumentParser();parser.add_argument('--generate',action='store_true');args=parser.parse_args()
    generate() if args.generate else main()
