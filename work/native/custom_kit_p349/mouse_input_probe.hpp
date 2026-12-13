// 4.8.3 diagnostic candidate only. Fixed memory; no input writes, allocation or I/O.
// +0x30 is deliberately opaque. It is an observed native gate, not an acquire flag.
struct MouseProbeSnapshot {
 U enabled,editorOpen,view,interactionBusy,externalReady,externalGeneration;
 U editorGeneration,team,position,inputSession,pendingGeneration,pendingSession,pendingShift;
 int pendingDelta;U pendingPosted,gameWindow;int panelOffsetX,panelOffsetY;
 U panelAvailable,editorOffset;int wheelRemainder;U wheelRendering,lastForeground,lastLogicalReason;
 int cursorX,cursorY;U width,height;
};
struct MouseProbeRecord {
 U sequence,event,reason,tick,device,hresult,count,wheels;int delta;U aux0,aux1,aux2;
 MouseProbeSnapshot state;
};
struct MouseProbeStats {
 U magic,version,bytes,headerBytes,capacity,stride;
 volatile U publishedSequence,dropped,writerBusy,getDataCalls,acquireCalls;
 U lastHRESULT,lastCount,lastWheelCount;int lastWheelDelta;
 U lastDevice,lastOpaque30,lastDirectInput,windowMessages,nativeWheelCalls,resets,stateChanges,lastEvent,lastReason;
 MouseProbeSnapshot current;
 MouseProbeRecord ring[256];
};
static_assert(sizeof(MouseProbeSnapshot)==112,"mouse probe snapshot ABI");
static_assert(sizeof(MouseProbeRecord)==160,"mouse probe record ABI");
static_assert(sizeof(MouseProbeStats)==41168,"mouse probe trace ABI");
extern "C" __declspec(dllexport) volatile MouseProbeStats MouseInputProbeTrace={0x3150494d,1,41168,208,256,160};
enum MouseProbeEvent {ProbeGetData=1,ProbeAcquire=2,ProbeNativeWheel=3,ProbeWindowMessage=4,ProbeDispatch=5,ProbeReset=6,ProbeState=7};
enum MouseProbeReason {
 ProbeAccepted=0,ProbeDisabled=1,ProbeClosed=2,ProbeNoView=3,ProbeNotReady=4,ProbeBusy=5,ProbeCount=6,
 ProbeCursor=7,ProbeApi=8,ProbeNoWheel=9,ProbePostFailed=10,ProbePosted=11,ProbeCoalesced=12,
 ProbeNoPending=13,ProbePendingSession=14,ProbeCurrentSession=15,ProbeGeneration=16,ProbeScrollRejected=17,
 ProbeFocusLoss=18,ProbeWindowWheel=19,
 ProbeResetEditor=32,ProbeResetContext=33,ProbeOpenCommand=34,ProbeCloseCommand=35,ProbeReceive=36,
 ProbeDestroyWindow=37,ProbeEscape=38,ProbeEnter=39,ProbeOutsideClick=40
};
static void MouseProbeCapture(MouseProbeSnapshot*);
static bool MouseProbeTryLock(){U result;__asm{mov ecx,offset MouseInputProbeTrace
 xor eax,eax
 mov edx,1
 lock cmpxchg dword ptr [ecx+32],edx
 mov result,eax}
 if(!result)return true;
 __asm{mov ecx,offset MouseInputProbeTrace
 lock inc dword ptr [ecx+28]}
 return false;
}
static void MouseProbeUnlock(){__asm{mov ecx,offset MouseInputProbeTrace
 xor eax,eax
 xchg dword ptr [ecx+32],eax}}
static bool MouseProbeSnapshotChanged(const MouseProbeSnapshot* state){
 const U* src=(const U*)state;const volatile U* dst=(const volatile U*)&MouseInputProbeTrace.current;
 // Cursor movement alone is ordinary input, not a Kit state transition.
 for(U i=0;i<sizeof(*state)/4;i++)if(i!=24&&i!=25&&src[i]!=dst[i])return true;return false;
}
static void MouseProbeWrite(U event,U reason,U device,U hr,U count,U wheels,int delta,U aux0=0,U aux1=0,U aux2=0,bool meaningful=true){
 if(!MouseProbeTryLock())return;
 MouseProbeSnapshot state;MouseProbeCapture(&state);bool changed=MouseProbeSnapshotChanged(&state);
 if(changed)++MouseInputProbeTrace.stateChanges;
 const U* src=(const U*)&state;volatile U* dst=(volatile U*)&MouseInputProbeTrace.current;
 for(U i=0;i<sizeof(state)/4;i++)dst[i]=src[i];
 if(meaningful||changed){
  U sequence=MouseInputProbeTrace.publishedSequence+1;if(!sequence)sequence=1;
  volatile MouseProbeRecord* record=&MouseInputProbeTrace.ring[(sequence-1)&255];record->sequence=0;
  record->event=event;record->reason=reason;record->tick=clock_ms();record->device=device;record->hresult=hr;
  record->count=count;record->wheels=wheels;record->delta=delta;record->aux0=aux0;record->aux1=aux1;record->aux2=aux2;
  dst=(volatile U*)&record->state;for(U i=0;i<sizeof(state)/4;i++)dst[i]=src[i];
  record->sequence=sequence;MouseInputProbeTrace.lastEvent=event;MouseInputProbeTrace.lastReason=reason;
  MouseInputProbeTrace.publishedSequence=sequence;
 }
 MouseProbeUnlock();
}
static void MouseProbeWheelSummary(U count,U* wheels,int* delta){
 *wheels=0;*delta=0;if(count>128)return;
 const U* events=(const U*)0xa054e0;
 for(U i=0;i<count;i++)if(events[5*i]==8){int value=(int)events[5*i+1];if(value>=-32768&&value<=32767){++*wheels;*delta+=value;}}
}
extern "C" __declspec(dllexport) void __cdecl MouseInputProbeGetData(U device,U hr,U count){
 ++MouseInputProbeTrace.getDataCalls;U wheels=0;int delta=0;if((int)hr>=0)MouseProbeWheelSummary(count,&wheels,&delta);
 MouseInputProbeTrace.lastHRESULT=hr;MouseInputProbeTrace.lastCount=count;MouseInputProbeTrace.lastWheelCount=wheels;MouseInputProbeTrace.lastWheelDelta=delta;
 MouseInputProbeTrace.lastDevice=device;MouseInputProbeTrace.lastOpaque30=*(B*)(device+0x30);MouseInputProbeTrace.lastDirectInput=field(device,0xd0);
 MouseProbeWrite(ProbeGetData,count>128?ProbeCount:ProbeAccepted,device,hr,count,wheels,delta,MouseInputProbeTrace.lastOpaque30,MouseInputProbeTrace.lastDirectInput,0,hr!=0||wheels!=0||count>128);
}
extern "C" __declspec(dllexport) void __cdecl MouseInputProbeAcquire(U device,U hr){
 ++MouseInputProbeTrace.acquireCalls;MouseProbeWrite(ProbeAcquire,ProbeAccepted,device,hr,0,0,0,*(B*)(device+0x30),field(device,0xd0));
}
extern "C" __declspec(dllexport,naked) void MouseInputProbeGetDataHook(){__asm{
 call dword ptr [ecx+28h]
 pushfd
 pushad
 push dword ptr [ebp+8]
 push eax
 push esi
 call MouseInputProbeGetData
 add esp,12
 popad
 popfd
 cmp eax,08007001eh
 push 06d8610h
 ret
}}
extern "C" __declspec(dllexport,naked) void MouseInputProbeAcquireHook(){__asm{
 call dword ptr [ecx+1ch]
 pushfd
 pushad
 push eax
 push esi
 call MouseInputProbeAcquire
 add esp,8
 popad
 popfd
 test eax,eax
 push 06d8648h
 ret
}}
