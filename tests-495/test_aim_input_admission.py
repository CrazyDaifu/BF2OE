"""Replay authored aim admission and repeated input observations in isolated x86 DLLs."""
from pathlib import Path
import os
import subprocess
import tempfile

from test_default_side_crosshair import vc_environment

ROOT = Path(__file__).resolve().parents[1]
CORE = ROOT / 'work/native/action_core'


def aim_fixture(runtime):
    reset_state = runtime[runtime.index('static void aim_mode_reset_state() {'):runtime.index('static void aim_mode_sync_entry() {')]
    guards = runtime[runtime.index('struct AimModeSwitchState {'):runtime.index('#include "action_core/AimModeDeferred.h"')]
    start = runtime.index('    int profileIndex=WeaponProfileIndex(weapon);', runtime.index('static void AimModeSwitchInput(void* ring,void* packet,void* actor) {'))
    end = runtime.index('    const bool authoredOptic=AuthoredOpticBind', start)
    return r"""
#include <cstdio>
#include <cstring>
#include "WeaponProfileState.h"
using u32=unsigned;
using u8=unsigned char;
template<class T> static T& field(void* p,int offset){return *reinterpret_cast<T*>((u8*)p+offset);}
template<class T> static T engine(u32 addr){return reinterpret_cast<T>(addr);}
static u32 soldier[64],item[128],comp[4],ctx[32],factory[8],root[16],mode[16];
static u32 normal[16],side[16],transition[16],hip,sideBranch,mainBranch;
static int indexValue=-1,lookups=0;
static bool alive=true;
static void* local_actor(){return soldier;}
static void* inspect_weapon(void*){return item;}
static int WeaponProfileIndex(void*){return indexValue;}
namespace LocalInfantryAccess {static bool aliveAndControlled(void*){return alive;}}
static void* aim_mode_named_object(void*,const char* name){
    ++lookups;
    if(!strcmp(name,"root"))return root;
    if(!strcmp(name,"entry"))return side;
    return nullptr;
}
static bool WeaponProfileAimBundleReady(void* b,float){return b!=nullptr;}
static void* McxSharedClipRecord(void*){return nullptr;}
#include "AuthoredAimGraph.h"
static bool aim_mode_contract(void*,AimModeContract&){return false;}
static bool WeaponProfileAimEnabled(void*,void*){return false;}
static const char* WeaponProfileTemplateName(void*,u32& length){length=4;return "test";}
static bool aim_switch_owner;
static bool ActionOwnerLive(bool captured,void*,void*){return captured;}
static void ActionOwnerCapture(bool& captured,void*,void*){captured=true;}
""" + guards + r"""
static struct {bool pending;} aim_mode_deferred;

static bool DefaultSideCanonical(){return false;}
static void DefaultSideReset(){}
static void DefaultSideStamp(){}
static void aim_mode_cancel_deferred(){}
""" + reset_state + r"""
static void McxM3CancelGestures(bool,bool){}
static void AuthoredOpticCancelGesture(bool){}
static int weapon_mode_source;
static bool shortcut_down(int*){return false;}
static void aim_mode_sync_entry(){}
static void aim_mode_disable_transition(){}
static bool poll(){
    void* actor=soldier;void* weapon=item;void* liveContext=ctx;
    u32 ringBytes[20]={};void* ring=ringBytes;void* packet=item;bool meleeHeld=false,down=false;
    const auto update=[&](){
""" + runtime[start:end] + r"""
    };
    update();
    return AuthoredAimCurrent(item,ctx);
}
static void setList(void* dst,int offset,void** entries,u32 count){
    field<void*>(dst,offset)=entries;field<void*>(dst,offset+4)=entries+count;
}
static void reset(){
    aim_mode_switch_state={};aim_switch_owner=false;lookups=0;
    alive=true;indexValue=-1;field<u8>(item,0x1cc)=1;
}
static int run(){
    field<void*>(item,0x1a4)=comp;comp[0]=0x8f6ca0;field<void*>(comp,4)=ctx;
    field<void*>(ctx,0x48)=factory;factory[0]=0x940c74;
    factory[1]=factory[2]=(u32)factory;
    root[0]=mode[0]=0x941610;root[12]=4;mode[12]=16;
    void* children[]={mode,&hip};void* branches[]={&sideBranch,&mainBranch};
    void* enter[]={normal};void* change[]={transition};
    setList(root,0x18,children,2);setList(mode,0x18,branches,2);
    setList(root,8,enter,1);setList(mode,8,change,1);
    WeaponProfile::Profile p={};WeaponProfile::Parser parser;
    const char text[]="Action.aim.side.in entry\n";
    if(!parser.Read(text,sizeof(text)-1,p))return 100;
    strcpy(p.weapon,"test");AmmoProfile::StoreProfile("source",p);
    int failures=0;
    reset();if(!poll()||!poll()||lookups!=2)failures|=1;
    reset();field<u8>(item,0x1cc)=0;
    if(poll()||lookups)failures|=2;
    field<u8>(item,0x1cc)=1;
    if(!poll()||!poll()||lookups!=2)failures|=4;
    reset();alive=false;
    if(poll()||lookups)failures|=8;
    alive=true;if(!poll())failures|=16;
    reset();indexValue=0;if(poll()||lookups)failures|=32;
    reset();mode[12]=8;
    if(poll()||poll()||lookups!=1)failures|=64;
    mode[12]=16;
    reset();field<void*>(ctx,0x48)=nullptr;
    if(poll()||lookups||aim_mode_switch_state.checked)failures|=1024;
    field<void*>(ctx,0x48)=factory;
    if(!poll())failures|=2048;
    reset();if(!poll())return 101;
    const auto& route=aim_mode_switch_state.authored;
    if(AuthoredAimPlay(route,root,normal,20,16,10000,1,1)!=side||
       AuthoredAimPlay(route,root,normal,16,20,10000,1,-1)!=side||
       AuthoredAimPlay(route,root,normal,4,0,10000,1,1)!=normal)failures|=128;
    AmmoProfile::StoreProfile("duplicate",p);
    if(poll())failures|=256;
    AmmoProfile::Remove("duplicate");
    if(!poll())failures|=512;
    return failures;
}
extern "C" void __stdcall Run(void*,void*,char*,int){
    auto* f=fopen("result.txt","w");fprintf(f,"%d",run());fclose(f);
}
"""


def capture_fixture():
    adapter = (CORE / 'EngineAdapter.h').read_text(encoding='utf-8-sig')
    frame = adapter[adapter.index('struct Frame {'):adapter.index('namespace EngineAdapter {')]
    capture = adapter[adapter.index('static void CaptureActionCore('):]
    return r"""
#include <cstdio>
#include "ActionCore.h"
using u32=unsigned;
using u8=unsigned char;
template<class T> static T field(void* p,int at){return *reinterpret_cast<T*>((u8*)p+at);}
namespace ActionCore {
""" + frame + r"""
namespace EngineAdapter {
static u32 actor=1,weapon=2;
static void build(ActionFacts& f,const InputSnapshot& s){
    f={};
    f.inputBlocked=s.blocked||!s.ring||!s.packet;
    if(!f.inputBlocked){f.actor=actor;f.weapon=weapon;}
}
}
}
static ActionCore::Frame ActionCoreFrame={1,sizeof(ActionCore::Frame)};
static ActionCore::Context action_core_context={};
static ActionCore::Trace ActionCoreTrace={};
static int inspect_source=1,inspect_default_source,melee_source,grenade_source;
static u32 now=10;
static u32 clock_ms(){return now;}
static bool shortcut_down(int* source){return *source!=0;}
static bool actorChanged,weaponChanged;
static bool ActionFrameIdentityScan(void*,void*,bool& actorChange,bool& weaponChange){
    actorChange=actorChanged;
    weaponChange=weaponChanged;
    actorChanged=weaponChanged=false;
    return actorChange||weaponChange;
}
""" + capture + r"""
static int run(){
    using namespace ActionCore;
    u32 ring[64]={},packet[70]={};
    ring[0x28/4]=1;
    packet[38]=0x3f800000u;
    packet[65]=1u<<6;
    CaptureActionCore(ring,packet);
    const auto& f=ActionCoreFrame;
    const u32 firstEpoch=f.facts.weaponEpoch;
    if(!down(f.input,38)||!f.input.reloadHeld||f.captures!=1)return 1;

    // A movement handler has already consumed crouch in the in-place packet.
    packet[38]=0;inspect_source=0;now=11;
    CaptureActionCore(ring,packet);
    if(!down(f.input,38)||f.captures!=1)return 2;

    // The weapon's native identity changes while the same packet is read again.
    EngineAdapter::weapon=3;weaponChanged=true;
    CaptureActionCore(ring,packet);
    if(f.captures!=2||f.facts.weaponEpoch==firstEpoch||f.facts.weapon!=3)return 3;
    if(!down(f.input,38)||!f.input.reloadHeld||f.input.now!=10)return 4;

    ++ring[0x28/4];
    CaptureActionCore(ring,packet);
    if(f.captures!=3||down(f.input,38)||f.input.reloadHeld||f.input.now!=11)return 5;

    // A separately observed native dive binding still requests a re-read.
    packet[38]=0x3f800000u;now=12;
    CaptureActionCore(ring,packet,true);
    if(f.captures!=4||!down(f.input,38)||f.input.now!=12)return 6;

    ring[0x38/4]=1;
    CaptureActionCore(ring,packet);
    if(!f.facts.inputBlocked||f.captures!=5||f.facts.weapon)return 7;
    return 0;
}
extern "C" void __stdcall Run(void*,void*,char*,int){
    auto* f=fopen("result.txt","w");fprintf(f,"%d",run());fclose(f);
}
"""


def check(name, body, scratch, env, compiler):
    with tempfile.TemporaryDirectory(dir=scratch, prefix='aim-input-') as tmp:
        folder = Path(tmp)
        (folder / 'check.cpp').write_text(body, encoding='utf-8')
        subprocess.run([compiler, '/nologo', '/LD', '/O2', '/MT', '/std:c++14', '/utf-8',
                        '/I' + str(CORE), 'check.cpp', '/Fe:check.dll', '/link', '/machine:x86',
                        '/NOIMPLIB', '/EXPORT:Run=_Run@16'],
                       cwd=folder, env=dict(env, TEMP=tmp, TMP=tmp), check=True)
        subprocess.run([Path(os.environ['WINDIR']) / 'SysWOW64/rundll32.exe',
                        str(folder / 'check.dll') + ',Run'], cwd=folder, check=True, timeout=30)
        score = int((folder / 'result.txt').read_text(encoding='ascii'))
        if score:
            raise AssertionError(f'{name} fixture failed: {score}')
        print(f'{name}: PASS')


def main():
    runtime = (CORE.parent / 'runtime.cpp').read_text(encoding='utf-8-sig')
    scratch = next((p / 'temp' for p in ROOT.parents if p.name == 'BF2NativeModifier'), ROOT / 'temp')
    scratch.mkdir(exist_ok=True)
    env, compiler = vc_environment()
    check('Authored aim admission', aim_fixture(runtime), scratch, env, compiler)
    check('Repeated input owner refresh', capture_fixture(), scratch, env, compiler)


if __name__ == '__main__':
    main()
