#include "unlock_notice_motion.hpp"
// Only the window dispatcher touches HUD objects. Published progression events
// contain scalars; template/HUD strings are copied from this round before use.
typedef U (__stdcall* UnlockNoticeSetTimer)(U,U,U,U);
typedef int (__stdcall* UnlockNoticeKillTimer)(U,U);
typedef U (__stdcall* UnlockNoticeTicks)();
static UnlockNoticeSetTimer SetUnlockNoticeTimer=0;
static UnlockNoticeKillTimer KillUnlockNoticeTimer=0;
static UnlockNoticeTicks ReadUnlockNoticeTicks=0;
static const U UnlockNoticeMessage=0x83a1,UnlockNoticeTimerId=0x42554634;
static U UnlockNoticeDuration=3500,UnlockNoticeHudSerial=1;
static const U UnlockNoticeFadeInMs=180,UnlockNoticeFadeOutMs=240,UnlockNoticeFrameMs=20;
static U UnlockNoticeAnimationStart=0,UnlockNoticeAlpha=1001;
static bool UnlockNoticeSoundEnabled=true,UnlockNoticeMotionEnabled=false;
static U UnlockNoticeIconX=0,UnlockNoticeIconY=0,UnlockNoticeIconWidth=1,UnlockNoticeIconHeight=1,UnlockNoticeIconStrength=1000;
static UnlockNoticeMotion::Rectangle UnlockNoticeLastIcon={0,0,0,0};
static U UnlockNoticeBackground=0x111a20,UnlockNoticeBackgroundOpacity=0,UnlockNoticeAccent=0x88c878,UnlockNoticeText=0xf2f5f2,UnlockNoticeTextOpacity=100;
// The color setter updates each existing child ColorEffect. A parent color
// would be overwritten by these effects, so preserve each authored RGB/alpha.
static U UnlockNoticeEase(U value){return (value*value*(3000u-2u*value)+500000u)/1000000u;}
static U UnlockNoticeEnvelope(U elapsed,U duration){
 if(elapsed>=duration)return 0;
 if(elapsed<UnlockNoticeFadeInMs)return UnlockNoticeEase(elapsed*1000u/UnlockNoticeFadeInMs);
 U remaining=duration-elapsed;if(remaining<UnlockNoticeFadeOutMs)return UnlockNoticeEase(remaining*1000u/UnlockNoticeFadeOutMs);
 return 1000;
}
static U UnlockNoticeNextFrame(U elapsed){
 if(elapsed>=UnlockNoticeDuration)return 1;
 if(UnlockNoticeMotionEnabled&&elapsed<UnlockNoticeMotion::EndMs){U delay=UnlockNoticeMotion::EndMs-elapsed;return delay<UnlockNoticeFrameMs?delay:UnlockNoticeFrameMs;}
 U boundary=elapsed<UnlockNoticeFadeInMs?UnlockNoticeFadeInMs:elapsed<UnlockNoticeDuration-UnlockNoticeFadeOutMs?UnlockNoticeDuration-UnlockNoticeFadeOutMs:UnlockNoticeDuration;
 U delay=boundary-elapsed;if(elapsed<UnlockNoticeFadeInMs||elapsed>=UnlockNoticeDuration-UnlockNoticeFadeOutMs){if(delay>UnlockNoticeFrameMs)delay=UnlockNoticeFrameMs;}return delay;
}
static bool UnlockNoticeHudHeader=false,UnlockNoticeBusy=false,UnlockNoticeShown=false,UnlockNoticeHasRange=false;
static U UnlockNoticeShownLevel=0;
static U UnlockNoticeWindow=0,UnlockNoticeGeneration=0,UnlockNoticeSerial=0;
static U UnlockNoticeTimerWindow=0,UnlockNoticeTimerStart=0,UnlockNoticeTimerDelay=0;
static ProgressionNotice UnlockNoticeRange={};
static char UnlockNoticeAfter[64]={};
static volatile long UnlockNoticeWakePending=0;
struct UnlockNoticeStats {U magic,version,posted,dispatched,shown,hidden,missingIcon,missingName,uiErrors,stale,apiErrors,skipped,lastEpoch,lastLevel;};
extern "C" {__declspec(dllexport) UnlockNoticeStats CustomKitP349UnlockNoticeTrace={0x344e5543,1};}

static void playLoadoutNotice(){
 if(!UnlockNoticeSoundEnabled)return;
 static U last=0;
 if(ReadUnlockNoticeTicks){
  U now=ReadUnlockNoticeTicks();if(last&&now-last<300)return;last=now;
 }
 if(!uiLine("sound.playSound unlockPress"))++CustomKitP349UnlockNoticeTrace.apiErrors;
}
static void NotifyProgressionUi(){
 _InterlockedExchange(&UnlockNoticeWakePending,1);resolveExtraApis();
 U hwnd=GameWindow;if(hwnd&&PostWindow){if(PostWindow(hwnd,UnlockNoticeMessage,Progression.epoch,CustomKitP349ExternalTrace.generation))++CustomKitP349UnlockNoticeTrace.posted;else ++CustomKitP349UnlockNoticeTrace.apiErrors;}
}
static void BeginUnlockNoticeHud(){UnlockNoticeHudHeader=false;UnlockNoticeMotionEnabled=false;UnlockNoticeLastIcon.width=0;++UnlockNoticeHudSerial;if(!UnlockNoticeHudSerial)++UnlockNoticeHudSerial;NotifyProgressionUi();}
static bool HandleUnlockNoticeCommand(const char* text){
 if(!unlockPolicyPrefix(text,"__ckxp_notice_"))return false;
 if(!UnlockPolicyBuilding)return true;
 if(unlockPolicyPrefix(text,"__ckxp_notice_motion_")){
  const char* at=text+21;U x=0,y=0,width=0,height=0,strength=1000;
  if(UnlockNoticeMotionEnabled||UnlockNoticeHudHeader||!unlockPolicyNumber(at,800,'_',&x)||!unlockPolicyNumber(at,600,'_',&y)||!unlockPolicyNumber(at,240,'_',&width)||!unlockPolicyNumber(at,120,'_',&height)||!unlockPolicyNumber(at,1000,0,&strength)||!width||!height||x+width>800||y+height>600){UnlockPolicyFailed=true;return true;}
  UnlockNoticeIconX=x;UnlockNoticeIconY=y;UnlockNoticeIconWidth=width;UnlockNoticeIconHeight=height;UnlockNoticeIconStrength=strength;UnlockNoticeMotionEnabled=true;return true;
 }
 const char* at=text+14;U duration=0,bg=0x111a20,bgAlpha=0,accent=0x88c878,ink=0xf2f5f2,inkAlpha=100,sound=1;
 const char* end=at;while(*end>='0'&&*end<='9')++end;bool styled=*end=='_';
 if(UnlockNoticeHudHeader||!unlockPolicyNumber(at,15000,styled?'_':0,&duration)||duration<1000){UnlockPolicyFailed=true;return true;}
 if(styled){
  if(!unlockPolicyNumber(at,0xffffff,'_',&bg)||!unlockPolicyNumber(at,100,'_',&bgAlpha)||!unlockPolicyNumber(at,0xffffff,'_',&accent)||!unlockPolicyNumber(at,0xffffff,'_',&ink)){UnlockPolicyFailed=true;return true;}
  end=at;while(*end>='0'&&*end<='9')++end;bool withSound=*end=='_';
  if(!unlockPolicyNumber(at,100,withSound?'_':0,&inkAlpha)||(withSound&&(!unlockPolicyNumber(at,9,0,&sound)||sound>1))){UnlockPolicyFailed=true;return true;}
 }
 UnlockNoticeDuration=duration;UnlockNoticeBackground=bg;UnlockNoticeBackgroundOpacity=bgAlpha;UnlockNoticeAccent=accent;UnlockNoticeText=ink;UnlockNoticeTextOpacity=inkAlpha;UnlockNoticeSoundEnabled=sound!=0;UnlockNoticeHudHeader=true;return true;
}
static void SealUnlockNoticeHud(){if(!UnlockNoticeHudHeader)UnlockPolicyFailed=true;NotifyProgressionUi();}
static bool ResolveUnlockNoticeTimers(){
 if(SetUnlockNoticeTimer&&KillUnlockNoticeTimer&&ReadUnlockNoticeTicks)return true;
 typedef U (__stdcall* Module)(const char*);typedef U (__stdcall* Proc)(U,const char*);
 Module module=*(Module*)0x87f148;Proc proc=*(Proc*)0x87f14c;
 U user=module("user32.dll"),kernel=module("kernel32.dll");
 if(user){SetUnlockNoticeTimer=(UnlockNoticeSetTimer)proc(user,"SetTimer");KillUnlockNoticeTimer=(UnlockNoticeKillTimer)proc(user,"KillTimer");}
 if(kernel)ReadUnlockNoticeTicks=(UnlockNoticeTicks)proc(kernel,"GetTickCount");
 return SetUnlockNoticeTimer&&KillUnlockNoticeTimer&&ReadUnlockNoticeTicks;
}
static void StopUnlockNoticeTimer(){if(UnlockNoticeTimerWindow&&KillUnlockNoticeTimer)KillUnlockNoticeTimer(UnlockNoticeTimerWindow,UnlockNoticeTimerId);UnlockNoticeTimerWindow=0;UnlockNoticeTimerDelay=0;}
static bool ArmUnlockNoticeTimer(U delay){
 if(!ResolveUnlockNoticeTimers()){++CustomKitP349UnlockNoticeTrace.apiErrors;return false;}
 StopUnlockNoticeTimer();UnlockNoticeTimerStart=ReadUnlockNoticeTicks();UnlockNoticeTimerDelay=delay;
 if(!SetUnlockNoticeTimer(UnlockNoticeWindow,UnlockNoticeTimerId,delay,0)){UnlockNoticeTimerDelay=0;++CustomKitP349UnlockNoticeTrace.apiErrors;return false;}
 UnlockNoticeTimerWindow=UnlockNoticeWindow;return true;
}
static int UnlockNoticeLive(U);
static bool UnlockNoticeRootPosition(bool shown,U level=0){
 if(!uiLine("hudBuilder.setActiveObject TopLayerHud CKXPUnlockRoot")){++CustomKitP349UnlockNoticeTrace.uiErrors;return false;}
 if(shown&&UnlockNoticeLive(level)!=1)return false;
 bool ok=uiLine(shown?"hudBuilder.setNodePos 0 0":"hudBuilder.setNodePos 1600 1200");if(!ok)++CustomKitP349UnlockNoticeTrace.uiErrors;return ok;
}
static void UnlockNoticeSigned(TextBuffer& line,int value){if(value<0){line.add("-");line.number((U)-value);}else line.number((U)value);}
static bool UnlockNoticeIconFrame(U elapsed,U level){
 if(!UnlockNoticeMotionEnabled)return true;
 UnlockNoticeMotion::Rectangle next=UnlockNoticeMotion::Place((int)UnlockNoticeIconX,(int)UnlockNoticeIconY,(int)UnlockNoticeIconWidth,(int)UnlockNoticeIconHeight,elapsed,(int)UnlockNoticeIconStrength);
 if(next.x==UnlockNoticeLastIcon.x&&next.y==UnlockNoticeLastIcon.y&&next.width==UnlockNoticeLastIcon.width&&next.height==UnlockNoticeLastIcon.height)return true;
 // createPictureNode owns an unsuffixed Bf2TransformNode wrapper. Size and
 // position must target that wrapper, never CKXPUnlockIconPictureNode.
 if(UnlockNoticeLive(level)!=1||!uiLine("hudBuilder.setActiveObject CKXPUnlockRoot CKXPUnlockIcon"))return false;
 TextBuffer position;position.add("hudBuilder.setNodePos ");UnlockNoticeSigned(position,next.x);position.add(" ");UnlockNoticeSigned(position,next.y);
 if(UnlockNoticeLive(level)!=1||!position.ok||!uiLine(position.b))return false;
 TextBuffer size;size.add("hudBuilder.setNodeSize ");size.number((U)next.width);size.add(" ");size.number((U)next.height);
 if(UnlockNoticeLive(level)!=1||!size.ok||!uiLine(size.b))return false;
 UnlockNoticeLastIcon=next;return UnlockNoticeLive(level)==1;
}
static bool UnlockNoticeFrame(U alpha,U level,U elapsed){
 if(UnlockNoticeLive(level)!=1)return false;
 if(alpha!=UnlockNoticeAlpha){
  const char* nodes[]={"CKXPUnlockBG","CKXPUnlockAccent","CKXPUnlockCaption","CKXPUnlockName","CKXPUnlockIcon"};
  for(U i=0;i<5;i++){
   if(UnlockNoticeLive(level)!=1)return false;
   U rgb=i==0?UnlockNoticeBackground:i==1?UnlockNoticeAccent:i==4?0xffffff:UnlockNoticeText;
   U opacity=i<2?UnlockNoticeBackgroundOpacity:i==4?100:UnlockNoticeTextOpacity;
   if(!themeColor("CKXPUnlockRoot",nodes[i],rgb,(opacity*255u*alpha+50000u)/100000u)){++CustomKitP349UnlockNoticeTrace.uiErrors;return false;}
  }
  UnlockNoticeAlpha=alpha;
 }
 if(!UnlockNoticeIconFrame(elapsed,level)){++CustomKitP349UnlockNoticeTrace.uiErrors;return false;}
 return UnlockNoticeLive(level)==1;
}
static bool RewardShown=false;
static U RewardEpoch=0,RewardSerial=0;
static void hideReward(bool touch){
 if(RewardShown&&touch&&uiLine("hudBuilder.setActiveObject TopLayerHud CKXPGrantRoot"))
  uiLine("hudBuilder.setNodePos 1600 1200");
 RewardShown=false;
}
static void HideUnlockNotice(bool touchHud){
 hideReward(touchHud);
 StopUnlockNoticeTimer();if(touchHud&&UnlockNoticeShown){UnlockNoticeRootPosition(false);++CustomKitP349UnlockNoticeTrace.hidden;}
 UnlockNoticeShown=false;
 UnlockNoticeShownLevel=0;UnlockNoticeAnimationStart=0;UnlockNoticeAlpha=1001;UnlockNoticeLastIcon.width=0;
}
static void ClearUnlockNoticeRange(){UnlockNoticeHasRange=false;UnlockNoticeAfter[0]=0;}
// -1 means a producer is publishing. Retry without interpreting a partial row.
static int UnlockNoticeLive(U level){
 if(!CustomKitP349Enabled||!CustomKitP349ExternalTrace.ready||!UnlockNoticeHudHeader||!UnlockPolicyReady()||UnlockNoticeSerial!=UnlockNoticeHudSerial||UnlockNoticeWindow!=GameWindow||UnlockNoticeGeneration!=CustomKitP349ExternalTrace.generation)return 0;
 if(_InterlockedCompareExchange(&ProgressionLock,1,0))return -1;
 bool valid=UnlockNoticeRange.epoch==Progression.epoch&&Progression.mode==ProgressionReady&&UnlockNoticeRange.team>=1&&UnlockNoticeRange.team<=2&&UnlockNoticeRange.position<7&&UnlockNoticeRange.slot>=1&&UnlockNoticeRange.slot<=8&&level<=Progression.levels[ProgressionIndex(UnlockNoticeRange.team,UnlockNoticeRange.position,UnlockNoticeRange.slot)];
 _InterlockedExchange(&ProgressionLock,0);return valid?1:0;
}
static bool UnlockNoticeValue(const char* value,U capacity,bool path=false){
 bool any=false;for(U i=0;i<capacity;i++){B c=(B)value[i];if(!c)return any;if(c<32||c=='"'||(!path&&c=='\\')||c==';')return false;if(c>32)any=true;}return false;
}
static int UnlockNoticeCompare(const char* a,const char* b){for(U i=0;i<64;i++){char x=unlockPolicyLower(a[i]),y=unlockPolicyLower(b[i]);if(x!=y)return x<y?-1:1;if(!x)return 0;}return 0;}
static void CopyUnlockNoticeName(char* destination,const char* source){for(U i=0;i<64;i++){destination[i]=source[i];if(!source[i])return;}}
static bool UnlockNoticeSetText(const char* node,const char* value,U level){
 TextBuffer line;line.add("hudBuilder.setActiveObject CKXPUnlockRoot ");line.add(node);
 if(!line.ok||!uiLine(line.b))return false;
 if(!directoryReadLive()||UnlockNoticeLive(level)!=1)return false;
 line=TextBuffer();line.add("hudBuilder.setTextNodeString \"");line.add(value);line.add("\"");return line.ok&&uiLine(line.b);
}
static bool UnlockNoticeSetIcon(const char* path,U level){
 if(!uiLine("hudBuilder.setActiveObject CKXPUnlockRoot CKXPUnlockIconPictureNode"))return false;
 if(!directoryReadLive()||UnlockNoticeLive(level)!=1)return false;
 TextBuffer line;line.add("hudBuilder.setPictureNodeTexture \"");line.add(path);line.add("\"");return line.ok&&uiLine(line.b);
}
// Rescan by a stable name key rather than retaining directory indices/pointers
// across timers or UI rebuilds. Same-name rows from two sources are shown once.
static bool UnlockNoticePreviouslyAvailable(const char* name){
 for(U i=0;i<CustomKitP349DirectoryTrace.count;i++){
  const DirectoryRow& old=CustomKitP349DirectoryTrace.rows[i];
  if(old.kit>6||old.slot!=UnlockNoticeRange.slot||old.type!=*(U*)0x91c250||UnlockNoticeCompare(old.name,name)!=0)continue;
  U before=UnlockNoticeRange.previous;
  if(old.level<=before&&poolAllows(old.team,old.kit,UnlockNoticeRange.team,UnlockNoticeRange.position)&&UnlockPolicyAllows(old.name,UnlockNoticeRange.team,UnlockNoticeRange.position))return true;
 }
 return false;
}
static int SelectUnlockNoticeRow(DirectoryRow* result){
 if(!result)return 0;DirectoryReadBorrow borrow;if(!borrow.live())return -1;
 if(_InterlockedCompareExchange(&ProgressionLock,1,0))return -1;
 bool current=UnlockNoticeRange.epoch==Progression.epoch&&Progression.mode==ProgressionReady&&UnlockNoticeRange.team>=1&&UnlockNoticeRange.team<=2;
 _InterlockedExchange(&ProgressionLock,0);if(!current)return 0;
 bool found=false;
 for(U i=0;i<CustomKitP349DirectoryTrace.count;i++){
  const DirectoryRow& row=CustomKitP349DirectoryTrace.rows[i];
  if(row.slot!=UnlockNoticeRange.slot||row.level<=UnlockNoticeRange.previous||row.level>UnlockNoticeRange.level||row.type!=*(U*)0x91c250||!safeName(row.name)||UnlockNoticeCompare(row.name,UnlockNoticeAfter)<=0)continue;
  if(!poolAllows(row.team,row.kit,UnlockNoticeRange.team,UnlockNoticeRange.position)||!UnlockPolicyAllows(row.name,UnlockNoticeRange.team,UnlockNoticeRange.position))continue;
  if(UnlockNoticePreviouslyAvailable(row.name))continue;
  if(!found||UnlockNoticeCompare(row.name,result->name)<0||(UnlockNoticeCompare(row.name,result->name)==0&&row.level<result->level)){copyBytes(result,&row,sizeof(row));found=true;}
 }
 return !borrow.live()?-1:found?1:0;
}
static int ShowUnlockNoticeRow(const DirectoryRow& row){
 DirectoryReadBorrow borrow;if(!borrow.live())return -1;int live=UnlockNoticeLive(row.level);if(live!=1)return live<0?-1:0;
 U target=lookupTemplate(row.name);
 if(!borrow.live())return -1;live=UnlockNoticeLive(row.level);if(live!=1)return live<0?-1:0;
 if(!target||!templateName(target,row.name))return false;
 if(!borrow.live())return -1;live=UnlockNoticeLive(row.level);if(live!=1)return live<0?-1:0;if(field(target,0x270)!=row.slot)return false;
 char name[192],icon[192];
 if(CustomKitP349ReadEquipmentHudName(target,UnlockNoticeGeneration,name,sizeof(name))||!UnlockNoticeValue(name,sizeof(name))){++CustomKitP349UnlockNoticeTrace.missingName;return false;}
 if(!borrow.live())return -1;live=UnlockNoticeLive(row.level);if(live!=1)return live<0?-1:0;
 if(CustomKitP349QueryAvailableEquipmentIcon(target,UnlockNoticeGeneration,icon,sizeof(icon))||!UnlockNoticeValue(icon,sizeof(icon),true)){++CustomKitP349UnlockNoticeTrace.missingIcon;return false;}
 if(!borrow.live())return -1;live=UnlockNoticeLive(row.level);if(live!=1)return live<0?-1:0;
 if(!UnlockPolicyAllows(row.name,UnlockNoticeRange.team,UnlockNoticeRange.position))return false;
 if(!UnlockNoticeRootPosition(false))return false;
 if(!UnlockNoticeSetText("CKXPUnlockNameTextNode",name,row.level)||!borrow.live()||UnlockNoticeLive(row.level)!=1||!UnlockNoticeSetIcon(icon,row.level)||!borrow.live()||UnlockNoticeLive(row.level)!=1){live=UnlockNoticeLive(row.level);if(live<0||!borrow.live())return -1;++CustomKitP349UnlockNoticeTrace.uiErrors;return 0;}
 if(!UnlockPolicyAllows(row.name,UnlockNoticeRange.team,UnlockNoticeRange.position)||!ArmUnlockNoticeTimer(UnlockNoticeFrameMs))return false;
 UnlockNoticeAnimationStart=UnlockNoticeTimerStart;UnlockNoticeAlpha=1001;UnlockNoticeLastIcon.width=0;
 if(!UnlockNoticeFrame(0,row.level,0)||!UnlockNoticeRootPosition(true,row.level)){StopUnlockNoticeTimer();UnlockNoticeRootPosition(false);return UnlockNoticeLive(row.level)<0?-1:0;}
 UnlockNoticeShown=true;UnlockNoticeShownLevel=row.level;
 if(!borrow.live()||UnlockNoticeLive(row.level)!=1||!UnlockPolicyAllows(row.name,UnlockNoticeRange.team,UnlockNoticeRange.position)){HideUnlockNotice(true);return false;}
 // One registered menu sound per accepted notice, never per fade frame.
 playLoadoutNotice();
 ++CustomKitP349UnlockNoticeTrace.shown;CustomKitP349UnlockNoticeTrace.lastEpoch=UnlockNoticeRange.epoch;CustomKitP349UnlockNoticeTrace.lastLevel=row.level;return true;
}
static bool showReward(){
 if(!GrantNoticePending||!UnlockNoticeHudHeader||!UnlockNoticeWindow||!UnlockPolicyReady()||
    !CustomKitP349ExternalTrace.ready)return false;
 if(_InterlockedCompareExchange(&ProgressionLock,1,0))return ArmUnlockNoticeTimer(50);
 U value=(U)_InterlockedExchange(&GrantNoticePending,0);
 RewardEpoch=Progression.epoch;RewardSerial=UnlockNoticeHudSerial;
 _InterlockedExchange(&ProgressionLock,0);
 if(!value)return false;
 TextBuffer image;image.add("hudBuilder.setPictureNodeTexture Ingame/BF2OECKXP/editor/grant");image.number(value&7);
 TextBuffer duration;duration.add("hudBuilder.setTextNodeString \"");
 if(value>>3){duration.number(value>>3);duration.add(" s");}else duration.add(" ");
 duration.add("\"");
 if(!uiLine("hudBuilder.setActiveObject CKXPGrantRoot CKXPGrantTextPictureNode")||!uiLine(image.b)||
    !uiLine("hudBuilder.setActiveObject CKXPGrantRoot CKXPGrantTimeTextNode")||!uiLine(duration.b)||
    !ArmUnlockNoticeTimer(UnlockNoticeDuration))return false;
 if(!uiLine("hudBuilder.setActiveObject TopLayerHud CKXPGrantRoot")||!uiLine("hudBuilder.setNodePos 0 0")){
  StopUnlockNoticeTimer();return false;
 }
 RewardShown=true;
 playLoadoutNotice();
 return true;
}
static void PumpUnlockNotices(){
 if(UnlockNoticeShown||RewardShown||showReward())return;
 for(U attempt=0;attempt<8;attempt++){
  if(!UnlockNoticeHasRange){
   if(!ProgressionNoticeCount)return;
   ProgressionNotice next={};if(!PopProgressionNotice(&next)){ArmUnlockNoticeTimer(50);return;}
   UnlockNoticeRange=next;UnlockNoticeGeneration=CustomKitP349ExternalTrace.generation;UnlockNoticeSerial=UnlockNoticeHudSerial;UnlockNoticeAfter[0]=0;UnlockNoticeHasRange=true;
  }
  int live=UnlockNoticeLive(UnlockNoticeRange.previous);
  if(live<0){ArmUnlockNoticeTimer(50);return;}if(!live){++CustomKitP349UnlockNoticeTrace.stale;ClearUnlockNoticeRange();continue;}
  if(CustomKitP349DirectoryTrace.generation!=UnlockNoticeGeneration)BuildDirectory();
  DirectoryRow row={};int selected=SelectUnlockNoticeRow(&row);if(selected<0){ArmUnlockNoticeTimer(50);return;}if(!selected){ClearUnlockNoticeRange();continue;}
  int shown=ShowUnlockNoticeRow(row);if(shown<0){ArmUnlockNoticeTimer(50);return;}CopyUnlockNoticeName(UnlockNoticeAfter,row.name);if(shown)return;
  ++CustomKitP349UnlockNoticeTrace.skipped;
 }
 if(UnlockNoticeHasRange||ProgressionNoticeCount)ArmUnlockNoticeTimer(50);
}
static void DiscardUnlockNoticeQueue(){if(_InterlockedCompareExchange(&ProgressionLock,1,0))return;ProgressionNoticeRead=ProgressionNoticeCount=0;_InterlockedExchange(&ProgressionLock,0);}
static bool DispatchUnlockNoticeWindow(U hwnd,U message,U wp,U lp){
 bool ownWake=message==UnlockNoticeMessage,ownTimer=message==0x113&&wp==UnlockNoticeTimerId&&hwnd==UnlockNoticeTimerWindow;
 if(UnlockNoticeBusy)return ownWake||ownTimer;
 UnlockNoticeBusy=true;
 if(message==0x82){HideUnlockNotice(false);ClearUnlockNoticeRange();DiscardUnlockNoticeQueue();UnlockNoticeWindow=0;_InterlockedExchange(&UnlockNoticeWakePending,0);UnlockNoticeBusy=false;return false;}
 if(UnlockNoticeWindow&&UnlockNoticeWindow!=hwnd){HideUnlockNotice(false);ClearUnlockNoticeRange();}
 UnlockNoticeWindow=hwnd;
 if(ownWake){_InterlockedExchange(&UnlockNoticeWakePending,0);++CustomKitP349UnlockNoticeTrace.dispatched;if(wp!=Progression.epoch||lp!=CustomKitP349ExternalTrace.generation){UnlockNoticeBusy=false;return true;}}
 // First metadata is needed by Python match() before any kill can publish a
 // notice. Build on the UI thread even when the notification queue is empty.
 if(ownWake&&CustomKitP349Enabled&&CustomKitP349ExternalTrace.ready&&UnlockPolicyReady()&&CustomKitP349ExternalTrace.generation){
  static U observedKits=0;
  if(CustomKitP349DirectoryTrace.generation!=CustomKitP349ExternalTrace.generation||
     observedKits!=CustomKitP349ExternalTrace.kitEvents){
   BuildDirectory();observedKits=CustomKitP349ExternalTrace.kitEvents;
  }
  DirectoryReadBorrow catalog;if(catalog.live())exportCatalog();
 }
 if(UnlockNoticeHasRange&&UnlockNoticeLive(UnlockNoticeShown?UnlockNoticeShownLevel:UnlockNoticeRange.previous)==0){HideUnlockNotice(true);ClearUnlockNoticeRange();++CustomKitP349UnlockNoticeTrace.stale;}
 if(RewardShown&&(RewardEpoch!=Progression.epoch||RewardSerial!=UnlockNoticeHudSerial||
    GrantNoticePending||(ProgressionRuleErrors&1)))HideUnlockNotice(true);
 if(ownTimer){
  // KillTimer does not remove already queued WM_TIMER messages. A late old
  // message cannot retire a newly armed notification before its own deadline.
  if(ReadUnlockNoticeTicks&&ReadUnlockNoticeTicks()-UnlockNoticeTimerStart<UnlockNoticeTimerDelay){UnlockNoticeBusy=false;return true;}
  if(RewardShown)HideUnlockNotice(true);
  else if(UnlockNoticeShown){
   int live=UnlockNoticeLive(UnlockNoticeShownLevel);
   if(live<0){if(!ArmUnlockNoticeTimer(UnlockNoticeFrameMs))HideUnlockNotice(true);UnlockNoticeBusy=false;return true;}
   U elapsed=ReadUnlockNoticeTicks()-UnlockNoticeAnimationStart;
   if(!live||elapsed>=UnlockNoticeDuration)HideUnlockNotice(true);
   else if(!UnlockNoticeFrame(UnlockNoticeEnvelope(elapsed,UnlockNoticeDuration),UnlockNoticeShownLevel,elapsed)||!ArmUnlockNoticeTimer(UnlockNoticeNextFrame(elapsed)))HideUnlockNotice(true);
  }else StopUnlockNoticeTimer();
 }
 if(!RewardShown&&!UnlockNoticeShown&&(ownWake||ownTimer||UnlockNoticeWakePending||ProgressionNoticeCount||GrantNoticePending)){_InterlockedExchange(&UnlockNoticeWakePending,0);PumpUnlockNotices();}
 UnlockNoticeBusy=false;return ownWake||ownTimer;
}
