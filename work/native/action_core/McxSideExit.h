#pragma once
struct McxSideExitDebugData {volatile u32 requests,mapped,denied,bundle,startBits,rateBits;};
extern "C" McxSideExitDebugData McxSideExitDebug={0};
static bool McxSingleAimBundleReady(void* bundle){
 if(!bundle||field<u8>(bundle,0x28)||field<u8>(bundle,0x29)||field<u8>(bundle,0x2b)||field<u8>(bundle,0x2d))return false;
 float seconds=field<float>(bundle,0x1c);
 return seconds>0&&seconds<2&&RootSingleAnimation(bundle);
}
static bool McxModeForwardReady(void* bundle){
 return McxSingleAimBundleReady(bundle)&&!field<u8>(bundle,0x2c);
}
static bool McxSharedModeTransitionReady(void* forward,void* reverse){
 if(!McxModeForwardReady(forward)||!McxSingleAimBundleReady(reverse)||!field<u8>(reverse,0x2c)||
    field<float>(forward,0x1c)!=field<float>(reverse,0x1c))return false;
 return RootSingleAnimation(forward)==RootSingleAnimation(reverse);
}
struct McxModePlay {void* bundle;float start,rate;};
static McxModePlay McxModeSelectPlay(void* forward,void* reverse,bool entering){
 if(!McxModeForwardReady(forward))return {0,0,0};
 if(entering)return {forward,-1.0f,1.0f};
 // The built-in reverse wrapper preserves its fade when it shares this exact
 // clip and clock. An independently authored forward clip reverses itself.
 if(McxSharedModeTransitionReady(forward,reverse))return {reverse,-1.0f,1.0f};
 return {forward,1.0f,-1.0f};
}
static bool McxModeProgress(void* bundle,float time,float rate,bool backwards,float& progress,
                            float expectedRate=0.0f,float finalStep=0.0f){
 const float length=field<float>(bundle,0x1c);
 const bool retimed=expectedRate!=0.0f;
 if(retimed&&rate!=expectedRate)return false;
 if(backwards){
  if(!(rate<0.0f&&(retimed||rate==-1.0f)&&time>=0&&time<=length))return false;
  progress=length-time;
 }else{
  // A finite forward clip can retire in the first step with a cursor beyond
  // its source length. Only the retiring native update supplies that step.
  const float end=retimed?(finalStep>0.0f?length+rate*finalStep+.0001f:length):length+1.0f;
  if(!(rate>0&&(retimed||rate<=10)&&time>=0&&time<=end))return false;
  progress=retimed&&time>length?length:time;
 }
 return true;
}
static bool McxModeEnded(void* bundle,float progress,bool backwards,bool retimed=false){
 const float length=field<float>(bundle,0x1c),fade=field<float>(bundle,0x24);
 return progress>=length||(!retimed&&!backwards&&fade>=0&&fade<length&&progress>length-fade);
}
static bool McxSideExitSelect(void* context,void* trigger,void*& bundle,u32 priority,float start,float speed,
                              WeaponProfile::ActionPlayback& playback){
 if(!context||!trigger||!bundle||priority!=10000||start!=1.0f||(speed!=1.0f&&speed!=-1.0f))return false;
 if(trigger!=aim_mode_switch_state.root||!mcx_live(context))return false;
 const bool entering=speed==1.0f;
 const u32 mask=field<u32>(context,8),old=field<u32>(context,0xc);
 if(!(mask&16)||bundle!=mcx_named(context,"ac_aim_enter_side"))return false;
 if(!entering)++McxSideExitDebug.requests;
 if(((mask&4)!=0)!=entering||((old&4)!=0)==entering||mcx_m3.stage){++McxSideExitDebug.denied;return false;}
 const u32 variant=mcx_variant(context);
 const char* enterName=variant?"ac_MCX_balanced_enter_side_alt":"ac_MCX_balanced_enter_side_base";
 void* selected=McxProfileBundle(context,WeaponProfile::SideIn,variant,enterName);
 if(McxModeForwardReady(selected)){
  playback=WeaponProfilePlayback(context,WeaponProfile::SideIn);
  bundle=selected;++McxSideExitDebug.mapped;McxSideExitDebug.bundle=(u32)selected;
 }else{
  ++McxSideExitDebug.denied;
 }
 // Both sides share the main entry clock. The native root supplies direction.
 if(aim_mode_switch_state.context==context&&aim_mode_switch_state.enterNormal)
  playback.seconds=field<float>(aim_mode_switch_state.enterNormal,0x1c);
 McxSideExitDebug.startBits=*(u32*)&start;McxSideExitDebug.rateBits=*(u32*)&speed;return true;
}
