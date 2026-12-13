"""Bounded emulation of freshly built wrapper code. No game entry/callee executes."""
from pathlib import Path
import json,struct,pefile,capstone
from unicorn import Uc,UC_ARCH_X86,UC_MODE_32,UC_HOOK_CODE
from unicorn.x86_const import *
ROOT=Path(__file__).resolve().parent.parent
ART=ROOT/'work/artifacts/bf2-native-v440'
def main():
 raw=(ART/'runtime-template.exe').read_bytes();pe=pefile.PE(data=raw);meta=json.loads((ART/'runtime.json').read_text())
 abi=json.loads((ROOT/'work/bf2-native/native-config-generated.json').read_text());assert struct.unpack_from('<II',raw,meta['config_offset'])==(0x32434642,abi['ConfigVersion']), 'Fresh current ABI required'
 exports=meta['exports'];drop=meta['drop_exports'];base=pe.OPTIONAL_HEADER.ImageBase
 regs=[UC_X86_REG_EAX,UC_X86_REG_EBX,UC_X86_REG_ECX,UC_X86_REG_EDX,UC_X86_REG_ESI,UC_X86_REG_EDI,UC_X86_REG_EBP]
 def machine():
  u=Uc(UC_ARCH_X86,UC_MODE_32);u.mem_map(base,(pe.OPTIONAL_HEADER.SizeOfImage+0xfff)&~0xfff);u.mem_write(base,pe.get_memory_mapped_image())
  u.mem_map(0,0x1000);u.mem_map(0x20000000,0x100000);u.mem_write(0x30,struct.pack('<I',0x20001000));u.mem_write(0x20001008,struct.pack('<I',base))
  config=base+pe.get_rva_from_offset(meta['config_offset']);u.mem_write(config+8,bytes(abi['ConfigBytes']-8))
  u.mem_write(0xa08f60,bytes(4));u.mem_write(exports['CustomKitP349Enabled'],bytes(4))
  for i,r in enumerate(regs):u.reg_write(r,0x202000+i*0x100)
  u.reg_write(UC_X86_REG_ESP,0x200f0000);u.reg_write(UC_X86_REG_EFLAGS,0x246);u.reg_write(UC_X86_REG_XMM0,0x112233445566778899aabbccddeeff00)
  return u
 def snapshot(u):return {r:u.reg_read(r) for r in regs+[UC_X86_REG_ESP,UC_X86_REG_EFLAGS,UC_X86_REG_XMM0]}
 def run(u,entry,stops):
  reached=[]
  def stop(uc,address,size,data):
   if address in stops:reached.append(address);uc.emu_stop()
  u.hook_add(UC_HOOK_CODE,stop);u.emu_start(entry,0,count=200000);assert reached,(hex(entry),'no continuation');return reached[-1]
 results=[]
 # Primary/secondary call ABI. Only native binding readers and std::string compare
 # are tiny stubs. The real compiled helper executes with all feature flags zero.
 for secondary in (False,True):
  for action in (3,9,13,14,16,17,32,37,38):
   for down in (0,1):
    u=machine();stack=u.reg_read(UC_X86_REG_ESP);stop=0x20002000;device=0x20003000;binding=0x20003100;map_=0x20003200;node=0x20003300
    u.reg_write(UC_X86_REG_ECX,map_);u.reg_write(UC_X86_REG_EDI,node);u.mem_write(node+12,struct.pack('<I',action))
    compare=0x20004000;u.mem_write(compare,bytes.fromhex('31c0c21000'));u.mem_write(0x87f2f4,struct.pack('<I',compare))
    native=0x6aee40 if secondary else 0x6ae910;u.mem_write(native,b'\xb8'+struct.pack('<I',down)+(b'\xc2\x08\x00' if secondary else b'\xc2\x0c\x00'))
    args=[stop,binding,0x3c800000] if secondary else [stop,device,binding,0x3c800000];u.mem_write(stack,struct.pack('<'+'I'*len(args),*args))
    before=snapshot(u);watched=bytes(u.mem_read(device,0x400));calls=[]
    def observe(uc,address,size,data):
     if address==native:
      esp=uc.reg_read(UC_X86_REG_ESP);values=struct.unpack('<'+'I'*(2 if secondary else 3),uc.mem_read(esp+4,8 if secondary else 12));calls.append(values);assert uc.reg_read(UC_X86_REG_ECX)==map_
    u.hook_add(UC_HOOK_CODE,observe);run(u,exports['GrenadeBindingSecondary' if secondary else 'GrenadeBindingPrimary'],{stop})
    expected=(binding,0x3c800000) if secondary else (device,binding,0x3c800000)
    assert calls==[expected] and u.reg_read(UC_X86_REG_EAX)&255==down
    for r in (UC_X86_REG_EBX,UC_X86_REG_ESI,UC_X86_REG_EDI,UC_X86_REG_EBP):assert u.reg_read(r)==before[r]
    assert u.reg_read(UC_X86_REG_ESP)==stack+(12 if secondary else 16) and bytes(u.mem_read(device,0x400))==watched
    results.append({'group':'input-binding','secondary':secondary,'action':action,'down':down,'nativeCalls':1,'calleeSavedAndStack':'PASS','inputMemory':'unchanged','flags':'caller tests AL; thiscall ABI does not promise flags'})
 # Bootstrap disabled: original DECREF and branch flags replay after full save.
 for refcount in (1,2):
  u=machine();counter=0x20005000;u.mem_write(counter,struct.pack('<I',refcount));u.reg_write(UC_X86_REG_EAX,counter);before=snapshot(u)
  expected_flags=machine();expected_flags.mem_write(counter,struct.pack('<I',refcount));expected_flags.reg_write(UC_X86_REG_EAX,counter);expected_flags.mem_write(0x20006000,bytes.fromhex('8300ff'));expected_flags.emu_start(0x20006000,0x20006003,count=1)
  continuation=run(u,exports['CustomKitP349PythonInitSuccessHook'],{0x46378a,0x463794});assert continuation==(0x46378a if refcount==1 else 0x463794)
  after=snapshot(u)
  for reg in regs+[UC_X86_REG_ESP,UC_X86_REG_XMM0]:assert after[reg]==before[reg]
  assert after[UC_X86_REG_EFLAGS]==expected_flags.reg_read(UC_X86_REG_EFLAGS) and struct.unpack('<I',u.mem_read(counter,4))[0]==refcount-1
  results.append({'group':'custom-kit-lifecycle-bootstrap','refcount':refcount,'registerStackFpuAndNativeFlags':'PASS','packPythonWork':'disabled before entry work'})
 # Switch hook: actual compiled disabled defer policy, then exactly one native virtual call.
 for slot in (2,7):
  u=machine();stack=u.reg_read(UC_X86_REG_ESP);stop=0x20002000;iface=0x20007000;vt=0x20008000;frame=0x20009000;target=0x2000a000;native=0x2000b000
  u.mem_write(native,bytes.fromhex('b801000000c20400'));u.mem_write(vt+0x48,struct.pack('<I',native));u.mem_write(stack,struct.pack('<II',stop,slot));u.mem_write(frame+12,bytes(4))
  u.reg_write(UC_X86_REG_ECX,iface);u.reg_write(UC_X86_REG_EDX,vt);u.reg_write(UC_X86_REG_EBX,target);u.reg_write(UC_X86_REG_EBP,frame);before=snapshot(u);calls=[];memory=bytes(u.mem_read(iface-0x200,0x1000))
  def observe_switch(uc,address,size,data):
   if address==native:calls.append(struct.unpack('<I',uc.mem_read(uc.reg_read(UC_X86_REG_ESP)+4,4))[0]);assert uc.reg_read(UC_X86_REG_ECX)==iface
  u.hook_add(UC_HOOK_CODE,observe_switch);run(u,exports['EquipmentSwitchGateHook'],{stop});assert calls==[slot] and u.reg_read(UC_X86_REG_EAX)&255==1
  for reg in regs[1:]:assert u.reg_read(reg)==before[reg]
  assert u.reg_read(UC_X86_REG_ESP)==stack+8 and bytes(u.mem_read(iface-0x200,0x1000))==memory and not(u.reg_read(UC_X86_REG_EFLAGS)&0x40)
  results.append({'group':'equipment-lifecycle','slot':slot,'disabledPolicyThenNativeCalls':1,'actorMemory':'unchanged','registerStackAndNativeTestFlags':'PASS'})
 # Receive wrapper: fresh zero-state component bookkeeping; preserve original Kit assignment.
 u=machine();actor=0x2000c000;kit=0x2000d000;u.reg_write(UC_X86_REG_ESI,actor);u.reg_write(UC_X86_REG_EBX,kit);before=snapshot(u);body=bytearray(u.mem_read(actor,0x400));struct.pack_into('<I',body,0x1f0,kit)
 run(u,drop['HookKitReceived'],{0x5a9b7d});assert snapshot(u)==before and bytes(u.mem_read(actor,0x400))==bytes(body)
 results.append({'group':'equipment-receive-shared','originalKitAssignment':'PASS','registersStackFlagsFpu':'PASS','additionalActorWrites':'none'})
 # Actual new posture wrapper: helper decision and native callee are explicit
 # stubs; its full compiled save/restore, argument patch and PEB-relative tail
 # transfer execute. Never execute original 5A8000 bytes.
 entry=exports['ProneSprintConsume'];cs=capstone.Cs(capstone.CS_ARCH_X86,capstone.CS_MODE_32)
 sample=machine();helperCalls=[]
 for i in cs.disasm(bytes(sample.mem_read(entry,160)),entry):
  if i.mnemonic=='call' and i.op_str.startswith('0x'):helperCalls.append(int(i.op_str,16))
  if i.mnemonic=='ret':break
 assert len(helperCalls)==1,helperCalls;choose=helperCalls[0]
 for prone in (0xaaaa0000,0xaaaa0001,0xaaaa007f,0xaaaa00ff):
  for crouch in (0xbbbb0000,0xbbbb0001,0xbbbb0002,0xbbbb00ff):
   for wanted in (0,1,2):
    u=machine();stack=u.reg_read(UC_X86_REG_ESP);stop=0x20002000;actor=0x20003000
    newprone=(prone&0xffffff00)|1 if wanted==1 else prone
    newcrouch=crouch&0xffffff00 if wanted==2 else crouch
    replacement=(newprone&255)|((newcrouch&255)<<8)
    # Deliberately clobber flags, XMM0, ECX and EDX in the helper seam.
    u.mem_write(choose,bytes.fromhex('660fefc0')+b'\xb9'+struct.pack('<I',0x11223344)+b'\xba'+struct.pack('<I',0x55667788)+b'\xb8'+struct.pack('<I',replacement)+bytes.fromhex('f9c3'))
    native=0x5a8000
    u.mem_write(native,b'\xb8'+struct.pack('<I',0x13572468)+b'\xb9'+struct.pack('<I',0x2468ace0)+b'\xba'+struct.pack('<I',0x11224488)+bytes.fromhex('68470200009dc20800'))
    u.mem_write(stack,struct.pack('<III',stop,prone,crouch));u.reg_write(UC_X86_REG_ECX,actor);u.reg_write(UC_X86_REG_EDX,crouch);u.reg_write(UC_X86_REG_EAX,prone);before=snapshot(u);mxcsr=u.reg_read(UC_X86_REG_MXCSR);seen=[]
    def observe_pose(uc,address,size,data):
     if address==native:
      esp=uc.reg_read(UC_X86_REG_ESP);seen.append(struct.unpack('<II',uc.mem_read(esp+4,8)))
      for r in regs+[UC_X86_REG_EFLAGS,UC_X86_REG_XMM0]:assert uc.reg_read(r)==before[r],(r,hex(uc.reg_read(r)),hex(before[r]))
      assert uc.reg_read(UC_X86_REG_MXCSR)==mxcsr
    u.hook_add(UC_HOOK_CODE,observe_pose);run(u,entry,{stop})
    assert seen==[(newprone,newcrouch)] and u.reg_read(UC_X86_REG_ESP)==stack+12
    for r in (UC_X86_REG_EBX,UC_X86_REG_ESI,UC_X86_REG_EDI,UC_X86_REG_EBP,UC_X86_REG_XMM0):assert u.reg_read(r)==before[r]
    assert u.reg_read(UC_X86_REG_EAX)==0x13572468 and u.reg_read(UC_X86_REG_ECX)==0x2468ace0 and u.reg_read(UC_X86_REG_EDX)==0x11224488 and (u.reg_read(UC_X86_REG_EFLAGS)&0x8d5)==(0x247&0x8d5)
    results.append({'group':'native-posture-consumer','prone':prone,'crouch':crouch,'helperDecision':wanted,'nativeCalls':1,'entryAndNativeReturnRegistersFlagsStackFx':'PASS','originalEngineCallee':'stub only'})
 # Shared classifier wrapper: actual save/FX restore and native prologue replay.
 entry=exports['OmniSprintRequest'];sample=machine();calls=[]
 for i in cs.disasm(bytes(sample.mem_read(entry,180)),entry):
  if i.mnemonic=='call' and i.op_str.startswith('0x'):calls.append(int(i.op_str,16))
  if i.mnemonic=='ret':break
 assert len(calls)==1
 for actor in (0,0x20003000):
  u=machine();stack=u.reg_read(UC_X86_REG_ESP);u.reg_write(UC_X86_REG_ECX,actor)
  u.mem_write(stack,struct.pack('<I',0x20002000)+bytes(0x118));before=snapshot(u);mxcsr=u.reg_read(UC_X86_REG_MXCSR);seen=[]
  u.mem_write(calls[0],bytes.fromhex('660fefc0b911223344ba55667788f9c3'))
  def observe_classifier(uc,address,size,data):
   if address==calls[0]:
    sp=uc.reg_read(UC_X86_REG_ESP);seen.append(struct.unpack('<II',uc.mem_read(sp+4,8)))
  u.hook_add(UC_HOOK_CODE,observe_classifier);run(u,entry,{0x4ee055})
  assert seen==[(actor,stack+4)]
  assert u.reg_read(UC_X86_REG_ESP)==stack-4 and u.reg_read(UC_X86_REG_EBP)==stack-4
  for r in regs[:-1]+[UC_X86_REG_XMM0]:assert u.reg_read(r)==before[r]
  assert u.reg_read(UC_X86_REG_MXCSR)==mxcsr
  assert bool(u.reg_read(UC_X86_REG_EFLAGS)&0x40)==(actor==0)
  results.append({'group':'shared-native-sprint-classifier','actor':actor,'argumentCopyPointerRegistersFxPrologue':'PASS','originalClassifier':'not executed'})
 out=ROOT/'work/artifacts/validation495' ;out.mkdir(parents=True,exist_ok=True)
 (out/'hook-abi-results.json').write_text(json.dumps({'status':'PASS','cases':len(results),'casesDetail':results,'scope':'fresh compiled wrapper code in Unicorn; native input/virtual callees and string compare explicitly stubbed; no original EXE entry/callee execution; no game or GUI','game':'NOT_RUN'},indent=2)+'\n','utf-8')
 print('V495_HOOK_ABI_CASES='+str(len(results)))
if __name__=='__main__':main()
