"""Exercise vault landing, input handoff and camera eligibility in an isolated x86 DLL."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
NATIVE = ROOT / 'work/native'
sys.path.insert(0, str(ROOT / 'tests-495'))
from test_default_side_crosshair import function, vc_environment


def source():
    core = NATIVE / 'action_core'
    runtime = (NATIVE / 'runtime.cpp').read_text(encoding='utf-8-sig')
    presentation = (core / 'VaultPresentation.h').read_text(encoding='utf-8-sig')
    motion = (core / 'VaultRuntime.h').read_text(encoding='utf-8-sig')
    hold = function(runtime, 'extern "C" void* __fastcall HoldInput(')
    capture = hold[hold.index('u32 diagnosticReasons=0;'):hold.index('AirborneP0::input();')]
    assert hold.index('VaultPresentation::cancelObserved(vaultGeneration)') < hold.index('processed_ring==input_ring')
    declarations = presentation[presentation.index('static volatile long vaultPresentationGeneration'):
                                presentation.index('static void* firstPersonView(')]
    ease = function((core / 'GenericHolsterPose.h').read_text(encoding='utf-8-sig'),
                    'static float GenericHolsterEase(')
    camera = presentation[presentation.index('static constexpr float RadiansPerDegree'):
                          presentation.index('struct ArmSample')]
    apply_camera = function(presentation, 'extern "C" void __cdecl VaultRendererCameraApply(')
    parts = [function(presentation, 'static bool ' + name + '(')
             for name in ('snapshot', 'owns', 'start', 'landed', 'stillCurrent')]
    return r"""
#include <cstdio>
#include <intrin.h>
#include "ActionCore.h"
#include "VaultMotionPolicy.h"
#include "SwimVerticalPolicy.h"
using u32 = unsigned;
using u8 = unsigned char;
#include "UniversalRigidPose.h"
namespace DefaultSideTime {static bool Counter(long long&){return false;}}
namespace SemanticRig {static bool fixedAllowed(void*,void*){return true;}}
static u32 clock_ms(){return 225;}
static_assert(sizeof(void*) == 4, "x86 required");
static int RadialGestureMode=1;
static struct {int vaultEnabled;} RuntimeConfig={1};
static struct {ActionCore::ActionFacts facts; ActionCore::InputSnapshot input;} ActionCoreFrame;
static ActionCore::Context context;
static u8 actor[0x300],item[0x200],other[0x200],skeleton[64],component[32],player;
template<class T> static T& field(void* p,u32 off){return *reinterpret_cast<T*>((u8*)p+off);}
static void* local_actor(){return actor;}
static void* inspect_weapon(void*){return (void*)context.weapon;}
namespace LocalInfantryAccess {
static void* currentLocalPlayer(){return &player;}
static bool aliveAndControlled(void*){return true;}
}
static bool GestureEquipment(void*){return true;}
static bool GestureHasStarted(){return false;}
static struct {bool active;} gesture_borrow;
static bool GenericHolsterDisplayOwns(void*,void*){return false;}
""" + ease + declarations + camera + r"""
static void* firstPersonView(void*,void*){return &player;}
static u32 visualNow(const Session&,u32 now){return now;}
static bool hip(void*,void*){return true;}
static bool binding(void* a,void* w,Session& out){
    out.actor=a;out.weapon=w;out.player=out.view=&player;
    out.skeleton=skeleton;out.component=component;
    return true;
}
""" + '\n'.join(parts) + r"""
}
""" + apply_camera + r"""
namespace VaultRuntime {
struct {VaultMotion::Phase phase;} state;
static int nativeTakeoff;
static VaultMotion::JumpEdge jumpEdge;
static void clear(){state.phase=VaultMotion::Idle;VaultPresentation::cancel();}
}
""" + function(motion, 'static void VaultSuspendForSwim()') + r"""
namespace DiveP0 {static bool pendingBindingEdge(){return false;}}
static unsigned controls;
static bool replaceDuringRead, replacementPublished;
namespace SwimRuntime {
static unsigned readInput(void*,void*){
    if(replaceDuringRead){
        replaceDuringRead=false;
        VaultPresentation::cancel();
        replacementPublished=VaultPresentation::start(actor,item,226,1000);
    }
    return controls;
}
}
static bool changeActor,changeItem;
static void CaptureActionCore(void* ring,void* packet,bool){
    context.update((u32)actor,(u32)packet,(u32)ring,!packet,changeActor,changeItem);
    ActionCoreFrame.facts.weaponEpoch=context.weaponEpoch;
    ActionCoreFrame.facts.actorEpoch=context.actorEpoch;
    ActionCoreFrame.facts.inputBlocked=context.blocked;
    ActionCoreFrame.input.ring=(u32)ring;
}
static void poll(void* packet,unsigned mask=0,u32 ring=1,bool newActor=false,bool newItem=false){
    void* input_ring=(void*)ring;
    controls=mask;changeActor=newActor;changeItem=newItem;
""" + capture + r"""
    if(swimControls&SwimVerticalPolicy::Rise)VaultSuspendForSwim();
}
static bool exercise(int scenario){
    using namespace VaultPresentation;
    cancel();
    poll(item);
    if(!start(actor,item,100,1000)||!landed(200))return false;
    Session prior{};
    if(!snapshot(201,prior)||!stillCurrent(prior))return false;
    switch(scenario){
    case 0:poll(item);break; // continuous owner
    case 1:poll(other);poll(item);break;
    case 2:poll(item,0,1,false,true);break;
    case 3:poll(item,0,1,true,false);break;
    case 4:poll(item,0,2);poll(item);break;
    case 5:poll(nullptr);poll(item);break;
    case 6:poll(item,SwimVerticalPolicy::Controls|SwimVerticalPolicy::Owns);break;
    case 7: // Held jump on land: latch the suppression without cancelling recovery.
        ActionCoreFrame.input.words[9]=0x3f800000u;
        ActionCoreFrame.input.words[64]=1u<<9;
        poll(item,SwimVerticalPolicy::Rise);
        if(!VaultRuntime::jumpEdge.armed||!VaultRuntime::jumpEdge.down)return false;
        ActionCoreFrame.input.words[9]=ActionCoreFrame.input.words[64]=0;
        break;
    case 8:return !owns(536);
    case 9: // The renderer can hold the session lock while input reports swimming.
        if(!acquire())return false;
        poll(item,SwimVerticalPolicy::Owns);
        release();
        break;
    case 10: { // The read began before a different publication started.
        replaceDuringRead=true;
        replacementPublished=false;
        poll(item,0,1,false,true);
        Session newer{};
        return replacementPublished&&snapshot(227,newer)&&newer.generation!=prior.generation&&
            stillCurrent(newer)&&!stillCurrent(prior);
    }
    }
    const bool keep=scenario==0||scenario==7;
    PoseMatrix copy=PoseIdentity();
    VaultRendererCameraApply(&player,&copy);
    const bool changed=copy.a[6]!=0.f;
    if(changed!=keep||owns(225)!=keep||stillCurrent(prior)!=keep)return false;
    if(!keep&&(!start(actor,item,226,1000)||!owns(227)||stillCurrent(prior)))return false;
    return true;
}
extern "C" void __stdcall Run(void*,void*,char*,int){
    field<void*>(actor,0x288)=skeleton;
    field<void*>(item,0x1a4)=component;
    field<u32>(skeleton,0x14)=70;
    FILE* report=fopen("result.txt","w");
    for(int i=0;i<11;++i)fprintf(report,"%d %s\n",i,exercise(i)?"PASS":"FAIL");
    fclose(report);
}
"""


def main():
    env, compiler = vc_environment()
    scratch = next((path for path in ROOT.parents if (path / 'docs/00_handoff').is_dir()), ROOT) / 'temp'
    scratch.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=scratch, prefix='vault-recovery-') as tmp:
        folder = Path(tmp)
        (folder / 'check.cpp').write_text(source(), encoding='utf-8')
        subprocess.run([compiler, '/nologo', '/LD', '/O2', '/MT', '/std:c++14', '/utf-8',
                        '/I' + str(NATIVE / 'action_core'), 'check.cpp', '/Fe:check.dll',
                        '/link', '/machine:x86', '/NOIMPLIB', '/EXPORT:Run=_Run@16'],
                       env=env, cwd=folder, check=True)
        subprocess.run([Path(os.environ['WINDIR']) / 'SysWOW64/rundll32.exe',
                        str(folder / 'check.dll') + ',Run'], cwd=folder, check=True, timeout=30)
        result = (folder / 'result.txt').read_text(encoding='ascii')
        print(result, end='')
        assert result.splitlines() == [f'{i} PASS' for i in range(11)]


if __name__ == '__main__':
    main()
