#!/usr/bin/env python3
"""Run extracted production Traveler + holster control flow against native-only doubles.
No uploaded/game EXE or DLL is loaded, executed, patched, or used as a fixture.
"""
from pathlib import Path
import re, subprocess, tempfile, hashlib, json
HERE=Path(__file__).resolve().parent
ROOT=HERE.parents[1]
TRAVELER=ROOT/'work/native/custom_kit_p349/traveler.hpp'
EQUIPMENT=ROOT/'work/native/action_core/EquipmentLifecycle.h'
IDENTITY=ROOT/'work/native/action_core/NativeIdentityCell.h'

def block(s, start):
    opening=s.index('{',start); depth=1; i=opening+1
    while depth:
        depth += (s[i]=='{')-(s[i]=='}'); i+=1
    return s[start:i]
def fn(s,name):
    m=re.search(r'^(?:static |extern "C" )[^\n;]*\b'+re.escape(name)+r'\([^;\n]*\)\s*\{',s,re.M)
    assert m,name
    return block(s,m.start())
def decl(s,name):
    m=re.search(r'^struct '+name+r'\s*\{',s,re.M); assert m,name
    return block(s,m.start())+';'
def native_replace(part):
    replaces={
      '((Move)0x71da00)(parent,item)':'nativeDetach(parent,item)',
      '((Move)0x71ed00)(plan.auxiliary,item)':'nativeAttach(plan.auxiliary,item)',
      '((Detach)0x71da00)(parent,item)':'nativeDetach(parent,item)',
      '((Carry)0x5e1ec0)(iface,plan.ticket.player,plan.ticket.actor)':'nativeCarry(iface,plan.ticket.player,plan.ticket.actor)',
      '((Uncarry)0x5e1f80)(iface,plan.ticket.player,plan.ticket.actor)':'nativeUncarry(iface,plan.ticket.player,plan.ticket.actor)',
      '((Select)0x5a9280)(plan.ticket.actor+0x154,item,0)':'nativeSelect((void*)(plan.ticket.actor+0x154),(void*)item,0)',
      '((Current)field(field(actor+0x154,0),0x74))(actor+0x154,0)':'nativeCurrent(actor+0x154,0)',
      '*(B*)(item+0x1cc)':'field<u8>((void*)item,0x1cc)',
      '--((u32*)proxy)[0]':'--cell((U)proxy,0)',
    }
    for a,b in replaces.items(): part=part.replace(a,b)
    part=re.sub(r'\(\(Deselect\)0x5a8e50\)\(([^;]+)\)',r'nativeDeselect(\1)',part)
    assert not re.search(r'\)0x[0-9a-f]+\)\(',part),part[:120]
    return part

def generate(traveler,equipment,fixed):
    s=traveler.read_text(); e=equipment.read_text(); ident=IDENTITY.read_text()
    oldhead=(HERE.parent/'traveler/native_boundary.hpp').read_text().replace('using U=unsigned;','using U=uintptr_t;')
    output=['#include <cstdint>\n#include <type_traits>\n#define __cdecl\n#define __fastcall\n#define __declspec(x)\nusing u32=uintptr_t; using u8=unsigned char;\n',oldhead,(HERE/'integration_native.hpp').read_text()]
    for n in ['NativeIdentityCell']:output.append(decl(ident,n))
    for n in ['NativeIdentityRelease','NativeIdentityClear','NativeIdentityLive','NativeIdentityCapture']:output.append(native_replace(fn(ident,n)))
    for n in ['EquipmentLifecycleDebugData','EquipmentFirstTrace','EquipmentDrawRecord','EquipmentPhase','EquipmentLifecycleState','EquipmentSwitchTrace','EquipmentCommitTrace']:output.append(decl(e,n))
    output.append('static EquipmentLifecycleDebugData EquipmentLifecycleDebug={}; static EquipmentFirstTrace EquipmentFirstDebug={}; static EquipmentLifecycleState equipment_lifecycle={}; static EquipmentSwitchTrace EquipmentSwitchDebug={}; static EquipmentCommitTrace EquipmentCommitDebug={};')
    if fixed:
        output += ['struct EquipmentSynchronousSelection; static EquipmentSynchronousSelection* equipment_synchronous_selection=0;',decl(e,'EquipmentSynchronousSelection'),fn(e,'EquipmentSelectingSynchronously')]
    output.append((HERE/'integration_equipment.hpp').read_text())
    for n in ['EquipmentPhaseLive','EquipmentFirstOwned','EquipmentCancelOwned','EquipmentReleasePhase','EquipmentClearPending','EquipmentSwitchDefer','EquipmentMaintain']:output.append(fn(e,n))
    output.append((HERE/'integration_select.hpp').read_text())
    for n in ['TravelerTicket','TravelerSwap','TravelerStats']: output.append(decl(s,n))
    output.append((HERE/'integration_traveler.hpp').read_text())
    names=['TravelerInventoryMatches','TravelerItemAt','TravelerOwned','TravelerStow','TravelerCarry','TravelerUncarry','TravelerSelected','TravelerSelect','TravelerSelectSaved','TravelerOtherSlotsMatch','TravelerReleaseLoose','TravelerRestore','TravelerApplySwap','CommitTraveler']
    for n in names:output.append(native_replace(fn(s,n)))
    cases=(HERE.parent/'traveler/swap_cases.cpp.inc').read_text()
    output.append(cases[:cases.index('int main(){')].replace('for(U slot:{1u,winner})','for(U slot:std::vector<U>{1,winner})'))
    output.append('#define FIXED '+str(int(fixed)))
    output.append((HERE/'integration_cases.cpp.inc').read_text())
    return '\n'.join(output),names

def main():
    install=(ROOT/'work/native/assemble.py').read_text()
    assert "(0x5a9377,'EquipmentSwitchGateHook','ff524884c0','call')" in install, "expected native selection hook is no longer installed"
    results=[]
    for label,t,e,fixed in [('baseline',HERE/'baseline/traveler.hpp',HERE/'baseline/EquipmentLifecycle.h',False),('fixed',TRAVELER,EQUIPMENT,True)]:
        code,names=generate(t,e,fixed); cpp=HERE/(label+'_integration.cpp');cpp.write_text(code)
        with tempfile.TemporaryDirectory() as temp:
            exe=Path(temp)/'fixture'
            command=['g++','-std=c++17','-O0','-g','-fstack-usage','-Wall','-Wextra','-Wno-unused-function','-Wno-unused-variable','-Wno-unused-local-typedefs','-Wno-missing-field-initializers','-Wno-misleading-indentation',str(cpp),'-o',str(exe)]
            r=subprocess.run(command,capture_output=True,text=True); (HERE/(label+'_compile.log')).write_text(r.stdout+r.stderr)
            if r.returncode: print(r.stderr);raise SystemExit(r.returncode)
            usage=''.join(p.read_text() for p in Path(temp).glob('*.su'))
            relevant='\n'.join(line for line in usage.splitlines() if any(name in line for name in ['EquipmentSynchronousSelection::','EquipmentSelectingSynchronously(','CommitTraveler(','TravelerApplySwap(']))
            (HERE/(label+'_stack_usage.log')).write_text('Host g++ -O0, 64-bit uintptr_t fixture only; not MSVC/x86 stack evidence.\n'+relevant+'\n')
            nm=subprocess.run(['nm','-u',str(exe)],capture_output=True,text=True)
            (HERE/(label+'_undefined_symbols.log')).write_text('Host fixture links the normal host C/C++ runtime. This is not proof of Windows no-CRT linking.\n'+nm.stdout+nm.stderr)
            assert nm.returncode==0,nm.stderr
            r=subprocess.run([str(exe)],capture_output=True,text=True); print(label+': '+r.stdout+r.stderr,end='');(HERE/(label+'_integration.log')).write_text(r.stdout+r.stderr)
            results.append(dict(variant=label,success=r.returncode==0,traveler_sha256=hashlib.sha256(t.read_bytes()).hexdigest(),equipment_sha256=hashlib.sha256(e.read_bytes()).hexdigest(),extracted_traveler_functions=names))
            if r.returncode:raise SystemExit(r.returncode)
    (HERE/'integration_result.json').write_text(json.dumps(dict(results=results,identity_sha256=hashlib.sha256(IDENTITY.read_bytes()).hexdigest(), hook_install_sha256=hashlib.sha256((ROOT/'work/native/assemble.py').read_bytes()).hexdigest(), extracted_equipment_functions=['EquipmentSwitchDefer','EquipmentMaintain','EquipmentClearPending','EquipmentCancelOwned','EquipmentReleasePhase','EquipmentPhaseLive','EquipmentFirstOwned','EquipmentSelectingSynchronously'], extracted_identity_functions=['NativeIdentityCapture','NativeIdentityLive','NativeIdentityClear','NativeIdentityRelease'], scope='Extracted production control flow with mapped game memory, explicit native selection/proxy and animation boundary doubles. Preparation/loadout and peripheral presentation are stubbed; reason40 is outside this seam. No Windows build or gameplay guarantee.'),indent=2)+'\n')
if __name__=='__main__':main()
