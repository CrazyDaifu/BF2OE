#!/usr/bin/env python3
"""Production switch/owner/maintenance regression; mapped native boundaries only."""
from pathlib import Path
import importlib.util,subprocess,tempfile
HERE=Path(__file__).resolve().parent;ROOT=HERE.parent
spec=importlib.util.spec_from_file_location('integration',ROOT/'customkit-validation/traveler-runtime-fix/test_traveler_holster_integration.py');m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)
s,_=m.generate(m.TRAVELER,m.EQUIPMENT,True)
# Audited component fixture layouts and explicit short-object access trap.
s=s.replace('template<class T>static T field(void* p,int offset){', 'static U shortFire=0;static unsigned shortFireForbiddenReads=0;\ntemplate<class T>static T field(void* p,int offset){if(shortFire&&(U)p==shortFire&&offset!=0){++shortFireForbiddenReads;check(false,"unknown short fire read beyond vtable");}')
# This seam isolates switch/lifetime control from presentation; real context
# validation and draw/cancel are separately compiled in run_display.py.
s=s.replace('int main(){','int previous_cases(){',1)
s+='''
int main(){
 previous_cases();
 for(U selected=1;selected<=8;++selected)for(bool hasFire:{false,true}){
  label="generic equipment switch";auto p=fresh(selected,3);U source=p.items[selected];
  if(!hasFire)cell(source,0x184)=0;
  U target=selected==1?4:1;queuePending(p,target);
  check(equipment_lifecycle.holster.generic==1,"every inventory position uses same display route");
  EquipmentMaintain(0);
  check(TravelerSelected(p.ticket.actor,p.items[target]),"same native commit selects target with or without fire component");
 }
 for(U fireType:std::vector<U>{0x8f4fb0,0x8f52a0,0x8f7c98})for(U phase=1;phase<=5;++phase){
  label="native fire strike throw protected";auto p=fresh(4,3);cell(field(p.items[4],0x184),0x120)=phase;cell(field(p.items[4],0x184),0)=fireType;
  check(!EquipmentSwitchDefer((void*)(p.ticket.actor+0x15c),(void*)p.items[1],1,0),"active mechanical fire phase remains native");
  check(!genericBegins,"blocked operation never begins display");
 }
 for(U fireType:std::vector<U>{0x8f4fb0,0x8f52a0,0x8f7c98}){
  label="known fire layout idle";auto p=fresh(4,3);cell(field(p.items[4],0x184),0)=fireType;queuePending(p,1);
 }
 label="unknown short component native";{auto p=fresh(4,3);shortFire=0x700000;cell(p.items[4],0x184)=shortFire;cell(shortFire,0)=0x123456;
 check(!EquipmentSwitchDefer((void*)(p.ticket.actor+0x15c),(void*)p.items[1],1,0),"unknown short component not deferred");check(!genericBegins&&!shortFireForbiddenReads,"unknown component reads only vtable and never starts display");shortFire=0;}
 label="foreign component owner native";{auto p=fresh(4,3);cell(field(p.items[4],0x184),-4)=p.items[1];
 check(!EquipmentSwitchDefer((void*)(p.ticket.actor+0x15c),(void*)p.items[1],1,0),"foreign fire owner rejected");}
 label="inactive equipment native";{auto p=fresh(4,3);active[p.items[4]]=0;
 check(!EquipmentSwitchDefer((void*)(p.ticket.actor+0x15c),(void*)p.items[1],1,0),"missing context never defers");}
 std::printf("PASS all-equipment switch plus existing lifecycle: %u assertions across %u cases\\n",assertions,scenarios);
}
'''
with tempfile.TemporaryDirectory(prefix='holster-equipment-switch-') as td:
 p=Path(td)/'fixture.cpp';p.write_text(s);exe=p.with_suffix('')
 r=subprocess.run(['g++','-std=c++17','-O0','-Wno-return-type',str(p),'-o',str(exe)],capture_output=True,text=True);(HERE/'switch_compile.log').write_text(r.stdout+r.stderr)
 if r.returncode:print(r.stderr);raise SystemExit(r.returncode)
 r=subprocess.run([str(exe)],capture_output=True,text=True);print(r.stdout,end='');(HERE/'switch_result.log').write_text(r.stdout+r.stderr);assert r.returncode==0,(r.returncode,r.stderr)
