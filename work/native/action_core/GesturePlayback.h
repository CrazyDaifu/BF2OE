#pragma once
static u32 gesture_random=0,gesture_last[11];
static u32 GestureRandom(){
 u32 x=gesture_random;x^=x<<13;x^=x>>17;x^=x<<5;gesture_random=x;return x;
}
static void GestureRemember(u32 command,u32 id){
 if(command>=1&&command<=11)gesture_last[command-1]=id;
}
static u32 GestureSelectAsset(u32 command){
 if(command<1||command>11)return 0;
 const GesturePool& pool=GesturePools[command-1];
 if(!pool.count||pool.count>9)return 0;
 u32 choices[9],count=0;
 for(u32 i=0;i<pool.count;i++)
  if(pool.count==1||pool.assets[i]!=gesture_last[command-1])choices[count++]=pool.assets[i];
 if(count<2)return count?choices[0]:0;
 u32 limit=0xffffffffu-(0xffffffffu%count),r;
 do{r=GestureRandom();}while(r>=limit);
 return choices[r%count];
}
static GestureClip* GestureAcquire(u32 command,GestureClip* playing,GestureClip* queued,bool shortArm=false){
 if(command<1||command>11)return nullptr;
 ++RadialGestureDebug.resourceAttempts;
 void* file=GestureOpen();
 if(!file){RadialGestureDebug.resourceReason=4;return nullptr;}
 GestureClip* clip=nullptr;
 if(GestureEnsureIndex(file)){
  GesturePool& pool=GesturePools[command-1];pool.count=0;
  for(u32 digit=1;digit<=9;digit++){
   u32 id=(command-1)*9+digit;
   const auto& entry=gesture_entries[id-1];
   if(entry.present==1&&!(shortArm&&entry.shortIncompatible))pool.assets[pool.count++]=id;
  }
  // Only decode the chosen entry. A malformed custom variant cannot
  // suppress its valid siblings, including the last one if it is alone.
  while(pool.count){
   u32 id=GestureSelectAsset(command);
   if(!id)break;
   clip=GestureFetch(file,id,playing,queued);
   if(clip&&shortArm){
    // Retargeting reconstructs the wrist through all six authored bones.
    // A sparse clip remains usable on a standard arm.
    for(u32 bone=0;bone<6;bone++)if(!clip->GestureBafPresent(bone)){
     gesture_entries[id-1].shortIncompatible=true;
     clip=nullptr;break;
    }
   }
   if(clip)break;
   for(u32 i=0;i<pool.count;i++)if(pool.assets[i]==id){
    pool.assets[i]=pool.assets[--pool.count];break;
   }
  }
  RadialGestureDebug.resourceReason=clip?0:6;
 }else RadialGestureDebug.resourceReason=8;
 GestureClose(file);
 if(clip)++RadialGestureDebug.resourceReady;
 return clip;
}
