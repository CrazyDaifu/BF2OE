"""Mandatory ABI gate against the actual freshly linked/patched runtime image.
Only the compiled wrapper runs; its C++ helper and original BF2 callee are stubbed.
Production helper semantics have separate compiled-source regression coverage.
"""
from pathlib import Path
import argparse,hashlib,json,struct
import pefile,capstone
from unicorn import Uc,UC_ARCH_X86,UC_MODE_32,UC_HOOK_CODE
from unicorn.x86_const import *
ROOT=Path(__file__).resolve().parents[2]

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--art',type=Path,default=ROOT/'work/artifacts/bf2-native-v440')
    parser.add_argument('--output',type=Path,default=ROOT/'work/artifacts/validation495-bot')
    args=parser.parse_args()
    raw=(args.art/'runtime-template.exe').read_bytes()
    meta=json.loads((args.art/'runtime.json').read_text())
    pe=pefile.PE(data=raw);base=pe.OPTIONAL_HEADER.ImageBase
    entry=meta['exports']['CustomKitP349PlayerHistoryBoundaryHook']
    mapped=pe.get_memory_mapped_image()
    decoder=capstone.Cs(capstone.CS_ARCH_X86,capstone.CS_MODE_32);decoder.detail=True
    instructions=[]
    for insn in decoder.disasm(mapped[entry-base:entry-base+256],entry):
        instructions.append(insn)
        if insn.mnemonic=='ret':break
    assert instructions and instructions[-1].mnemonic=='ret','wrapper has no bounded terminal RET'
    calls=[i for i in instructions if i.mnemonic=='call']
    assert len(calls)==1 and calls[0].operands[0].type==capstone.x86.X86_OP_IMM,'expected one direct C++ helper call'
    helper=calls[0].operands[0].imm;end=instructions[-1].address+instructions[-1].size
    assert instructions[-2].mnemonic=='push' and instructions[-2].operands[0].imm==0x4c5c10,'must tail-call unchanged native packer'
    sites=(0x4c80e8,0x4ce55a,0x4cce69)
    for site in sites:
        off=pe.get_offset_from_rva(site-base)
        assert raw[off]==0xe8 and site+5+struct.unpack_from('<i',raw,off+1)[0]==entry,hex(site)+' not installed'
    regs=(UC_X86_REG_EAX,UC_X86_REG_EBX,UC_X86_REG_ECX,UC_X86_REG_EDX,UC_X86_REG_ESI,UC_X86_REG_EDI,UC_X86_REG_EBP)
    xmms=(UC_X86_REG_XMM0,UC_X86_REG_XMM1,UC_X86_REG_XMM2,UC_X86_REG_XMM3,UC_X86_REG_XMM4,UC_X86_REG_XMM5,UC_X86_REG_XMM6,UC_X86_REG_XMM7)
    scratch=0x20000000;stack=scratch+0xf0000;arg=scratch+0x1000;out=scratch+0x2000
    init=scratch+0x3000;fx_before=scratch+0x4000;fx_after=scratch+0x4200;capture=scratch+0x4400
    native=0x4c5c10
    def state(u):return {r:u.reg_read(r) for r in regs+(UC_X86_REG_ESP,UC_X86_REG_EFLAGS,UC_X86_REG_MXCSR)+xmms}
    results=[]
    for site in sites:
        for player in (0,0x12340000,0xabcdef00):
            u=Uc(UC_ARCH_X86,UC_MODE_32)
            u.mem_map(base,(pe.OPTIONAL_HEADER.SizeOfImage+4095)&~4095);u.mem_write(base,mapped)
            u.mem_map(scratch,0x100000)
            # Seed nontrivial x87 state, then snapshot it without using original game code.
            setup=b'\xdb\xe3\xd9\xe8\xd9\xeb\x0f\xae\x05'+struct.pack('<I',fx_before)
            u.mem_write(init,setup);u.reg_write(UC_X86_REG_ESP,stack);u.emu_start(init,init+len(setup),count=20)
            for i,r in enumerate(regs):u.reg_write(r,0x11110000+i*0x101)
            for i,r in enumerate(xmms):u.reg_write(r,0x112233445566778899aabbccddeeff00+i)
            u.reg_write(UC_X86_REG_ECX,out);u.reg_write(UC_X86_REG_EDX,arg)
            u.reg_write(UC_X86_REG_EFLAGS,0x246);u.reg_write(UC_X86_REG_MXCSR,0x3f80)
            u.mem_write(arg,struct.pack('<I',player));u.mem_write(out,b'OUT!')
            u.mem_write(stack,struct.pack('<I',site+5))
            # Capture final seeded FP/SSE state. FXSAVE does not alter GPR/flags.
            save=b'\x0f\xae\x05'+struct.pack('<I',fx_before)
            u.mem_write(capture,save);u.emu_start(capture,capture+len(save),count=5)
            before=state(u);before_fx=bytes(u.mem_read(fx_before,512))
            # A cdecl helper may clobber caller-saved GPR/flags/FP/SSE, not EBX etc.
            # Ret alone, with state clobbered by observation hook; FNINIT resets x87.
            u.mem_write(helper,b'\xdb\xe3\xc3');u.mem_write(native,b'\xc3')
            helpers=[];natives=[];stops=[]
            def observe(uc,address,size,user):
                if address==site+5:
                    stops.append(address);uc.emu_stop();return
                assert entry<=address<end or helper<=address<helper+3 or address==native,('unexpected code execution',hex(address))
                if address==helper:
                    esp=uc.reg_read(UC_X86_REG_ESP)
                    helpers.append(struct.unpack('<I',uc.mem_read(esp+4,4))[0])
                    assert helpers==[player]
                    for r in (UC_X86_REG_EAX,UC_X86_REG_ECX,UC_X86_REG_EDX):uc.reg_write(r,0xdeadc0de)
                    for r in xmms:uc.reg_write(r,0)
                    uc.reg_write(UC_X86_REG_MXCSR,0x1f80);uc.reg_write(UC_X86_REG_EFLAGS,0x203)
                if address==native:
                    natives.append(address);assert state(uc)==before,'original native call state changed'
                    assert struct.unpack('<I',uc.mem_read(stack,4))[0]==site+5
                    # Snapshot x87 through a nonexecuting register comparison: Unicorn
                    # exposes each physical FP register and the relevant control state.
                    assert uc.reg_read(UC_X86_REG_FPCW)==0x37f
                    assert uc.reg_read(UC_X86_REG_FPSW)==0x3000
                    # Write an FXSAVE image by redirecting execution into an owned stub;
                    # continuation RET models only the native result, not engine behavior.
                    uc.reg_write(UC_X86_REG_EAX,0x13572468)
                    uc.reg_write(UC_X86_REG_ECX,0x2468ace0);uc.reg_write(UC_X86_REG_EDX,0x11224488)
                    uc.reg_write(UC_X86_REG_EFLAGS,0x202)
            # Native stub captures restored FP state before returning sentinel registers.
            native_code=b'\x0f\xae\x05'+struct.pack('<I',fx_after)+b'\xc3'
            u.mem_write(native,native_code)
            # Allow only the two instructions of our native stub, never original bytes.
            original_observe=observe
            def checked(uc,address,size,user):
                if address==native+7:return
                original_observe(uc,address,size,user)
            u.hook_add(UC_HOOK_CODE,checked);u.emu_start(entry,0,count=10000)
            assert stops==[site+5] and helpers==[player] and natives==[native]
            assert u.reg_read(UC_X86_REG_ESP)==stack+4
            assert u.reg_read(UC_X86_REG_EAX)==0x13572468 and u.reg_read(UC_X86_REG_ECX)==0x2468ace0 and u.reg_read(UC_X86_REG_EDX)==0x11224488
            assert u.reg_read(UC_X86_REG_EFLAGS)==0x202
            after_fx=bytes(u.mem_read(fx_after,512))
            # Unicorn 2.1.4 FXRSTOR omits x87 FIP (separately reproduced).
            assert before_fx[:8]+before_fx[12:]==after_fx[:8]+after_fx[12:],'restored FP/SSE state differs'
            assert bytes(u.mem_read(arg,4))==struct.pack('<I',player) and bytes(u.mem_read(out,4))==b'OUT!'
            results.append(dict(site=hex(site),player=hex(player),helperCalls=1,nativeCalls=1,originalState='PASS',nativeReturn='PASS',scalarArgument='PASS'))
    report=dict(status='PASS',cases=len(results),casesDetail=results,imageSha256=hashlib.sha256(raw).hexdigest(),wrapperVA=hex(entry),helperVA=hex(helper),scope='actual linked wrapper; helper and BF2 callee explicitly stubbed; no original engine instructions or entry executed',fip='Unicorn FXRSTOR limitation: FXSAVE bytes 8-11 excluded only',game='NOT_RUN')
    args.output.mkdir(parents=True,exist_ok=True)
    (args.output/'built-wrapper-abi-results.json').write_text(json.dumps(report,indent=2)+'\n')
    print('V495_BOT_BUILT_WRAPPER_ABI_CASES='+str(len(results)))
if __name__=='__main__':main()
