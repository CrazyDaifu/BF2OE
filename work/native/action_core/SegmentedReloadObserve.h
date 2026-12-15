#pragma once
// Diagnostic candidate only. Writes exclusively to this bounded journal.
struct SegmentedReloadRow {
 u32 sequence,source,clock,actor,weapon,ammo,context,start,state,mag,reserve,end,commit,templ;
 u32 kind,ticks,secondsBits,phase18,phase20,fraction24,zoom,normalTrigger,normalBundle;
 u32 instance,instanceBundle,instanceTrigger,elapsedBits,weightBits,durationBits,instanceCount;
 u32 ammoFlags,stance,selector;
};
static_assert(sizeof(SegmentedReloadRow)==33*4,"segmented journal ABI");
struct SegmentedReloadJournalData {u32 magic,version,capacity,words;volatile u32 count,dropped;SegmentedReloadRow rows[1024];};
extern "C" SegmentedReloadJournalData SegmentedReloadJournal={0x35524753u,1,1024,33,0,0};
static volatile long segmentedObserveLock=0;
static SegmentedReloadRow segmentedLast={0};
static void SegmentedObserve(void* actor,void* weapon,void* ammo,u32 source,u32 start){
 if(!NativeRootReloadMode||!actor||!weapon||!ammo||!AdsReloadEnabledFor(weapon)||
    !RootOwnerBound(actor,weapon)||reload_ammo(weapon)!=ammo||field<void*>(ammo,0)!=engine<void*>(0x8f5420))return;
 void* templ=field<void*>(ammo,0x4c);if(!templ||field<u32>(templ,0x3c)!=1)return;
 void* ac=field<void*>(weapon,0x1a4);if(!ac||field<void*>(ac,0)!=engine<void*>(0x8f6ca0))return;
 void* context=field<void*>(ac,4);if(!context||field<u32>(actor,0x2b8)||!field<u8>(weapon,0x1cc))return;
 if(_InterlockedCompareExchange(&segmentedObserveLock,1,0)){++SegmentedReloadJournal.dropped;return;}
 SegmentedReloadRow r={0};r.source=source;r.actor=(u32)actor;r.weapon=(u32)weapon;r.ammo=(u32)ammo;r.context=(u32)context;r.start=start;
 r.state=field<u32>(ammo,0x3c);r.mag=field<u32>(ammo,0x34);r.reserve=field<u32>(ammo,0x38);r.end=field<u32>(ammo,0x20);r.commit=field<u32>(ammo,0x1c);r.templ=(u32)templ;
 r.kind=field<u32>(templ,0x3c);r.ticks=field<u32>(templ,0x10);r.secondsBits=field<u32>(templ,0xc);r.phase18=field<u32>(templ,0x18);r.phase20=field<u32>(templ,0x20);r.fraction24=field<u32>(templ,0x24);
 void* zoom=field<void*>(weapon,0x18c);r.zoom=zoom?field<u32>(zoom,0xc):0xffffffffu;r.ammoFlags=field<u32>(ammo,0x40);r.stance=field<u32>(actor,0x230);r.selector=field<u32>(actor,0x2b8);
 if(source==2&&segmentedLast.source==2&&r.actor==segmentedLast.actor&&r.weapon==segmentedLast.weapon&&r.ammo==segmentedLast.ammo&&r.context==segmentedLast.context&&r.state==segmentedLast.state&&r.mag==segmentedLast.mag&&r.end==segmentedLast.end&&r.commit==segmentedLast.commit&&r.zoom==segmentedLast.zoom&&r.ammoFlags==segmentedLast.ammoFlags){_InterlockedExchange(&segmentedObserveLock,0);return;}
 RootSegmentWindow cycle{};
 r.clock=clock_ms();void* trigger=RootResolveReload(context);void* container=RootReloadContainer(trigger,&cycle);
 r.normalTrigger=(u32)trigger;r.normalBundle=container?*(u32*)field<u32>(container,8):0;
 void* head=field<void*>(context,0x60);u32 count=field<u32>(context,0x64);r.instanceCount=count;
 if(head&&count<=128){void* node=field<void*>(head,0);for(u32 i=0;i<count&&node&&node!=head;i++){
   void* instance=field<void*>(node,8);node=field<void*>(node,0);if(!instance)continue;
   if(field<u32>(instance,8)==r.normalBundle&&r.normalBundle){
    r.instance=(u32)instance;r.instanceBundle=field<u32>(instance,8);r.instanceTrigger=field<u32>(instance,0xc);r.elapsedBits=field<u32>(instance,0x10);r.weightBits=field<u32>(instance,0x28);r.durationBits=field<u32>((void*)r.normalBundle,0x1c);break;
   }
 }}
 u32 n=SegmentedReloadJournal.count;if(n>=1024){++SegmentedReloadJournal.dropped;_InterlockedExchange(&segmentedObserveLock,0);return;}
 r.sequence=n+1;SegmentedReloadJournal.rows[n]=r;segmentedLast=r;
 _InterlockedExchange((volatile long*)&SegmentedReloadJournal.count,(long)(n+1));_InterlockedExchange(&segmentedObserveLock,0);
}
