#define _start u13_reference_main
#include "round_ammo_runtime_u13.cpp"
#undef _start
extern "C" void _start(){
 RoundAmmoView v;unsigned out=0;
 const u32 cap[5]={10,10,5,10,12},mags[5]={7,6,8,11,11};
 for(u32 sample=0;sample<5;sample++){
  reset(cap[sample],cap[sample],mags[sample]);slot<u32>(temps,0x34)=mags[sample];
  slot<u8>(temps,0x41)=1;slot<u32>(temps,8)=sample==2?1:0; // real supplied template properties
  ck(RoundAmmoScope(ammo,v),"SV98/Shorty actual properties already admitted");
  ck(RoundAmmoHudReserve((u8*)weapon+0x170,out)&&out==cap[sample]*(mags[sample]-1),"real reserve rounds: SV98 60 or 50 / Shorty 35");
  ck(RoundAmmoHudCount((u8*)weapon+0x170,0)==out+1,"HUD count adapter subtract-one contract");
  magazines[0]=1;RuntimeConfig.mcxChamberEnabled=0;fill();
  ck(magazines[0]==cap[sample]&&reserve()==cap[sample]*(mags[sample]-2)+1,"partial tactical reload preserves total");
  unsigned after=reserve();fill();ck(reserve()==after,"duplicate actual fill does not convert twice");
  reset(cap[sample],cap[sample],mags[sample]);slot<u32>(temps,0x34)=mags[sample];slot<u32>(temps,0x3c)=1;
  ck(!RoundAmmoScope(ammo,v),"counterfactual per-shell reload stays native, no cap multiplier");
 }
 reset(9,8,37);slot<u32>(temps,0x34)=37;slot<u32>(temps,0x3c)=1;
 ck(!RoundAmmoScope(ammo,v),"Saiga actual reloadAmount1 is already a round-token model");
 ck(RoundAmmoHudCount((u8*)weapon+0x170,0)==37,"native count adapter displays36 spare tokens, never324");
 fill();ck(nativeFills==1&&magazines[0]==8&&slot<u32>(ammo,12)==(u32)(magazines+37),"token native fill receives control without converter debit; native callback mocked");
 ck(RoundAmmoSupply((u8*)ammo-16,0,3,false)==3&&nativeSupply==1,"token native supply receives unchanged request");
 print("U19_SAMPLE_AMMO_PASS checks=34; ordinary reserves=60,50,35,100,120; Saiga native token reserve=36\n");exitCode(0);
}
