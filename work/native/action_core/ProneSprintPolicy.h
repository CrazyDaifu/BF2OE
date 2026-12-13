#pragma once
// One mode-resolved run intention owns one native rise -> sprint handoff. No timer retries.
namespace ProneSprint {
typedef unsigned int Word;
struct Facts {Word capture,actor,epoch,ring,run,pose,request,permitted,moving,posture,weaponEpoch,physicalRun;};
struct Gesture {
 Word capture,actor,epoch,ring,wasRun,wasPosture,initialized,phase,startPose,suppressed,weaponEpoch;
 bool step(const Facts& f){
  if(initialized&&capture==f.capture)return false;
  capture=f.capture;
  if(!initialized||actor!=f.actor||epoch!=f.epoch||ring!=f.ring||weaponEpoch!=f.weaponEpoch){
   initialized=1;actor=f.actor;epoch=f.epoch;ring=f.ring;wasRun=f.physicalRun;
   wasPosture=f.posture;weaponEpoch=f.weaponEpoch;phase=startPose=suppressed=0;return false;
  }
  bool edge=f.physicalRun&&!wasRun,newPosture=(f.posture&~wasPosture)!=0;
  wasRun=f.physicalRun;wasPosture=f.posture;
  if(!f.run){phase=startPose=suppressed=0;return false;}
  if(!f.permitted||newPosture){phase=startPose=suppressed=0;return false;}
  if(!phase&&edge&&f.pose==f.request&&(f.pose==1||f.pose==2)){
   phase=1;startPose=f.pose;suppressed=0;
  }
  if(!phase)return false;
  // A new native low-pose request must not be countermanded by the old hold.
  if((f.request!=0&&f.request!=startPose)||(f.pose!=0&&f.pose!=startPose)){
   phase=startPose=suppressed=0;return false;
  }
  if(phase>1&&!f.moving){phase=startPose=suppressed=0;return false;}
  if(phase==1&&f.moving){phase=2;return true;}
  if(phase==2&&f.pose==0&&f.request==0&&suppressed)phase=3;
  return false;
 }
 bool owns()const{return phase>=2;}
 bool waiting()const{return phase==2;}
};
}
