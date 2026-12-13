static u8 holsterVtable[64];
static void observed(){DisplayPoseBegin(skel);GenericHolsterObserve(skel,actor,0x1234);DisplayPoseEnd(skel);}
int main(){
 slot<void*>(actor,0x288)=skel;slot<void*>(weapon,0)=holsterVtable;slot<void*>(holsterVtable,0xc)=(void*)&holsterQuery;
 slot<void*>(weapon,0x1a4)=ac;slot<u8>(weapon,0x1cc)=1;
 slot<void*>(ac,4)=ctx;slot<void*>(skel,4)=pose;slot<void*>(skel,8)=defs;slot<u32>(skel,0x14)=70;
 for(u32 b=0;b<70;b++){PoseMatrix m=PoseIdentity();for(u32 j=0;j<16;j++)slot<float>(pose,b*72+j*4)=m.a[j];}
 static const unsigned short parents[70]={65535,65535,1,2,3,4,5,6,7,8,9,10,7,12,13,14,7,16,17,18,7,20,21,22,7,24,25,26,1,28,29,30,31,32,33,34,35,36,33,38,39,40,33,42,43,44,33,46,47,48,33,50,51,52,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1};
 for(u32 b=0;b<70;b++){slot<u32>(defs,b*36)=b;slot<unsigned short>(defs,b*36+4)=(unsigned short)(b+100);slot<unsigned short>(defs,b*36+6)=parents[b];slot<u8>(pose,b*72+68)=255;slot<u8>(pose,b*72+69)=1;}
 ck(RootSkeletonProfile(skel),"production standard70 topology accepted");
 // No zoom, ammo, profile, projectile capability or authored trigger at all.
 for(u32 kind=0;kind<2;kind++){
  slot<u32>(ac,0)=kind?0x8f6ef8:0x8f6ca0;GenericHolsterClear();observed();
  ck(GenericHolsterEquipmentContext(weapon)==ctx,"both audited 1P component contexts accepted");
  ck(GenericHolsterBegin(actor,weapon,ctx),"non ADS equipment begins from observed frame");
  ck(!DefaultSideLive(),"holster never enables side aim");
  ck(generic_holster.duration==600,"default duration unchanged");
  for(u32 step=0;step<=6;step++){
   now+=100;DisplayPoseBegin(skel);DefaultSideDisplay(skel,actor,0x1234);DisplayPoseEnd(skel);
  }
  ck(GenericHolsterReady(),"both 1P component variants reach rendered endpoint");
  ck(near(slot<float>(pose,72+13*4),0),"render scope restores native root");
  GenericHolsterCancel();ck(generic_holster.stage==2,"cancel reverses presentation");
  now+=700;DisplayPoseBegin(skel);DefaultSideDisplay(skel,actor,0x1234);DisplayPoseEnd(skel);
  ck(!generic_holster.stage,"cancel returns to native pose");
 }
 slot<u32>(ac,0)=0x8f6ef8;observed();
 RuntimeConfig.genericHolsterEnabled=0;ck(!GenericHolsterBegin(actor,weapon,ctx),"user holster off respected");RuntimeConfig.genericHolsterEnabled=1;
 RuntimeConfig.equipmentLifecycle=0;ck(!GenericHolsterBegin(actor,weapon,ctx),"global lifecycle off respected");RuntimeConfig.equipmentLifecycle=1;
 gesture=true;ck(!GenericHolsterBegin(actor,weapon,ctx),"gesture owns presentation");gesture=false;
 SlideP1::state.mode=SlideP1::Active;ck(!GenericHolsterBegin(actor,weapon,ctx),"slide protected");SlideP1::state.mode=0;
 now+=201;ck(!GenericHolsterBegin(actor,weapon,ctx),"stale scene rejected");observed();
 slot<void*>(ac,4)=foreign;ck(!GenericHolsterBegin(actor,weapon,ctx),"context replacement rejected");slot<void*>(ac,4)=ctx;
 slot<u32>(ac,0)=0x123;ck(!GenericHolsterEquipmentContext(weapon),"unknown animation interface rejected");slot<u32>(ac,0)=0x8f6ef8;
 holsterLayout=false;ck(!GenericHolsterEquipmentContext(weapon),"unknown equipment layout rejected before components");holsterLayout=true;
 ck(!GenericHolsterEquipmentContext(0),"null item rejected");
 slot<u8>(weapon,0x1cc)=0;ck(!GenericHolsterBegin(actor,weapon,ctx),"inactive equipment rejected");slot<u8>(weapon,0x1cc)=1;
 observed();slot<float>(pose,54*72)=0;ck(!GenericHolsterBegin(actor,weapon,ctx),"invalid fallback matrix rejected");slot<float>(pose,54*72)=1;
 observed();RuntimeConfig.genericHolsterDurationMs=913;RuntimeConfig.genericHolsterLoweringMm=432;ck(GenericHolsterBegin(actor,weapon,ctx),"custom settings accepted");
 ck(generic_holster.duration==913&&near(generic_holster.settings.loweringMeters,.432f),"custom duration and transform captured unchanged");
 slot<void*>(ac,4)=foreign;ck(!GenericHolsterLive(),"live phase loses replaced context");slot<void*>(ac,4)=ctx;
 live=false;ck(!GenericHolsterLive(),"lost owner cannot render");live=true;GenericHolsterClear();
 slot<u32>(skel,0x14)=69;ck(!GenericHolsterBegin(actor,weapon,ctx),"unsupported hierarchy native fallback");slot<u32>(skel,0x14)=70;
 slot<unsigned short>(defs,54*36+6)=53;ck(!GenericHolsterBegin(actor,weapon,ctx),"wrong mesh parent rejected");slot<unsigned short>(defs,54*36+6)=1;
 slot<unsigned short>(defs,7*36+6)=4;slot<unsigned short>(defs,33*36+6)=30;ck(RootSkeletonProfile(skel),"accepted direct hand standard70 variant preserved");
 slot<u32>(ac,0)=0x8f6ca0;bundle(idle,idleHead,idleNode,idleAnimation);idleBundles[0]=idle;node(still,0x941cb0,idleBundles,0,0);
 PoseMatrix optical;ck(GenericHolsterCaptureLine(ctx,optical),"existing authored ADS line still available");
 observed();ck(GenericHolsterBegin(actor,weapon,ctx),"ADS equipped gun still begins");
 for(u32 j=0;j<16;j++)ck(near(optical.a[j],generic_holster.localLine.a[j]),"authored optical line preferred unchanged");
 GenericHolsterClear();
 std::printf("PASS equipment display: %u assertions\n",checks);return 0;
}
