#pragma once
// Pure per-transaction timing arithmetic. It never writes native templates,
// animation assets, global time, ammunition, or sound objects.
namespace ReloadTiming {
typedef unsigned int Word;
struct Plan {float sourceSeconds,seconds,rate;Word ticks,commit;};
inline bool Duration(float value){return value>=.2f&&value<=60.0f;}
inline bool Build(float sourceSeconds,bool reusedFast,float fastSpeed,
                  Word nativeTicks,float nativeSeconds,Word nativeCommit,Plan& out,
                  float requestedSeconds=0.0f){
 if(!Duration(sourceSeconds)||!Duration(nativeSeconds)||
    !nativeTicks||nativeTicks>100000||nativeCommit>nativeTicks)return false;
 if(reusedFast&&!(fastSpeed>0&&fastSpeed<=3.4028234e38f))return false;
 const bool authored=requestedSeconds!=0.0f;
 const float selectedSeconds=authored?requestedSeconds:sourceSeconds;
 if(!(selectedSeconds>0.0f&&selectedSeconds<=60.0f))return false;
 float seconds=reusedFast?selectedSeconds/fastSpeed:selectedSeconds;
 // A .2 second nonempty clip can become shorter when fast reuse scales it.
 if(!(seconds>0&&seconds<=60))return false;
 double tickValue=(double)nativeTicks*(double)seconds/(double)nativeSeconds;
 // Authored durations share one quantized clock with mechanical and audio playback.
 if(authored&&tickValue<1.0)tickValue=1.0;
 if(!(tickValue>=1&&tickValue<=100000))return false;
 // Rounded values fit a signed int. Convert through it so
 // MSVC x86 uses its inline conversion, not the CRT __dtol3 unsigned helper.
 // This payload deliberately retains /NODEFAULTLIB; keep the bounds above.
 Word ticks=(Word)(int)(tickValue+.5);
 if(authored){
  const double tickSeconds=(double)nativeSeconds/nativeTicks;
  if(ticks*tickSeconds>60.0&&ticks>1)--ticks;
  seconds=(float)(ticks*tickSeconds);
 }
 Word commit=(Word)(int)((double)nativeCommit*ticks/nativeTicks+.5);
 if(authored&&nativeCommit&&!commit)commit=1;
 if(commit>ticks)commit=ticks;
 out.sourceSeconds=sourceSeconds;out.seconds=seconds;out.rate=sourceSeconds/seconds;out.ticks=ticks;out.commit=commit;
 return out.rate>0&&out.rate<=300.0f;
}
}
