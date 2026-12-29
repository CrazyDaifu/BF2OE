// P3.4 native window-message bridge. No Windows hook installation or DLL injection.
struct InteractionStats {U magic,version,calls,wheels,handled,ignored,busy,opened,offset,visibleStart,visibleEnd,count;int lastDelta,lastX,lastY;U width,height,lastMessage,scrolls,boundaries,escapes,focusLoss;};
extern "C" {__declspec(dllexport) InteractionStats CustomKitP349InteractionTrace={0x34495843,1};}
static bool SearchEditing=false;
static bool EditorOpen=false,WheelRendering=false,InteractionBusy=false;
static U EditorOffset=0;static int WheelRemainder=0;
static U InputSession=1,GameWindow=0,PendingGeneration=0,PendingSession=0,PendingShift=0;static int PendingDelta=0;static bool PendingPosted=false,DragActive=false;static U DragWindow=0,DragAnchor=0;
static bool NativeDragOwned=false,NativeLeft=false;static U NativeDragSession=0,NativeDragLastPoint=0;
static void EndDrag();static void updateToggle();
static void RefreshEditorClip(bool=false);static void ReleaseEditorClip(bool);
static void ResetInteraction(U reason){SearchEditing=false;++MouseInputProbeTrace.resets;MouseProbeWrite(ProbeReset,reason,0,0,0,0,0);++InputSession;NativeDragOwned=false;NativeLeft=false;PendingDelta=0;PendingPosted=false;EndDrag();EditorOpen=false;ReleaseEditorClip(reason==ProbeDestroyWindow);EditorOffset=0;WheelRemainder=0;CustomKitP349InteractionTrace.opened=0;CustomKitP349InteractionTrace.offset=0;MouseProbeWrite(ProbeState,reason,0,0,0,0,0);}
static const char* slotCaption(U);
static int compareEquipmentNames(const char*,const char*);
static void readableName(TextBuffer*,const char*,U=42);
static void equipmentDisplayName(TextBuffer*,DirectoryRow*,U);
static void renderInteraction(bool updateSidebar);
static void RenderUiRules(bool);
static bool renderRowInteraction(U,DirectoryRow*,bool);
static void showEditor(U);
static bool syncEditor();
