#pragma once
#include "ActionInertia.h"
// History is local hierarchy evidence only. The active display lock owns it.
// Old identities are comparison values; only the current skeleton is read.
namespace DisplayHistory {
struct Key {
 void *actor,*weapon,*context,*skeleton,*pose,*defs;
 u32 actorEpoch,weaponEpoch,revision,mesh,count,thread;
};
struct Sample {
 Key key;
 u32 stamp,aimEpoch,action;
 void* instance;
 PoseMatrix shown,goal;
 ActionInertia::Tangent tangent;bool filtered;
};
struct History {
 Sample last;
 PoseMatrix previous;
 u32 interval;
 bool valid;
};
struct Pending {
 Sample next;
 PoseMatrix camera,mesh,raw,shownRoot;
 bool active,interrupted;
};
static History history={};
static Pending pending={};
static bool same(const Key& a,const Key& b){
 return a.actor==b.actor&&a.weapon==b.weapon&&a.context==b.context&&a.skeleton==b.skeleton&&
   a.pose==b.pose&&a.defs==b.defs&&a.actorEpoch==b.actorEpoch&&a.weaponEpoch==b.weaponEpoch&&
   a.revision==b.revision&&a.mesh==b.mesh&&a.count==b.count&&a.thread==b.thread;
}
static bool recent(const Key& key,u32 now,u32 aimEpoch){
 return !pending.interrupted&&history.valid&&same(history.last.key,key)&&
    history.last.aimEpoch==aimEpoch&&now-history.last.stamp<=100;
}
static void begin(){pending.active=pending.interrupted=false;}
static void interrupt(){pending.interrupted=true;history.valid=false;}
static void stage(const Key& key,u32 now,u32 aimEpoch,u32 action,void* instance,
                  const PoseMatrix& camera,const PoseMatrix& mesh,const PoseMatrix& raw,
                  const PoseMatrix& shownRoot,const PoseMatrix& shown,const PoseMatrix& goal,
                  const ActionInertia::Tangent& tangent={},bool filtered=false){
 if(pending.interrupted||pending.active){interrupt();return;}
 pending.next={key,now,aimEpoch,action,instance,shown,goal,tangent,filtered};
 pending.camera=camera;pending.mesh=mesh;pending.raw=raw;pending.shownRoot=shownRoot;
 pending.active=true;
}
static bool matches(void* sk,const PoseMatrix& root){
 const auto& k=pending.next.key;
 if(!sk||sk!=k.skeleton||field<void*>(sk,4)!=k.pose||field<void*>(sk,8)!=k.defs||
    field<u32>(sk,0x14)!=k.count||k.mesh>=k.count||k.mesh<2)return false;
 const auto* p=(const u8*)k.pose;
 return DisplayMatrixEqual(p+72,root)&&DisplayMatrixEqual(p,pending.camera)&&
        DisplayMatrixEqual(p+k.mesh*72,pending.mesh);
}
static void finish(void* sk,bool consumed){
 if(!pending.active){
  if(history.valid&&sk==history.last.key.skeleton)history.valid=false;
  return;
 }
 pending.active=false;
 if(!consumed||pending.interrupted||!matches(sk,pending.raw)){history.valid=false;return;}
 const auto& next=pending.next;
 const bool continuous=recent(next.key,next.stamp,next.aimEpoch)&&history.last.action==next.action&&
                       history.last.instance==next.instance;
 const u32 delta=next.stamp-history.last.stamp;
 if(continuous&&delta>=2&&delta<=80){
  history.previous=history.last.shown;history.interval=delta;
 }else history.interval=0;
 history.last=next;history.valid=true;
}
}
