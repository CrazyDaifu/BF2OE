// R2: editor ownership follows the native editor and foreground game window.
// OS cursor position is not the BF2 software cursor and never gates DI wheel.
struct CursorClipStats {
 U magic,version,bytes,owned,priorValid,hwnd,acquires,updates,restores,releases,failures,lastReason,apiMask,lastForeground,blockedWindowWheels,lastMessage;
 ClientRect prior,current;
};
static_assert(sizeof(CursorClipStats)==96,"cursor clip trace ABI");
extern "C" __declspec(dllexport) CursorClipStats CustomKitP349CursorClipTrace={0x31504343,1,96};
enum CursorClipReason {ClipReady=0,ClipApiMissing=1,ClipPriorFailed=2,ClipClientFailed=3,ClipToScreenFailed=4,ClipEmptyClient=5,ClipApplyFailed=6,ClipRestoreFailed=7,ClipReleaseFailed=8,ClipForegroundLost=9};
typedef int (__stdcall* ClipCursorApi)(const ClientRect*);
typedef int (__stdcall* GetClipApi)(ClientRect*);
static ToClient ClientToScreenApi=0;
static ClipCursorApi SetCursorClip=0;
static GetClipApi ReadCursorClip=0;
static bool ClipBusy=false;

static bool resolveForegroundApi(){
 if(ActiveWindow&&RootWindow)return true;
 typedef U (__stdcall* Module)(const char*);typedef U (__stdcall* Proc)(U,const char*);
 U module=(*(Module*)0x87f148)("user32.dll");if(!module)return false;Proc proc=*(Proc*)0x87f14c;
 if(!ActiveWindow)ActiveWindow=(Foreground)proc(module,"GetForegroundWindow");
 if(!RootWindow)RootWindow=(Ancestor)proc(module,"GetAncestor");
 return ActiveWindow!=0;
}
static bool foregroundGameWindow(){
 CustomKitP349NativeWheelTrace.lastWindow=GameWindow;
 if(!GameWindow||!resolveForegroundApi()){CustomKitP349NativeWheelTrace.lastReason=1;return false;}
 U foreground=ActiveWindow();CustomKitP349NativeWheelTrace.lastForeground=foreground;CustomKitP349CursorClipTrace.lastForeground=foreground;
 if(foreground!=GameWindow){U root=RootWindow?RootWindow(GameWindow,2):0;if(!root||root!=RootWindow(foreground,2)){CustomKitP349NativeWheelTrace.lastReason=2;return false;}}
 CustomKitP349NativeWheelTrace.lastReason=0;return true;
}
static U CursorProbeReason=0;
static bool editorForegroundOwner(){
 CursorProbeReason=0;
 if(!CustomKitP349Enabled||!EditorOpen){CursorProbeReason=6;return false;}
 if(!PanelLayoutAvailable){CursorProbeReason=8;return false;}
 if(!GameWindow){CursorProbeReason=1;return false;}
 if(!foregroundGameWindow()){CursorProbeReason=CustomKitP349NativeWheelTrace.lastReason==1?2:7;return false;}
 return true;
}
static bool resolveCursorClipApi(){
 if(ClientSize&&ClientToScreenApi&&SetCursorClip&&ReadCursorClip)return true;
 typedef U (__stdcall* Module)(const char*);typedef U (__stdcall* Proc)(U,const char*);
 U module=(*(Module*)0x87f148)("user32.dll");if(!module)return false;Proc proc=*(Proc*)0x87f14c;
 if(!ClientSize)ClientSize=(GetRect)proc(module,"GetClientRect");
 if(!ClientToScreenApi)ClientToScreenApi=(ToClient)proc(module,"ClientToScreen");
 if(!SetCursorClip)SetCursorClip=(ClipCursorApi)proc(module,"ClipCursor");
 if(!ReadCursorClip)ReadCursorClip=(GetClipApi)proc(module,"GetClipCursor");
 CustomKitP349CursorClipTrace.apiMask=(ActiveWindow?1:0)|(RootWindow?2:0)|(ClientSize?4:0)|(ClientToScreenApi?8:0)|(SetCursorClip?16:0)|(ReadCursorClip?32:0);
 return ClientSize&&ClientToScreenApi&&SetCursorClip&&ReadCursorClip;
}
static void ClipFailure(U reason){++CustomKitP349CursorClipTrace.failures;CustomKitP349CursorClipTrace.lastReason=reason;}
static void ReleaseEditorClip(bool focusLost){
 CursorClipStats& trace=CustomKitP349CursorClipTrace;
 if(trace.owned){
  bool restore=!focusLost&&trace.priorValid&&foregroundGameWindow();
  if(!SetCursorClip||!SetCursorClip(restore?&trace.prior:0)){ClipFailure(restore?ClipRestoreFailed:ClipReleaseFailed);return;}
  // Alt-Tab may complete during the API call. Never leave a restored game
  // rectangle applied after foreground has already moved to another app.
  bool lostDuringRestore=restore&&!foregroundGameWindow();
  if(lostDuringRestore){if(!SetCursorClip(0)){ClipFailure(ClipReleaseFailed);return;}++trace.releases;}
  trace.owned=0;trace.hwnd=0;if(restore)++trace.restores;else ++trace.releases;
  trace.current=ClientRect();trace.lastReason=focusLost||lostDuringRestore?ClipForegroundLost:ClipReady;
 }
 // A focus transition keeps the original entry clip for a later reacquire.
 // Closing while background never restores that game clip onto the desktop.
 if(!focusLost||!EditorOpen)trace.priorValid=0;
}
static void RefreshEditorClip(bool force){
 if(ClipBusy)return;ClipBusy=true;CursorClipStats& trace=CustomKitP349CursorClipTrace;
 if(!CustomKitP349Enabled||!EditorOpen||!PanelLayoutAvailable){ReleaseEditorClip(false);ClipBusy=false;return;}
 if(!editorForegroundOwner()){ReleaseEditorClip(true);ClipBusy=false;return;}
 if(trace.owned&&trace.hwnd==GameWindow&&!force){ClipBusy=false;return;}
 if(!resolveCursorClipApi()){ClipFailure(ClipApiMissing);ClipBusy=false;return;}
 if(!trace.priorValid){if(!ReadCursorClip(&trace.prior)){ClipFailure(ClipPriorFailed);ClipBusy=false;return;}trace.priorValid=1;}
 ClientRect client={};
 if(!ClientSize(GameWindow,&client)){ClipFailure(ClipClientFailed);ClipBusy=false;return;}
 if(client.right<=client.left||client.bottom<=client.top){ReleaseEditorClip(true);ClipFailure(ClipEmptyClient);ClipBusy=false;return;}
 ScreenPoint first={client.left,client.top},last={client.right,client.bottom};
 if(!ClientToScreenApi(GameWindow,&first)||!ClientToScreenApi(GameWindow,&last)){ClipFailure(ClipToScreenFailed);ClipBusy=false;return;}
 ClientRect wanted={first.x,first.y,last.x,last.y};
 if(trace.owned&&trace.hwnd==GameWindow&&wanted.left==trace.current.left&&wanted.top==trace.current.top&&wanted.right==trace.current.right&&wanted.bottom==trace.current.bottom){ClipBusy=false;return;}
 if(!SetCursorClip(&wanted)){ClipFailure(ClipApplyFailed);ClipBusy=false;return;}
 if(trace.owned)++trace.updates;else ++trace.acquires;
 trace.owned=1;trace.hwnd=GameWindow;trace.current=wanted;trace.lastReason=ClipReady;
 if(!foregroundGameWindow())ReleaseEditorClip(true);
 ClipBusy=false;
}
