"""Exercise the runtime's actual lens owner and firearm checks in an isolated x86 DLL."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tests-495"))
from test_default_side_crosshair import vc_environment

MOCK = r"""
#include <stdio.h>
using u8=unsigned char;
using u32=unsigned;
using PtrMethod=void* (__thiscall*)(void*);
using BoolMethod=bool (__thiscall*)(void*);
using IntMethod=u32 (__thiscall*)(void*);
struct Block { unsigned char b[1024]; };
static Block player,pvt,seat,other,svt,soldier,st,pt,tvt,weak,gun,gvt,fvt,comp;
static void *control=&seat,*owner=&player,*rider=&player,*zoom=comp.b+16;
static bool live=true,inside=true,swapSeat=false;
static u32 soldierId=1,pcoId=2,pcoInterface=3,weaponInterface=4;
template<class T> T& field(void* p,int off){return *(T*)((u8*)p+off);}
template<class T> T method(void* p,int off){return field<T>(field<void*>(p,0),off);}
static bool __fastcall valid(void*){if(swapSeat)control=&other;return true;}
template<class T> T engine(u32 va){
 switch(va){
 case 0x8ac530:return (T)&pvt;
 case 0x91c240:return (T)&soldierId;
 case 0x91c404:return (T)&pcoId;
 case 0x91c410:return (T)&pcoInterface;
 case 0x91c3dc:return (T)&weaponInterface;
 case 0x606830:return (T)valid;
 default:return (T)va;
 }
}
namespace LocalInfantryAccess {static void* currentLocalPlayer(){return &player;}}
namespace PlayerFovAccess {static bool validPlayerFovPath(void* p){return p==&player;}}
static void* inspect_weapon(void* a){return a==&soldier?&gun:nullptr;}
static void* __fastcall controlled(void*){return control;}
static bool __fastcall alive(void*){return live;}
static bool __fastcall camera(void*){return inside;}
static void* __fastcall view(void*){return &player;}
static u32 __fastcall kind(void* t){return t==&st?soldierId:pcoId;}
static void* __fastcall querySeat(void* s,void*,u32 id){return id==pcoInterface?s:nullptr;}
static void* __fastcall occupant(void*){return rider;}
static void* __fastcall queryGun(void*,void*,u32 id){return id==weaponInterface?gun.b+0x170:nullptr;}
static void* __fastcall gunOwner(void*){return owner;}
#include "selected.inc"
extern "C" void __stdcall Run(void*,void*,char*,int){
 FILE* out=fopen("result.txt","w");
 #define SET(b,k,v) field<void*>(&b,k)=(void*)(v)
 SET(player,0,&pvt);SET(player,0xcc,&weak);SET(weak,4,&soldier);
 SET(pvt,0x44,controlled);
 SET(pvt,0x68,alive);
 SET(pvt,0x184,camera);
 SET(pvt,0x17c,view);
 SET(st,0,&tvt);SET(pt,0,&tvt);
 SET(tvt,0x10,kind);
 SET(soldier,0x14,&st);SET(seat,0x14,&pt);SET(seat,0,&svt);
 SET(svt,0xc,querySeat);
 SET(svt,0x10,occupant);
 pt.b[0x3ff]=1;other=seat;
 SET(gun,0,&gvt);SET(gun,0x170,&fvt);gun.b[0x1cc]=1;
 SET(gvt,0xc,queryGun);
 SET(fvt,0x64,gunOwner);
 SET(gun,0x18c,zoom);SET(comp,0xc,&gun);SET(comp,16,0x8f58f8);SET(comp,0x30,&st);
 field<u32>(zoom,12)=1;
 #define CHECK(expected) if(BF2OELensMVPAdsActive()!=(expected))fprintf(out,"line %d failed\n",__LINE__)
 CHECK(1);
 pt.b[0x3ff]=0;CHECK(0);pt.b[0x3ff]=1;
 rider=nullptr;CHECK(0);rider=&player;
 owner=nullptr;CHECK(0);owner=&player;
 inside=false;CHECK(0);inside=true;
 live=false;CHECK(0);live=true;
 player.b[0x8c]=1;CHECK(0);player.b[0x8c]=0;
 player.b[0x8d]=1;CHECK(0);player.b[0x8d]=0;
 soldier.b[4]=32;CHECK(0);soldier.b[4]=0;
 SET(weak,4,&seat);CHECK(0);SET(weak,4,&soldier);
 gun.b[0x1cc]=0;CHECK(0);gun.b[0x1cc]=1;
 field<u32>(zoom,12)=0;CHECK(0);
 void *w=0,*z=0;
 if(!LensSelectedContext(&soldier,&player,w,z,false))fprintf(out,"hip preparation failed\n");
 field<u32>(zoom,12)=1;
 swapSeat=true;CHECK(0);swapSeat=false;CHECK(1);
 SET(player,0xcc,nullptr);CHECK(0);
 control=&soldier;CHECK(1);
 control=nullptr;CHECK(0);
 fclose(out);
}
"""


def run():
    src = (ROOT / "work/native/runtime.cpp").read_text(encoding="utf-8-sig")
    start = src.index("static void* LensActorFor(")
    end = src.index('#include "action_core/WeaponTemplateName.h"', start)
    env, cl = vc_environment()
    temp = ROOT.parents[3] / "temp" if ROOT.parent.name == "BF2OE-5.2.0" else ROOT / "temp"
    temp.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=temp) as td:
        d = Path(td)
        env.update(TMP=td, TEMP=td)
        (d / "selected.inc").write_text(src[start:end], encoding="utf-8")
        (d / "test.cpp").write_text(MOCK, encoding="utf-8")
        subprocess.run([cl, "/nologo", "/LD", "/MT", "/O2", "/utf-8", "test.cpp",
                        "/link", "/EXPORT:Run=_Run@16"], cwd=d, env=env, check=True)
        subprocess.run([Path(os.environ["WINDIR"]) / "SysWOW64/rundll32.exe",
                        str(d / "test.dll") + ",Run"], cwd=d, env=env, check=True, timeout=20)
        errors = (d / "result.txt").read_text()
        assert not errors, errors
        print("lens passenger ownership passed")


if __name__ == "__main__":
    run()
