// Reuse the existing 32-bit engine fixture, not native game code.
#define ROUND_AMMO_FAST_RECEIPT_TEST
#define _start ordinary_fixture_start
#include "round_ammo_runtime_u13.cpp"
#undef _start
static void beginFast(u32 cap=30,u32 rounds=7,u32 count=3,bool chamber=true){
 reset(cap,rounds,count);zero(&fastReceipt,sizeof(fastReceipt));
 RuntimeConfig.mcxChamberEnabled=chamber?1:0;
 fastReceipt.actor=actor;fastReceipt.weapon=weapon;fastReceipt.ammo=ammo;
 fastReceipt.start=100;fastReceipt.commit=120;fastReceipt.end=130;
 fastReceipt.accepted=fastReceipt.applied=fastReceipt.fast=true;
 slot<u32>(ammo,0x3c)=3;slot<u32>(ammo,0x1c)=120;slot<u32>(ammo,0x20)=130;tick=120;
}
static unsigned allRounds(){return magazines[0]+reserve();}
static void expectedOrdinary(const char* reason){fill();ck(magazines[0]==31&&reserve()==36&&allRounds()==67,reason);}
extern "C" void _start(){
 RoundAmmoView view;
 beginFast();ck(RoundAmmoScope(ammo,view)&&RoundAmmoFastCommit(view),"accepted fast receipt eligible at mechanical fill");
 ck(allRounds()==67,"receipt acceptance alone never debits");fill();
 ck(magazines[0]==31&&reserve()==30&&allRounds()==61,"fast discards six magazine rounds but holds one chamber");
 fill();fill();ck(allRounds()==61&&reserve()==30,"duplicate callback never double-discards or duplicates reserve");
 fastReceipt.accepted=false;fill();ck(allRounds()==61,"post-fill interruption never refunds discarded magazine");
 beginFast(30,7,3,false);fill();ck(magazines[0]==30&&reserve()==30&&allRounds()==60,"disabled chamber discards all seven old rounds");
 beginFast(30,1,2);fill();ck(magazines[0]==31&&reserve()==0&&allRounds()==31,"only chambered round survives full replacement");
 beginFast(30,30,2);fill();ck(magazines[0]==31&&reserve()==0&&allRounds()==31,"full magazine tactical fast keeps chamber not thirty rounds");
 beginFast(30,0,2);fill();ck(magazines[0]==30&&reserve()==0&&allRounds()==30,"empty fast reload gives no extra chamber");
 beginFast(30,7,3);magazines[1]=2;magazines[2]=2;fill();ck(magazines[0]==5&&reserve()==0&&allRounds()==5,"partial reserve fast fills only four plus held chamber");
 beginFast(30,7,3,false);magazines[1]=2;magazines[2]=2;fill();ck(magazines[0]==4&&reserve()==0,"partial reserve without chamber never creates rounds");
 beginFast(30,0,2);magazines[1]=4;fill();ck(magazines[0]==4&&reserve()==0,"empty fast with partial reserve");
 beginFast(30,7,1);fill();ck(magazines[0]==7&&reserve()==0,"no reserve means no replacement and no discard");
 beginFast(3,2,2);fill();ck(magazines[0]==3&&reserve()==0,"threshold three excludes chamber retention");
 beginFast(4,2,2);fill();ck(magazines[0]==5&&reserve()==0,"capacity above threshold retains exactly one chamber");
 beginFast();fastReceipt.fast=false;expectedOrdinary("ordinary receipt conserves every current round");
 beginFast();fastReceipt.accepted=false;expectedOrdinary("unaccepted fast key gesture cannot discard");
 beginFast();fastReceipt.applied=false;expectedOrdinary("failed playback or native fallback cannot discard");
 beginFast();fastReceipt.fast=false;fastReceipt.fast=true;fill();ck(magazines[0]==31&&reserve()==30,"normal resource explicitly upgraded to accepted fast discards");
 beginFast();tick=119;expectedOrdinary("callback before proven fast commit cannot discard");
 beginFast();tick=131;expectedOrdinary("callback after receipt end cannot discard");
 beginFast();slot<u32>(ammo,0x1c)=121;expectedOrdinary("changed native commit clock cannot reuse stale fast receipt");
 beginFast();slot<u32>(ammo,0x20)=131;expectedOrdinary("changed native end clock cannot reuse stale fast receipt");
 beginFast();slot<u32>(ammo,0x3c)=0;expectedOrdinary("canceled reload cannot discard from stale receipt");
 beginFast();fastReceipt.start=0;fastReceipt.end=100001;expectedOrdinary("malformed oversized transaction rejected");
 beginFast();fastReceipt.commit=140;slot<u32>(ammo,0x1c)=140;expectedOrdinary("commit later than end rejected");
 beginFast();owner=false;expectedOrdinary("invalid identity generation cannot discard");
 beginFast();alive=false;fill();ck(magazines[0]==30&&reserve()==37&&allRounds()==67,"death invalidates discard and existing chamber scope");
 beginFast();actor=0;fill();ck(magazines[0]==30&&reserve()==37&&allRounds()==67,"BOT ordinary round-count behavior unchanged");
 beginFast();fastReceipt.weapon=otherWeapon;expectedOrdinary("weapon exchange rejects old fast receipt");
 beginFast();fastReceipt.actor=otherActor;expectedOrdinary("actor exchange rejects old fast receipt");
 beginFast();fastReceipt.ammo=otherAmmo;expectedOrdinary("ammo replacement rejects old fast receipt");
 beginFast();slot<u8>(weapon,0x1cc)=0;fill();ck(allRounds()==67&&reserve()==37,"inactive weapon cannot discard");
 beginFast();RuntimeConfig.handheldAmmoCountingMode=0;fill();ck(nativeFills==1&&magazines[0]==7&&reserve()==60,"explicit native mode remains native");
 beginFast();gameMode="gpm_cq";fill();ck(nativeFills==0&&magazines[0]==31&&reserve()==30,"conquest uses the accepted fast receipt");
 beginFast();slot<u32>(temps,0x3c)=1;fill();ck(nativeFills==1&&magazines[0]==7&&reserve()==60,"special reloadAmount one remains native");
 beginFast();slot<int>(temps,0x34)=-1;fill();ck(nativeFills==1&&magazines[0]==7&&reserve()==60,"infinite magazines remain native");
 beginFast();slot<void*>(ammo,0x48)=(void*)42;fill();ck(nativeFills==1&&magazines[0]==7&&reserve()==60,"shared ammo source remains native");
 beginFast();slot<void*>(weapon,0x28)=0;fill();ck(nativeFills==1&&magazines[0]==7,"dropped weapon not modified");
 beginFast();for(u32 i=0;i<20;++i){bool allowed=false;ck(RoundAmmoTryCanReload((u8*)ammo-16,allowed)&&allowed,"read-only fast admission");}
 ck(allRounds()==67&&magazines[0]==7,"cancel before fill including visual drop leaves ledger unchanged");
 // A new accepted fast transaction on the same object may legitimately debit
 // its own magazine once; the old receipt cannot debit it a second time.
 fill();magazines[0]-=5;slot<u8>(ammos,0x50)=0;slot<u32>(ammo,0x1c)=220;slot<u32>(ammo,0x20)=230;tick=220;
 ck(RoundAmmoScope(ammo,view)&&!RoundAmmoFastCommit(view),"old receipt does not match reentry clocks");
 fastReceipt.start=200;fastReceipt.commit=220;fastReceipt.end=230;fill();
 ck(magazines[0]==31&&reserve()==0&&allRounds()==31,"new accepted transaction discards twenty-five and uses final spare");
 fill();ck(allRounds()==31,"new transaction duplicate callback remains inert");
 beginFast();fastReceipt.start=0xfffffff0u;fastReceipt.commit=4;fastReceipt.end=14;slot<u32>(ammo,0x1c)=4;slot<u32>(ammo,0x20)=14;tick=4;
 fill();ck(magazines[0]==31&&reserve()==30,"bounded elapsed arithmetic supports clock wrap");
 beginFast();fastReceipt.start=0xffffffe2u;fastReceipt.commit=0xfffffff6u;fastReceipt.end=0;slot<u32>(ammo,0x1c)=0xfffffff6u;slot<u32>(ammo,0x20)=0;tick=0xfffffff6u;
 fill();ck(magazines[0]==31&&reserve()==30,"valid wrapped end zero is not a missing receipt");
 print("U19_ROUND_AMMO_FAST_RUNTIME_PASS checks=");char digits[16];u32 n=checks,i=0;do{digits[i++]=(char)('0'+n%10);n/=10;}while(n);while(i){char c[2]={digits[--i],0};print(c);}print("\n");exitCode(0);
}
