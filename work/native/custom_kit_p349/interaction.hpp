#include "ui_geometry.h"
#include "theme.hpp"
#include "panel_layout.hpp"
struct LauncherLayoutStats {U magic,calls,requestedX,requestedY,appliedX,appliedY,ready,failures;};
extern "C" __declspec(dllexport) LauncherLayoutStats CustomKitP349LauncherLayoutTrace={0x314c4b43,0,UiLauncherX,UiLauncherY,UiLauncherX,UiLauncherY,0,0};
static bool positionLauncherNode(const char* name,U x,U y){
 TextBuffer active;active.add("hudBuilder.setActiveObject TopLayerHud ");active.add(name);if(!uiLine(active.b))return false;
 TextBuffer line;line.add("hudBuilder.setNodePos ");line.number(x);line.add(" ");line.number(y);return uiLine(line.b);
}
extern "C" __declspec(dllexport) U __cdecl CustomKitP349ApplyLauncherLayout(){
 if(!CustomKitP349Enabled||!CustomKitP349ExternalTrace.ready)return 0;
 ++CustomKitP349LauncherLayoutTrace.calls;CustomKitP349LauncherLayoutTrace.ready=0;
 U x=RuntimeConfig.customKitLauncherX,y=RuntimeConfig.customKitLauncherY;
 if(x>800-UiLauncherWidth)x=UiLauncherX;if(y>600-UiLauncherHeight)y=UiLauncherY;
 CustomKitP349LauncherLayoutTrace.requestedX=x;CustomKitP349LauncherLayoutTrace.requestedY=y;
 // Select the outer text layout for position; the typed child only sets text.
 bool ok=positionLauncherNode("CKXPOpen",x,y)&&positionLauncherNode("CKXPLabel",x,y+3);
 if(ok){CustomKitP349LauncherLayoutTrace.appliedX=x;CustomKitP349LauncherLayoutTrace.appliedY=y;CustomKitP349LauncherLayoutTrace.ready=1;ApplyPanelLayout();ApplyEditorTheme();return 1;}
 ++CustomKitP349LauncherLayoutTrace.failures;
 if(uiLine("hudBuilder.setActiveObject TopLayerHud CKXPOpen"))uiLine("hudBuilder.setNodeShowVariable DemoRecInterfaceShow");
 if(uiLine("hudBuilder.setActiveObject TopLayerHud CKXPLabel"))uiLine("hudBuilder.setNodeShowVariable DemoRecInterfaceShow");
 return 0;
}

static const char* slotCaption(U slot){const char* names[9]={"Loadout","Knife","Sidearm","Primary weapon","Grenades","Equipment 1","Equipment 2","Equipment 3","Equipment 4"};return slot<=8?names[slot]:names[0];}
static U displayNameStart(const char* name){return (name[0]=='b'||name[0]=='B')&&(name[1]=='f'||name[1]=='F')&&name[2]>='0'&&name[2]<='9'&&name[3]=='_'?4:0;}
static char nameSortChar(char c){if(c=='_')return ' ';return c>='a'&&c<='z'?c-32:c;}
static int compareEquipmentNames(const char* a,const char* b){
 U i=displayNameStart(a),j=displayNameStart(b);
 while(i<64&&j<64&&a[i]&&b[j]){
  char x=nameSortChar(a[i]),y=nameSortChar(b[j]);
  if(x>='0'&&x<='9'&&y>='0'&&y<='9'){
   U ae=i,be=j;while(ae<64&&a[ae]>='0'&&a[ae]<='9')++ae;while(be<64&&b[be]>='0'&&b[be]<='9')++be;
   U az=i,bz=j;while(az+1<ae&&a[az]=='0')++az;while(bz+1<be&&b[bz]=='0')++bz;
   if(ae-az!=be-bz)return ae-az<be-bz?-1:1;
   for(U n=0;n<ae-az;n++)if(a[az+n]!=b[bz+n])return a[az+n]<b[bz+n]?-1:1;
   i=ae;j=be;continue;
  }
  if(x!=y)return x<y?-1:1;++i;++j;
 }
 return i<64&&a[i]?1:(j<64&&b[j]?-1:0);
}
static void readableName(TextBuffer* text,const char* name,U max){
 U start=displayNameStart(name);
 for(U i=start;i<64&&name[i]&&i-start<max;i++){char c=name[i];if(c=='_')c=' ';if(c>='a'&&c<='z')c-=32;char one[2]={c,0};text->add(one);}
}
static void equipmentDisplayName(TextBuffer* text,DirectoryRow* row,U max){
 if(RuntimeConfig.customKitNameMode==1){
  U target=lookupTemplate(row->name);char name[192];
  if(target&&templateName(target,row->name)&&field(target,0x270)==row->slot&&CustomKitP349ReadEquipmentHudName(target,CustomKitP349ExternalTrace.generation,name,sizeof(name))==0){
   // Preserve the complete localization key and original case. Text nodes,
   // not the identifier formatter, resolve HUD declarations for display.
   bool usable=false;for(U i=0;name[i];i++){B c=(B)name[i];if(c<32||c=='"'||c=='\\'||c==';'){usable=false;break;}if(c>32)usable=true;}
   if(usable){text->add(name);return;}
  }
 }
 readableName(text,row->name,max);
}
static bool activeUi(const char* name){TextBuffer line;line.add("hudBuilder.setActiveObject CKXPPanel ");line.add(name);return uiLine(line.b);}
static void showUi(const char* name,bool visible){if(activeUi(name))uiLine(visible?"hudBuilder.setNodeShowVariable SpawnShow":"hudBuilder.setNodeShowVariable DemoRecInterfaceShow");}
static void uiText(const char* name,const char* value){if(!activeUi(name))return;TextBuffer line;line.add("hudBuilder.setTextNodeString \"");line.add(value[0]?value:"-");line.add("\"");if(line.ok)uiLine(line.b);}
#include "ui_rules_render.hpp"
static void RenderUiRules(bool valid){UiRuleView view={valid,CustomKitP349EditorTrace.view,CustomKitP349EditorTrace.filtered,CustomKitP349InteractionTrace.visibleStart,CustomKitP349InteractionTrace.visibleEnd,CustomKitP349EditorTrace.team,CustomKitP349EditorTrace.position};RenderUiRulesForView(view);}
static bool ruleIssue(TextBuffer& text){
 for(U i=0;i<3;++i){
  long line=RuleLines[i];if(line<0)continue;
  text.add(i==0?"Access":(i==1?"Unlock":"Traveler"));text.add(" ERR");
  if(line){text.add(" L");text.number((U)line);}
  return true;
 }
 return false;
}
static void updateToggle(){
 if(!CustomKitP349ExternalTrace.ready||!uiLine("hudBuilder.setActiveObject TopLayerHud CKXPLabelTextNode"))return;
 TextBuffer label;label.add("hudBuilder.setTextNodeString \"");
 bool error=ruleIssue(label);
 if(error||accessLocked()){
  if(!error){
   U flags=RuleProgress[4];
   label.add(flags?"[X] ":"LOADOUT [X]");
   if(flags&1){label.number(RuleProgress[0]);label.add("/");label.number(RuleProgress[1]);label.add("s");}
   if((flags&3)==3)label.add((flags&4)?" + ":" / ");
   if(flags&2){label.number(RuleProgress[2]);label.add("/");label.number(RuleProgress[3]);label.add("K");}
  }
  label.add("\"");uiLine(label.b);
 }
 else if(EditorOpen)uiLine("hudBuilder.setTextNodeString \"Done\"");
 else if(AccessRequired&&LoadoutAccessState==2)uiLine("hudBuilder.setTextNodeString \"LOADOUT [OK]\"");
 else uiLine("hudBuilder.setTextNodeString \"LOADOUT\"");
}
static void playLoadoutNotice();
static void renderAccess(){
 if(UnlockPolicyBuilding||!CustomKitP349ExternalTrace.ready||!CustomKitP349Enabled||InteractionBusy)return;
 long state=LoadoutAccessState;
 bool dirty=_InterlockedExchange(&RuleFeedbackDirty,0)!=0;
 if(!AccessRequired){if(dirty)updateToggle();return;}
 if(state==AccessDrawn){if(dirty)updateToggle();return;}
 AccessDrawn=state;
 if(!state&&EditorOpen)uiLine("run /Menu/BF2OECKXP/ui/actions/close.con");
 updateToggle();
 if(uiLine("hudBuilder.setActiveObject TopLayerHud CKXPAccessNotice")&&
    uiLine(state==2?"hudBuilder.setNodePos 0 0":"hudBuilder.setNodePos 1600 1200")&&state==2)playLoadoutNotice();
}
static void sidebarIcon(U slot,DirectoryRow* row){
 TextBuffer node;node.add("CKXPSlotIcon");node.number(slot);showUi(node.b,false);if(!row)return;
 U target=lookupTemplate(row->name);char path[192];if(!target||!templateName(target,row->name)||field(target,0x270)!=row->slot||CustomKitP349QueryAvailableEquipmentIcon(target,CustomKitP349ExternalTrace.generation,path,192))return;
 node.add("PictureNode");if(!activeUi(node.b))return;TextBuffer line;line.add("hudBuilder.setPictureNodeTexture \"");line.add(path);line.add("\"");if(!uiLine(line.b))return;
 node=TextBuffer();node.add("CKXPSlotIcon");node.number(slot);showUi(node.b,true);
}
static U thumbHeight(){return 36;} // Fixed native creation size; PictureNode rejects generic setNodeSize.
static bool drawAlias(bool side,U index,const DirectoryRow* row){
 if(!AliasCount)return false;
 TextBuffer node;node.add(side?"CKXPSideAlias":"CKXPAlias");node.number(index);
 showUi(node.b,false);
 const CatalogEntry* entry=row?catalogEntry(row->name):0;
 if(!entry||!entry->alias||!activeUi(node.b))return false;
 TextBuffer line;line.add("hudBuilder.setPictureNodeTexture Ingame/BF2OECKXP/editor/alias");
 line.number(entry->alias);if(side)line.add("s");
 if(!uiLine(line.b))return false;showUi(node.b,true);return true;
}
static void drawTools(){
 const SlotBrowse& b=browsing();
 bool options[]={SearchEditing||b.query[0]!=0,b.category!=0,b.available,b.favorites,!b.unpinned,false,false};
 for(U i=0;i<7;++i){
  TextBuffer node;node.add("CKXPToolLabel");node.number(i);
  themeColor("CKXPPanel",node.b,options[i]?0xffcc55u:0xe1e8eeu,255);
 }
 TextBuffer status;
 if(!CustomKitP349EditorTrace.filtered)status.add(b.query[0]||b.category||b.available||b.favorites?"0 - Clear filters":"0 - Empty slot");
 else{
  status.number(CustomKitP349InteractionTrace.visibleStart);status.add("-");status.number(CustomKitP349InteractionTrace.visibleEnd);
  status.add("/");status.number(CustomKitP349EditorTrace.filtered);status.add(" ");status.add(categoryLabel(b.category));
 }
 if(SearchEditing||b.query[0]){
  status.add(" >");U n=0;while(b.query[n])++n;
  status.add(b.query+(n>11?n-11:0));if(SearchEditing)status.add("_");
 }
 uiText("CKXPStatusTextNode",status.b);
}
static void renderInteraction(bool updateSidebar){
 CustomKitP349InteractionTrace.opened=EditorOpen;CustomKitP349InteractionTrace.offset=EditorOffset;CustomKitP349InteractionTrace.count=CustomKitP349EditorTrace.filtered;
 CustomKitP349InteractionTrace.visibleStart=CustomKitP349EditorTrace.filtered?EditorOffset+1:0;CustomKitP349InteractionTrace.visibleEnd=EditorOffset+8<CustomKitP349EditorTrace.filtered?EditorOffset+8:CustomKitP349EditorTrace.filtered;
 if(updateSidebar)for(U slot=1;slot<=8;slot++){
  TextBuffer node;node.add("CKXPSlotSelected");node.number(slot);showUi(node.b,CustomKitP349EditorTrace.view==slot);
  U index=SidebarRows[slot];
  DirectoryRow* chosen=index&&index<=CustomKitP349DirectoryTrace.count?&CustomKitP349DirectoryTrace.rows[index-1]:0;
  if(chosen&&Saved[slot].name[0]&&!allowedRow(chosen,slot))chosen=0;
  sidebarIcon(slot,chosen);node=TextBuffer();node.add("CKXPSlotValue");node.number(slot);node.add("TextNode");TextBuffer value;
  // HUD keys must stand alone. Use the readable equipment code for marked slots.
  if(Saved[slot].name[0]&&(!chosen||failedSlot(slot))){
   value.add(chosen?"[!] ":"[X] ");readableName(&value,Saved[slot].name,20);
  }else if(chosen)equipmentDisplayName(&value,chosen,24);else value.add("No item");
  uiText(node.b,value.b);
  bool alias=drawAlias(true,slot,failedSlot(slot)?0:chosen);
  TextBuffer outer;outer.add("CKXPSlotValue");outer.number(slot);showUi(outer.b,!alias);
 }
 drawTools();
 TextBuffer title;title.add(slotCaption(CustomKitP349EditorTrace.view));
 title.add(" - ");title.add(slotState(CustomKitP349EditorTrace.view));uiText("CKXPMessageTextNode",title.b);
 U max=CustomKitP349EditorTrace.filtered>8?CustomKitP349EditorTrace.filtered-8:0;showUi("CKXPThumb",max!=0);showUi("CKXPTrack",max!=0);
 if(max&&activeUi("CKXPThumb")){TextBuffer pos;pos.add("hudBuilder.setNodePos ");pos.number(panelX(687));pos.add(" ");pos.number(panelY(174+(288-thumbHeight())*EditorOffset/max));uiLine(pos.b);}
 showUi("CKXPPrev",EditorOffset>0);showUi("CKXPNext",EditorOffset<max);
 showUi("CKXPPrevLabel",EditorOffset>0);showUi("CKXPNextLabel",EditorOffset<max);
 showUi("CKXPFirst",EditorOffset>0);showUi("CKXPLast",EditorOffset<max);showUi("CKXPFirstLabel",EditorOffset>0);showUi("CKXPLastLabel",EditorOffset<max);showUi("CKXPEmpty",CustomKitP349EditorTrace.filtered==0);
 RenderUiRules(true);
}
static bool renderRowInteraction(U i,DirectoryRow* row,bool selectable){
 bool locked=row&&!selectable;TextBuffer selected;selected.add("CKXPSelected");selected.number(i);bool chosen=row&&selectable&&!failedSlot(CustomKitP349EditorTrace.view)&&Saved[CustomKitP349EditorTrace.view].name[0]&&equals(row->name,Saved[CustomKitP349EditorTrace.view].name);
 // Reuse the owned row background for a quiet locked card. Restore tint on
 // reuse, so scrolling an unlocked item into this row retains its own art.
 themeColor("CKXPPanel",selected.b,locked?0x303840u:0xffffffu,locked?200:255);showUi(selected.b,chosen||locked);
 TextBuffer icon;icon.add("CKXPIcon");icon.number(i);themeColor("CKXPPanel",icon.b,locked?0xa0a8b0u:0xffffffu,locked?180:255);
 TextBuffer lock;lock.add("CKXPLockBack");lock.number(i);showUi(lock.b,locked);lock=TextBuffer();lock.add("CKXPLocked");lock.number(i);showUi(lock.b,locked);
 // A failed row button must not admit an unseen/stale click. Decorative art
 // and metadata do not decide whether the named row can be selected.
 TextBuffer button;button.add("CKXPPick");button.number(i);bool ready=activeUi(button.b)&&uiLine(row&&selectable?"hudBuilder.setNodeShowVariable SpawnShow":"hudBuilder.setNodeShowVariable DemoRecInterfaceShow");
 TextBuffer star;star.add("CKXPToolS");star.number(i);showUi(star.b,row!=0);
 TextBuffer glyph;glyph.add("CKXPToolLabelS");glyph.number(i);showUi(glyph.b,row!=0);
 bool favorite=row&&favoriteIndex(row->name)<FavoriteCount;
 if(row)themeColor("CKXPPanel",glyph.b,favorite?0xffcc44u:0xc6d5e0u,favorite?255:160);
 bool alias=drawAlias(false,i,row);
 TextBuffer label;label.add("CKXPRow");label.number(i);showUi(label.b,row&&!alias);label=TextBuffer();label.add("CKXPMeta");label.number(i);showUi(label.b,row!=0);
 TextBuffer node;node.add("CKXPMeta");node.number(i);node.add("TextNode");TextBuffer meta;
 if(row){
  if(favorite)meta.add("* ");
  if(locked)meta.add(!UnlockPolicyAllows(row->name,CustomKitP349EditorTrace.team,CustomKitP349EditorTrace.position)?"[RULE] ":
      (!ProgressionAllows(CustomKitP349EditorTrace.team,CustomKitP349EditorTrace.position,row->slot,row->level,row->name)?"[LEVEL] ":"[MISSING] "));
  const char* source=(const char*)CustomKitP349ExternalTrace.kits[(row->team-1)*7+row->kit];for(U n=0;n<18&&source[n];n++){char one[2]={source[n]=='_'?' ':source[n],0};meta.add(one);}if(row->level){meta.add(" | Unlock ");meta.number(row->level);}if(chosen)meta.add(" | SELECTED");if(row->status==2||!row->icon[0])meta.add(" | no icon");}
 uiText(node.b,meta.b);return ready;
}
struct ScreenPoint {int x,y;};struct ClientRect {int left,top,right,bottom;};
typedef int (__stdcall* ToClient)(U,ScreenPoint*);typedef int (__stdcall* GetRect)(U,ClientRect*);typedef U (__stdcall* Foreground)();
static ToClient ScreenConvert=0;static GetRect ClientSize=0;static Foreground ActiveWindow=0;
static bool resolveWindowApi(){
 if(ScreenConvert&&ClientSize&&ActiveWindow)return true;
 typedef U (__stdcall* Module)(const char*);typedef U (__stdcall* Proc)(U,const char*);U module=(*(Module*)0x87f148)("user32.dll");if(!module)return false;
 Proc proc=*(Proc*)0x87f14c;ScreenConvert=(ToClient)proc(module,"ScreenToClient");ClientSize=(GetRect)proc(module,"GetClientRect");ActiveWindow=(Foreground)proc(module,"GetForegroundWindow");return ScreenConvert&&ClientSize&&ActiveWindow;
}
static U ScrollProbeReason=0;
extern "C" __declspec(dllexport) U __cdecl CustomKitP349ScrollEditor(int delta,U shift){
 ScrollProbeReason=!CustomKitP349Enabled?ProbeDisabled:(!EditorOpen?ProbeClosed:(!CustomKitP349EditorTrace.view?ProbeNoView:(InteractionBusy?ProbeBusy:ProbeAccepted)));if(ScrollProbeReason)return 0;
 U gen=CustomKitP349EditorTrace.generation,team=CustomKitP349EditorTrace.team,pos=CustomKitP349EditorTrace.position;
 if(!syncEditor()||gen!=CustomKitP349EditorTrace.generation||team!=CustomKitP349EditorTrace.team||pos!=CustomKitP349EditorTrace.position){WheelRemainder=0;ScrollProbeReason=ProbeResetContext;return 0;}
 if(delta<-32768||delta>32767){ScrollProbeReason=ProbeCount;return 0;}WheelRemainder+=delta;
 int notches=WheelRemainder/120;if(!notches)return 1;WheelRemainder%=120;if(notches>8)notches=8;if(notches<-8)notches=-8;
 int max=CustomKitP349EditorTrace.filtered>8?(int)CustomKitP349EditorTrace.filtered-8:0;int next=(int)EditorOffset-notches*(shift?8:3);if(next<0)next=0;if(next>max)next=max;
 if((U)next==EditorOffset){++CustomKitP349InteractionTrace.boundaries;return 1;}
 EditorOffset=(U)next;InteractionBusy=true;WheelRendering=true;showEditor(0);WheelRendering=false;InteractionBusy=false;++CustomKitP349InteractionTrace.scrolls;return 1;
}

struct NativeWheelStats {U magic,version,calls,batches,records,wheels,consumed,posted,dispatched,dropped,failed,lastDevice,lastCount,lastSequence;int lastDelta;U generation,session,shift,hwnd,lastForeground,lastWindow,lastReason,apiMask;};
struct DragStats {U magic,begins,moves,ends,ignored,active,anchor,hwnd,lastOffset,session;};
extern "C" {__declspec(dllexport) NativeWheelStats CustomKitP349NativeWheelTrace={0x324e5743,1};__declspec(dllexport) DragStats CustomKitP349DragTrace={0x32475244};}
typedef int (__stdcall* CursorPos)(ScreenPoint*);typedef short (__stdcall* KeyState)(int);typedef int (__stdcall* Post)(U,U,U,U);typedef U (__stdcall* Capture)(U);typedef U (__stdcall* Ancestor)(U,U);typedef int (__stdcall* Release)();
static CursorPos ReadCursor=0;static KeyState ReadKey=0;static Post PostWindow=0;static Capture CaptureWindow=0;static Release ReleaseWindow=0;static Ancestor RootWindow=0;
static void resolveExtraApis(){
 if(ReadCursor&&ReadKey&&PostWindow&&CaptureWindow&&ReleaseWindow)return;
 typedef U (__stdcall* Module)(const char*);typedef U (__stdcall* Proc)(U,const char*);U module=(*(Module*)0x87f148)("user32.dll");if(!module)return;Proc proc=*(Proc*)0x87f14c;
 ReadCursor=(CursorPos)proc(module,"GetCursorPos");ReadKey=(KeyState)proc(module,"GetKeyState");PostWindow=(Post)proc(module,"PostMessageA");CaptureWindow=(Capture)proc(module,"SetCapture");ReleaseWindow=(Release)proc(module,"ReleaseCapture");RootWindow=(Ancestor)proc(module,"GetAncestor");CustomKitP349NativeWheelTrace.apiMask=(ReadCursor?1:0)|(ReadKey?2:0)|(PostWindow?4:0)|(CaptureWindow?8:0)|(ReleaseWindow?16:0)|(RootWindow?32:0);
}
#include "editor_input_owner.hpp"
#include "unlock_notice.hpp"
static bool logicalPoint(U hwnd,ScreenPoint* point,bool screen){
 CustomKitP349NativeWheelTrace.lastWindow=hwnd;if(!resolveWindowApi()){CustomKitP349NativeWheelTrace.lastReason=1;return false;}CustomKitP349NativeWheelTrace.lastForeground=ActiveWindow();if(CustomKitP349NativeWheelTrace.lastForeground!=hwnd){resolveExtraApis();U root=RootWindow?RootWindow(hwnd,2):0;if(!root||root!=RootWindow(CustomKitP349NativeWheelTrace.lastForeground,2)){CustomKitP349NativeWheelTrace.lastReason=2;return false;}}ClientRect rect={};if((screen&&!ScreenConvert(hwnd,point))||!ClientSize(hwnd,&rect)){CustomKitP349NativeWheelTrace.lastReason=3;return false;}CustomKitP349NativeWheelTrace.lastReason=0;
 int w=rect.right-rect.left,h=rect.bottom-rect.top;if(w<=0||h<=0)return false;point->x=(point->x-(w-h*800/600)/2)*600/h;point->y=point->y*600/h;
 CustomKitP349InteractionTrace.width=w;CustomKitP349InteractionTrace.height=h;CustomKitP349InteractionTrace.lastX=point->x;CustomKitP349InteractionTrace.lastY=point->y;return true;
}
static void EndDrag(){bool active=DragActive;DragActive=false;DragWindow=0;CustomKitP349DragTrace.active=0;if(active){++CustomKitP349DragTrace.ends;if(ReleaseWindow)ReleaseWindow();}}
static void renderOffset(U offset){if(offset==EditorOffset)return;EditorOffset=offset;InteractionBusy=true;WheelRendering=true;showEditor(0);WheelRendering=false;InteractionBusy=false;}
struct InputDragStats {U magic,polls,posts,failures,downs,moves,ups,stale,lastPoint,session;};
extern "C" __declspec(dllexport) InputDragStats CustomKitP349InputDragTrace={0x34444743};
extern "C" __declspec(dllexport) U __cdecl CustomKitP349NativeWheelBatch(U device,U count){
 ++MouseInputProbeTrace.nativeWheelCalls;++CustomKitP349NativeWheelTrace.calls;CustomKitP349NativeWheelTrace.lastDevice=device;CustomKitP349NativeWheelTrace.lastCount=count;
 U probeWheels=0;int probeDelta=0;MouseProbeWheelSummary(count,&probeWheels,&probeDelta);U gate=ProbeAccepted;
 if(!CustomKitP349Enabled)gate=ProbeDisabled;else if(!EditorOpen)gate=ProbeClosed;else if(!CustomKitP349EditorTrace.view)gate=ProbeNoView;else if(!CustomKitP349ExternalTrace.ready)gate=ProbeNotReady;else if(InteractionBusy)gate=ProbeBusy;else if(count>128)gate=ProbeCount;
 if(gate||!count){MouseProbeWrite(ProbeNativeWheel,gate,device,0,count,probeWheels,probeDelta,0,0,0,probeWheels!=0||count>128);return 0;}
 resolveExtraApis();if(!editorForegroundOwner()||!ReadKey||!PostWindow){++CustomKitP349NativeWheelTrace.dropped;MouseProbeWrite(ProbeNativeWheel,CursorProbeReason?ProbeCursor:ProbeApi,device,0,count,probeWheels,probeDelta,CursorProbeReason,CustomKitP349NativeWheelTrace.lastReason,0,probeWheels!=0);return 0;}
 U* events=(U*)0xa054e0;int delta=0;U wheels=0;
 for(U i=0;i<count;i++){U* e=events+5*i;if(e[0]==8){int value=(int)e[1];if(value<-32768||value>32767)continue;delta+=value;++wheels;CustomKitP349NativeWheelTrace.lastSequence=e[3];}}
 ++CustomKitP349NativeWheelTrace.batches;CustomKitP349NativeWheelTrace.records+=count;CustomKitP349NativeWheelTrace.wheels+=wheels;if(!wheels||!delta){MouseProbeWrite(ProbeNativeWheel,ProbeNoWheel,device,0,count,wheels,delta,0,0,0,wheels!=0);return 0;}
 if(delta<-32768)delta=-32768;if(delta>32767)delta=32767;U result=ProbeCoalesced;
 if(!PendingPosted){PendingGeneration=CustomKitP349ExternalTrace.generation;PendingSession=InputSession;PendingShift=(ReadKey(16)&0x8000)?1:0;PendingDelta=delta;PendingPosted=true;
  if(!PostWindow(GameWindow,0x83a0,PendingSession,0)){PendingPosted=false;PendingDelta=0;++CustomKitP349NativeWheelTrace.failed;MouseProbeWrite(ProbeNativeWheel,ProbePostFailed,device,0,count,wheels,delta);return 0;}++CustomKitP349NativeWheelTrace.posted;result=ProbePosted;
 }else{int sum=PendingDelta+delta;PendingDelta=sum<-32768?-32768:(sum>32767?32767:sum);}
 for(U i=0;i<count;i++){U* e=events+5*i;if(e[0]==8&&(int)e[1]>=-32768&&(int)e[1]<=32767)e[1]=0;}
 CustomKitP349NativeWheelTrace.consumed+=wheels;CustomKitP349NativeWheelTrace.lastDelta=delta;CustomKitP349NativeWheelTrace.generation=PendingGeneration;CustomKitP349NativeWheelTrace.session=PendingSession;CustomKitP349NativeWheelTrace.shift=PendingShift;CustomKitP349NativeWheelTrace.hwnd=GameWindow;
 MouseProbeWrite(ProbeNativeWheel,result,device,0,count,wheels,delta,CustomKitP349NativeWheelTrace.lastSequence);return wheels;
}
extern "C" __declspec(dllexport,naked) void CustomKitP349InputWheelHook(){__asm{pushfd
 pushad
 push dword ptr [ebp+8]
 push esi
 call CustomKitP349NativeWheelBatch
 add esp,8
 popad
 popfd
 mov edx,dword ptr [esi+0C8h]
 mov dword ptr [esi+0CCh],edx
 push 06D8694h
 ret}}
static bool dispatchWheel(U session){
 U reason=!PendingPosted?ProbeNoPending:(session!=PendingSession?ProbePendingSession:(session!=InputSession?ProbeCurrentSession:ProbeAccepted));
 if(reason){MouseProbeWrite(ProbeDispatch,reason,0,0,0,0,PendingDelta,session);return false;}
 int delta=PendingDelta;U shift=PendingShift,gen=PendingGeneration;PendingPosted=false;PendingDelta=0;
 if(gen!=CustomKitP349ExternalTrace.generation)reason=ProbeGeneration;else if(!editorForegroundOwner())reason=ProbeCursor;else if(!CustomKitP349ScrollEditor(delta,shift))reason=ProbeScrollRejected;
 if(reason){++CustomKitP349NativeWheelTrace.dropped;MouseProbeWrite(ProbeDispatch,reason,0,0,0,0,delta,session,CursorProbeReason,ScrollProbeReason);return false;}
 ++CustomKitP349NativeWheelTrace.dispatched;MouseProbeWrite(ProbeDispatch,ProbeAccepted,0,0,0,0,delta,session,shift,gen);return true;
}
extern "C" __declspec(dllexport) U __cdecl CustomKitP349ScrollbarEvent(U,U,U,U){return 0;} // Read-only progress indicator; never capture mouse.
static void RefreshEditorUnlockRows(U msg,U epoch,U generation){
 // Reuse directory membership, but recheck row permissions on the UI wake.
 if(msg!=UnlockNoticeMessage||epoch!=Progression.epoch||generation!=CustomKitP349ExternalTrace.generation||!CustomKitP349Enabled||!EditorOpen||InteractionBusy||DirectoryBusy||DirectoryBorrowDepth||DirectoryResetPending)return;
 FilterKey.ticket=0;bool priorWheel=WheelRendering;InteractionBusy=true;WheelRendering=true;showEditor(0);WheelRendering=priorWheel;InteractionBusy=false;
}
// Keyboard commands apply only while our foreground spawn panel owns input.
// Commands emitted by owned button actions and keyboard shortcuts share
// the same context guards. A star uses the rendered code, never the selection.
static bool canBrowse(){
 if(!EditorOpen||InteractionBusy||DirectoryBusy||DirectoryBorrowDepth||DirectoryResetPending||
    accessLocked()||!CustomKitP349EditorTrace.view||editorContext()>=14||!editorForegroundOwner())return false;
 return VisibleGen==CustomKitP349ExternalTrace.generation&&syncEditor()&&EditorOpen&&
        VisibleTeam==CustomKitP349EditorTrace.team&&VisiblePosition==CustomKitP349EditorTrace.position&&
        CustomKitP349EditorTrace.view;
}
static void refreshBrowser(bool top){
 FilterKey.ticket=0;WheelRemainder=0;
 if(top){EditorOffset=0;browsing().visited=false;}
 InteractionBusy=WheelRendering=true;showEditor(0);WheelRendering=InteractionBusy=false;
}
static void browserAction(U key,const char* rowCode=0){
 U slot=CustomKitP349EditorTrace.view;SlotBrowse& b=browsing();
 bool editing=SearchEditing;SearchEditing=false;
 switch(key){
  case 'F':SearchEditing=!editing;break;
  case 'A':b.available=!b.available;break;
  case 'G':b.favorites=!b.favorites;break;
  case 'P':b.unpinned=!b.unpinned;break;
  case 'T':{
   bool groups[9]={true};
   for(U i=0;i<CustomKitP349DirectoryTrace.count;++i){
    DirectoryRow* row=&CustomKitP349DirectoryTrace.rows[i];if(!visibleRow(row,slot))continue;
    const CatalogEntry* entry=catalogEntry(row->name);
    groups[entry&&entry->category?entry->category:category(row->name)]=true;
   }
   do{b.category=(b.category+1)%9;}while(!groups[b.category]);break;
  }
  case 'L':b.available=b.favorites=false;b.category=0;b.query[0]=0;break;
  case 'D':{
   const char* code=rowCode?rowCode:Saved[slot].name;
   if(!*code){uiText("CKXPStatusTextNode","Select an item first");return;}
   U i=favoriteIndex(code);
   if(i<FavoriteCount){--FavoriteCount;if(i!=FavoriteCount)nameCopy(FavoriteCodes[i],FavoriteCodes[FavoriteCount]);}
   else if(FavoriteCount<128)nameCopy(FavoriteCodes[FavoriteCount++],code);
   else{uiText("CKXPStatusTextNode","Favorites full (128)");return;}
   break;
  }
  case 'R':
   Saved[slot]=Choice();StoreChoices(slot);
   CustomKitP349EditorTrace.savedCount=choiceCount(Saved);
   CustomKitP349EditorTrace.savedNames[slot][0]=0;refreshStockIcons();break;
  default:return;
 }
 refreshBrowser(key!='F'&&key!='D');
}
static bool browserCommand(const char* text){
 const char prefix[]="__ckxp_tool_";
 if(!unlockPolicyPrefix(text,prefix))return false;
 if(!canBrowse())return true;
 const char* cmd=text+sizeof(prefix)-1;char key=unlockPolicyLower(cmd[0]);
 if(key=='s'&&cmd[1]>='0'&&cmd[1]<='7'&&!cmd[2]){
  const char* code=VisibleCodes[cmd[1]-'0'];if(*code)browserAction('D',code);
 }else if(key>='a'&&key<='z'&&!cmd[1])browserAction(key-32);
 return true;
}
static bool browserKey(U key,U flags){
 if(!EditorOpen)return false;
 resolveExtraApis();bool ctrl=ReadKey&&(ReadKey(17)&0x8000);
 if((!ctrl&&!SearchEditing)||!canBrowse())return false;
 if(ctrl){
  if(SearchEditing&&key!='F'&&key!='L')return true;
  if(key!='F'&&key!='A'&&key!='D'&&key!='G'&&key!='T'&&key!='P'&&key!='R'&&key!='L')return false;
  if(!(flags&0x40000000))browserAction(key);
  return true;
 }
 SlotBrowse& b=browsing();U length=0;while(b.query[length])++length;
 if(key==27){b.query[0]=0;SearchEditing=false;}
 else if(key==13)SearchEditing=false;
 else if(key==8){if(length)b.query[length-1]=0;}
 else{
  if(key>=96&&key<=105)key-=48;
  if(key==189||key==109)key=(ReadKey&&(ReadKey(16)&0x8000))?'_':'-';
  else if(!((key>='A'&&key<='Z')||(key>='0'&&key<='9')||key==' '))return false;
  if(length+1<sizeof(b.query)){b.query[length]=(char)key;b.query[length+1]=0;}
 }
 refreshBrowser(key!=13);return true;
}
static U WindowInteraction(U hwnd,U msg,U wp,U lp){
 ++CustomKitP349InteractionTrace.calls;CustomKitP349InteractionTrace.lastMessage=msg;GameWindow=hwnd;
 if((RuleFeedbackDirty||(AccessRequired&&AccessDrawn!=LoadoutAccessState))&&msg!=0x82&&!UnlockNoticeBusy)renderAccess();
 if(DispatchUnlockNoticeWindow(hwnd,msg,wp,lp)){
  // Repaint the visible pool on the same UI-thread wake that presents an
  // unlock notice. Existing directory membership is safe to reuse; each row
  // still resolves its current permission, including a newly opened level.
  RefreshEditorUnlockRows(msg,wp,lp);
  return 1;
 }
 CustomKitP349CursorClipTrace.lastMessage=msg;
 if((msg==0x1c&&!wp)||msg==0x82)ReleaseEditorClip(true);
 if(msg==0x83a0){++MouseInputProbeTrace.windowMessages;MouseProbeWrite(ProbeWindowMessage,CustomKitP349Enabled?ProbeAccepted:ProbeDisabled,0,0,0,0,0,msg,wp,lp);}
 else if(msg==0x20a||msg==0x1c||msg==0x82||(msg==0x201&&EditorOpen)||(msg==0x100&&EditorOpen&&(wp==27||wp==13)))MouseProbeWrite(ProbeWindowMessage,msg==0x20a?ProbeWindowWheel:ProbeAccepted,0,0,0,0,msg==0x20a?(short)(wp>>16):0,msg,wp,lp);
 if(!CustomKitP349Enabled){ReleaseEditorClip(false);return 0;}
 if((msg==0x1c&&wp)||msg==0x3||msg==0x5||msg==0x47||msg==0x7)RefreshEditorClip(true);
 if(msg==0x83a0){dispatchWheel(wp);return 1;}
 if((msg==8||(msg==0x1c&&!wp))&&SearchEditing){SearchEditing=false;FilterKey.ticket=0;}
 if(msg==7&&EditorOpen&&!InteractionBusy&&CustomKitP349EditorTrace.view&&canBrowse())drawTools();
 if(msg==0x1c&&!wp){WheelRemainder=0;PendingPosted=false;PendingDelta=0;EndDrag();++CustomKitP349InteractionTrace.focusLoss;MouseProbeWrite(ProbeState,ProbeFocusLoss,0,0,0,0,0);return 0;}
 if(msg==0x215){EndDrag();return 0;}
 if(msg==0x82){ResetInteraction(ProbeDestroyWindow);return 0;}
 if(msg==0x102&&SearchEditing&&EditorOpen&&editorForegroundOwner())return 1;
 if(msg==0x100&&browserKey(wp,lp))return 1;
 if(msg==0x100&&EditorOpen&&(wp==27||wp==13)&&(lp&0x40000000))return 1;
 if(msg==0x100&&wp==27&&EditorOpen){ResetInteraction(ProbeEscape);++CustomKitP349InteractionTrace.escapes;uiLine("run /Menu/BF2OECKXP/ui/actions/close.con");return 1;}
 if(msg==0x100&&wp==13&&EditorOpen){ResetInteraction(ProbeEnter);uiLine("run /Menu/BF2OECKXP/ui/actions/close.con");return 0;}
 if(msg==0x201&&EditorOpen){ScreenPoint point={(short)lp,(short)(lp>>16)};if(logicalPoint(hwnd,&point,false)){
  if(SearchEditing&&!(point.x>=(int)panelX(274)&&point.x<(int)panelX(340)&&point.y>=(int)panelY(150)&&point.y<(int)panelY(171)))SearchEditing=false;
  bool toggle=point.x>=(int)CustomKitP349LauncherLayoutTrace.appliedX&&point.x<(int)CustomKitP349LauncherLayoutTrace.appliedX+UiLauncherWidth&&point.y>=(int)CustomKitP349LauncherLayoutTrace.appliedY&&point.y<(int)CustomKitP349LauncherLayoutTrace.appliedY+UiLauncherHeight;
  if(!toggle&&!panelContains(point.x,point.y)){ResetInteraction(ProbeOutsideClick);uiLine("run /Menu/BF2OECKXP/ui/actions/close.con");}
 }return 0;}
 if(msg!=0x20a)return 0;++CustomKitP349InteractionTrace.wheels;CustomKitP349InteractionTrace.lastDelta=(short)(wp>>16);
 // DirectInput is the only wheel data source. While editing in foreground,
 // suppress the parallel window message without scrolling a second time.
 if(editorForegroundOwner()){++CustomKitP349CursorClipTrace.blockedWindowWheels;return 1;}return 0;
}
extern "C" __declspec(naked) void CustomKitP349OriginalWindow(){__asm{push ebp
 mov ebp,esp
 push esi
 mov esi,dword ptr [ebp+8]
 push 058DF47h
 ret}}
extern "C" __declspec(dllexport) U __stdcall CustomKitP349WindowWheelHook(U hwnd,U msg,U wp,U lp){
 if(WindowInteraction(hwnd,msg,wp,lp))return 0;
 typedef U (__stdcall* Native)(U,U,U,U);return ((Native)CustomKitP349OriginalWindow)(hwnd,msg,wp,lp);
}

// Read actual private state at an observation boundary, never the exported copy
// of EditorOpen. No native UI or input field is changed by this snapshot.
static void MouseProbeCapture(MouseProbeSnapshot* s){
 s->enabled=CustomKitP349Enabled;s->editorOpen=EditorOpen;s->view=CustomKitP349EditorTrace.view;s->interactionBusy=InteractionBusy;
 s->externalReady=CustomKitP349ExternalTrace.ready;s->externalGeneration=CustomKitP349ExternalTrace.generation;s->editorGeneration=CustomKitP349EditorTrace.generation;
 s->team=CustomKitP349EditorTrace.team;s->position=CustomKitP349EditorTrace.position;s->inputSession=InputSession;
 s->pendingGeneration=PendingGeneration;s->pendingSession=PendingSession;s->pendingShift=PendingShift;s->pendingDelta=PendingDelta;s->pendingPosted=PendingPosted;s->gameWindow=GameWindow;
 s->panelOffsetX=AppliedPanelOffsetX;s->panelOffsetY=AppliedPanelOffsetY;s->panelAvailable=PanelLayoutAvailable;s->editorOffset=EditorOffset;s->wheelRemainder=WheelRemainder;s->wheelRendering=WheelRendering;
 s->lastForeground=CustomKitP349NativeWheelTrace.lastForeground;s->lastLogicalReason=CustomKitP349NativeWheelTrace.lastReason;
 s->cursorX=CustomKitP349InteractionTrace.lastX;s->cursorY=CustomKitP349InteractionTrace.lastY;s->width=CustomKitP349InteractionTrace.width;s->height=CustomKitP349InteractionTrace.height;
}
