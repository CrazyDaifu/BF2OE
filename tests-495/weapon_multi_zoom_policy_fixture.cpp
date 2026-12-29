#include <windows.h>
#include <cstdio>
#include <initializer_list>
#include "WeaponMultiZoomPolicy.h"

struct Checks {
 unsigned count=0;
 const char* failure=nullptr;
 void Verify(bool result,const char* name){
  if(result)++count;
  else if(!failure)failure=name;
 }
};

extern "C" void CALLBACK Run(HWND,HINSTANCE,LPSTR,int){
 using namespace bf2oe_weapon_zoom;
 Checks checks;
 checks.Verify(mode_allowed(0)&&mode_allowed(1),"mode allows stock toggle and hold aim");
 checks.Verify(!mode_allowed(2)&&!mode_allowed(3)&&!mode_allowed(0xffffffffu),"hybrid and unknown modes fail open");
 checks.Verify(DefaultKey==86&&KeyMinimum==8&&KeyMaximum==255,"default V virtual key and range");
 checks.Verify(WheelUpAction==60&&WheelDownAction==61,"native action ids for wheel up and down");
 checks.Verify(key_allowed(8,84)&&key_allowed(86,84)&&key_allowed(255,84),"configurable keys inside 8..255");
 checks.Verify(!key_allowed(7,84)&&!key_allowed(256,84)&&!key_allowed(0,84),"keys outside 8..255 rejected");
 checks.Verify(!key_allowed(86,86)&&!key_allowed(255,255)&&!key_allowed(84,84),"thermal toggle collision fails open");
 checks.Verify(!multi_level(0)&&!multi_level(1)&&!multi_level(2),"fewer than two ADS levels stay single");
 checks.Verify(multi_level(3)&&multi_level(4)&&multi_level(16),"two or more ADS levels are multi-level");
 checks.Verify(wheel_direction(60)==1&&wheel_direction(61)==-1,"wheel directions map to one step");
 checks.Verify(wheel_direction(0)==0&&wheel_direction(59)==0&&wheel_direction(62)==0&&wheel_direction(0xffffffffu)==0,"other actions are not consumed");
 checks.Verify(target_level(1,4,1)==2&&target_level(2,4,1)==3&&target_level(3,4,1)==3,"up clamps at the highest ADS level");
 checks.Verify(target_level(3,4,-1)==2&&target_level(2,4,-1)==1&&target_level(1,4,-1)==1,"down clamps at the first ADS level");
 checks.Verify(target_level(1,3,-1)==1&&target_level(2,3,1)==2,"count three has exactly two ADS levels");
 checks.Verify(target_level(0,4,1)==0&&target_level(0,4,-1)==0,"hip is never a wheel target");
 checks.Verify(target_level(4,4,1)==0&&target_level(4,4,-1)==0,"stale level outside the vector is rejected");
 checks.Verify(target_level(1,2,1)==0&&target_level(1,2,-1)==0,"single ADS level is a no-op");
 checks.Verify(target_level(1,1,1)==0&&target_level(1,0,1)==0,"missing or empty zoom vector is rejected");
 checks.Verify(target_level(2,4,0)==2,"zero direction keeps the current level");
 for(unsigned count=3;count<=8;++count){
  for(unsigned current=1;current<count;++current){
   for(int direction : {1,-1}){
    const unsigned target=target_level(current,count,direction);
    checks.Verify(target>=1&&target<count&&target!=0&&(target!=current||(direction>0?current+1==count:current==1)),
      "every wheel target stays inside the ADS range and clamps only at a boundary");
   }
  }
 }
 FILE* report=std::fopen("weapon-multi-zoom-fixture.txt","wb");
 if(!report)ExitProcess(2);
 std::fprintf(report,"%u\n%s\n",checks.count,checks.failure?checks.failure:"");
 std::fclose(report);
 if(checks.failure)ExitProcess(1);
}
