#pragma once
// Narrow diagnostic only. No engine getter, resource sample, allocation or I/O.
// Sites:1 identity retirement(detail actor1/weapon2/component3),2 timer retirement,
// 3 completed visual tail,4 policy retirement,5 new acceptance,6 failed capture,
// 7 failed segmented dispatch,10 initial owner gate,11 selection gate,12 final tuple.
// 14 presentation tuple unavailable: receipt retained, original strict gates still deny writes.
struct RootOwnerRow {volatile u32 sequence;u32 clockMs,site,detail,actor,weapon,ammo,context,instance,start,end,began,zoomKeep,exiting,segmented,lastElapsedBits,actorProxy,actorId,weaponProxy,weaponId,component,ownerContext,cacheActor,cacheWeapon,cacheValid,cacheLevel,cacheLevelAt,cacheFromBits,seenActor,seenWeapon,seenEnd,seenState;};
struct RootOwnerTraceData {u32 magic,version,headerBytes,rowBytes,capacity;volatile u32 sequence,busy,dropped;RootOwnerRow rows[64];};
static_assert(sizeof(RootOwnerRow)==128,"Root owner row");
static_assert(sizeof(RootOwnerTraceData)==32+128*64,"Root owner journal");
extern "C" RootOwnerTraceData NativeRootOwnerDebug={0x314f524eu,1,32,128,64};
static void RootOwnerTrace(u32 site,u32 detail,void* seenActor,void* seenWeapon,u32 seenEnd,u32 seenState){
 if(!root_reload.actor)return;
 RootOwnerRow row={0};row.clockMs=clock_ms();row.site=site;row.detail=detail;
 row.actor=(u32)root_reload.actor;row.weapon=(u32)root_reload.weapon;row.ammo=(u32)root_reload.ammo;row.context=(u32)root_reload.context;
 row.instance=(u32)root_reload.instance;row.start=root_reload.start;row.end=root_reload.end;row.began=root_reload.began;
 row.zoomKeep=root_reload.zoomKeep;row.exiting=root_reload.exiting;row.segmented=root_reload.segmented;row.lastElapsedBits=*(u32*)&root_reload.lastElapsed;
 row.actorProxy=(u32)root_reload_owner.actor.proxy;row.actorId=root_reload_owner.actor.id;row.weaponProxy=(u32)root_reload_owner.weapon.proxy;row.weaponId=root_reload_owner.weapon.id;
 row.component=(u32)root_reload_owner.component;row.ownerContext=(u32)root_reload_owner.context;
 row.cacheActor=(u32)root_cache.actor;row.cacheWeapon=(u32)root_cache.weapon;row.cacheValid=root_cache.valid;row.cacheLevel=root_cache.level;row.cacheLevelAt=root_cache.levelAt;row.cacheFromBits=*(u32*)&root_cache.from;
 row.seenActor=(u32)seenActor;row.seenWeapon=(u32)seenWeapon;row.seenEnd=seenEnd;row.seenState=seenState;
 if(_InterlockedCompareExchange((volatile long*)&NativeRootOwnerDebug.busy,1,0)){_InterlockedIncrement((volatile long*)&NativeRootOwnerDebug.dropped);return;}
 // Repeated failed observations do not evict the first causal event. Retirement
 // sites always publish; repeated gate failures publish only when values change.
 static u32 last[7]={0};u32 key[7]={site,detail,row.actor,row.start,row.seenActor,row.seenWeapon,row.seenEnd};bool same=true;
 for(u32 i=0;i<7;i++)if(last[i]!=key[i])same=false;
 if(site>=10&&same){_InterlockedExchange((volatile long*)&NativeRootOwnerDebug.busy,0);return;}
 for(u32 i=0;i<7;i++)last[i]=key[i];
 u32 next=NativeRootOwnerDebug.sequence+1;if(!next)next=1;volatile RootOwnerRow& dest=NativeRootOwnerDebug.rows[(next-1)&63];dest.sequence=0;
 for(u32 i=1;i<32;i++)((volatile u32*)&dest)[i]=((const u32*)&row)[i];
 _InterlockedExchange((volatile long*)&dest.sequence,(long)next);_InterlockedExchange((volatile long*)&NativeRootOwnerDebug.sequence,(long)next);
 _InterlockedExchange((volatile long*)&NativeRootOwnerDebug.busy,0);
}
