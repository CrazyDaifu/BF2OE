#pragma once
// The arm replacement owns only 1..53. An accessory that moves relative
// to mesh1 needs its original movement clip. Ignore unused slots, static
// placeholders and rigid followers. Test once per newly observed part.
static bool CrawlPartMoved(const LM& a,const LM& b){
 const LV shift=Sub(MP(a),MP(b));
 float trace=0;
 for(u32 i=0;i<3;++i)for(u32 j=0;j<3;++j)trace+=a.v[4*i+j]*b.v[4*i+j];
 // Above quantization and ordinary rigid jitter: 4 mm or 1 degree.
 return VD(shift,shift)>.004f*.004f||trace<2.9996954f;
}
static bool CrawlTrackPresent(const ClipSource& src,u32 bone){
 if(bone>src.maximum||((int)src.firstBone>0&&bone<src.firstBone))return false;
 const u32 index=((const unsigned short*)src.mapping)[bone];
 return index<src.count&&((const unsigned short*)src.ids)[index]==bone&&
        ((const CrawlCamera::Track*)src.tracks)[index].data;
}
static u32 CrawlMovingParts(const ClipSource& src,u32 parts){
 void* clip=(void*)src.animation;
 const u32 frames=src.format&0xffff;
 if(frames<2||!CrawlTrackPresent(src,54))return 0;
 LM inverseGun[5];u32 at[5];
 for(u32 i=0;i<5;++i){
  at[i]=((frames-1)*i+2)/4;
  LM gun;if(!GripAssetFrame(clip,54,at[i],gun))return 0;
  inverseGun[i]=Inverse(gun);
 }
 u32 moving=0;
 for(u32 k=0;k<15;++k){
  if(!(parts&(1u<<k))||!CrawlTrackPresent(src,55+k))continue;
  LM first;if(!GripAssetFrame(clip,55+k,0,first))continue;
  const LM relative=MM(first,inverseGun[0]);
  for(u32 i=1;i<5;++i){
   LM current;if(!GripAssetFrame(clip,55+k,at[i],current))break;
   if(CrawlPartMoved(first,current)&&CrawlPartMoved(relative,MM(current,inverseGun[i]))){
    moving|=1u<<k;break;
   }
  }
 }
 return moving;
}
static bool PreserveMovingParts(Clone& clone,u32 parts){
 if(clone.sourceState!=1)return true;
 const u32 unseen=parts&~clone.testedParts;
 if(unseen){
  for(u32 i=0;i<4;++i){
   if(i&&clone.sourceClips[i].animation==clone.sourceClips[0].animation)continue;
   if(clone.sourceState!=1)return true;
   clone.movingParts|=CrawlMovingParts(clone.sourceClips[i],unseen);
  }
  clone.testedParts|=unseen;
 }
 return clone.sourceState!=1||(parts&clone.movingParts)!=0;
}
