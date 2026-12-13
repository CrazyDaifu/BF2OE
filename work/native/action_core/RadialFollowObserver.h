#pragma once
// Command dispatch and optional diagnostics. No command injection,
// ammo writes, public input state or AIDLL changes.
// Nonzero OFF sentinel keeps this patchable datum in initialized raw bytes.
// A zero initializer places it in the virtual-only BSS tail; file-offset
// conversion there must never be used to configure an image.
extern "C" volatile u32 RadialFollowObserverMode=0x80000000u;
extern "C" long __cdecl _InterlockedIncrement(long volatile*);
#pragma intrinsic(_InterlockedIncrement)
static volatile long radial_follow_lock=0;
struct RadialFollowRow {
 volatile u32 sequence;
 u32 kind,ms,number,channel,player,result,stringValid;
 volatile char message[64];
};
struct RadialFollowTraceData {
 u32 magic,abi,rowBytes,capacity;
 volatile u32 total,dropped;
 RadialFollowRow rows[256];
};
extern "C" RadialFollowTraceData RadialFollowTrace={0x31464752,1,sizeof(RadialFollowRow),256,0,0};
extern "C" void __cdecl RadialFollowSendRecord(const u8*,u32,u32,u32);
extern "C" void __cdecl RadialFollowRecord(u32 kind,const u8* frame,u32 result){
 if(!frame)return;
 GestureDispatchRaw(kind,frame);
 if(RadialFollowObserverMode!=1)return;
 if(_InterlockedCompareExchange(&radial_follow_lock,1,0)!=0){_InterlockedIncrement((volatile long*)&RadialFollowTrace.dropped);return;}
 u32 index=RadialFollowTrace.total;
 // Bounded append: never wrap into rows being collected. Preserve the first
 // 256 calls; overflow has an explicit receipt, no silent loss.
 if(index>=256){_InterlockedIncrement((volatile long*)&RadialFollowTrace.dropped);_InterlockedExchange(&radial_follow_lock,0);return;}
 RadialFollowRow* row=&RadialFollowTrace.rows[index];
 row->sequence=0;row->kind=kind;row->ms=clock_ms();row->result=result;
 const u8* text=kind==1?frame+8:*(const u8**)(frame+12);
 row->number=*(const u32*)(frame+(kind==1?36:8));
 row->channel=kind==1?*(const u32*)(frame-0x18):*(const u32*)(frame+20);
 row->player=kind==1?*(const u32*)(frame-0x14):kind==3?(u32)GestureRequestPlayer(frame):*(const u32*)(frame+16);
 if(kind==3)row->channel=0; // logical local-request stream; no Player/channel at request arg10/14.
 row->stringValid=0;
 for(u32 i=0;i<64;i++)row->message[i]=0;
 if(text){
  u32 length=*(const u32*)(text+20),capacity=*(const u32*)(text+24);
  if(length>0&&length<64&&capacity>=length&&capacity<4096){
   const char* chars=capacity<16?(const char*)(text+4):*(const char**)(text+4);
   if(chars){row->stringValid=1;for(u32 i=0;i<length;i++){
    char c=chars[i];if(c<32||c>126){row->stringValid=0;break;}row->message[i]=c;
   }}
  }
 }
 row->sequence=index+1;RadialFollowTrace.total=index+1;
 _InterlockedExchange(&radial_follow_lock,0);
}
// Replaces the CALL [EAX+50] inside the original local wheel send loop.
// The original receiver, six arguments and return value are preserved.
extern "C" __declspec(naked) void RadialFollowSendHook(){
 __asm {
  // Caller already pushed six arguments. Tail-enter original virtual method
  // using a private return address; retain its original caller EBP.
  pop edx
  push edx
  // Save caller return below copied arguments, so original RET 18 cleans only
  // the copies. Original arguments are removed after observation.
  push dword ptr [esp+24]
  push dword ptr [esp+24]
  push dword ptr [esp+24]
  push dword ptr [esp+24]
  push dword ptr [esp+24]
  push dword ptr [esp+24]
  call dword ptr [eax+0x50]
  pushfd
  pushad
  mov ebx,esp
  sub esp,528
  and esp,-16
  fxsave [esp]
  // Preserve EBP from caller and store ESI/EDI in unused original argument
  // slots instead of touching caller local variables or public state.
  // Use dedicated recorder below for these two register facts.
  push edi
  push esi
  push eax
  push ebp
  call RadialFollowSendRecord
  add esp,16
  fxrstor [esp]
  mov esp,ebx
  popad
  popfd
  pop edx
  lea esp,[esp+24]
  mov byte ptr [ebp-4],0
  jmp edx
 }
}
extern "C" void __cdecl RadialFollowSendRecord(const u8* frame,u32 result,u32 channel,u32 player){
 // Construct the diagnostic frame in private stack memory; do not modify the
 // original string object, original call arguments, or caller's locals.
 volatile u8 copy[96];for(u32 i=0;i<96;i++)copy[i]=0;
 volatile u8* f=copy+32;for(u32 i=0;i<32;i++)f[8+i]=frame[8+i];
 *(u32*)(f-0x18)=channel;*(u32*)(f-0x14)=player;
 RadialFollowRecord(1,(const u8*)f,result);
}
// Direct dispatch branch only. A returned AL=1 from virtual50 is not acceptance.
extern "C" __declspec(naked) void RadialFollowDispatchHook(){
 __asm {
  pop edx
  push edx
  push dword ptr [esp+20]
  push dword ptr [esp+20]
  push dword ptr [esp+20]
  push dword ptr [esp+20]
  push dword ptr [esp+20]
  mov edx,fs:[0x30]
  mov edx,[edx+8]
  add edx,0x441d0
  call edx
  pushfd
  pushad
  mov ebx,esp
  sub esp,528
  and esp,-16
  fxsave [esp]
  push eax
  push ebp
  push 2
  call RadialFollowRecord
  add esp,12
  fxrstor [esp]
  mov esp,ebx
  popad
  popfd
  pop edx
  lea esp,[esp+20]
  jmp edx
 }
}

// X304: sibling virtual54 direct branch; preserve original five args/return.
extern "C" __declspec(naked) void RadialFollowRequestHook(){
 __asm {
  pop edx
  push edx
  push dword ptr [esp+20]
  push dword ptr [esp+20]
  push dword ptr [esp+20]
  push dword ptr [esp+20]
  push dword ptr [esp+20]
  mov edx,fs:[0x30]
  mov edx,[edx+8]
  add edx,0x441d0
  call edx
  pushfd
  pushad
  mov ebx,esp
  sub esp,528
  and esp,-16
  fxsave [esp]
  push eax
  push ebp
  push 3
  call RadialFollowRecord
  add esp,12
  fxrstor [esp]
  mov esp,ebx
  popad
  popfd
  pop edx
  lea esp,[esp+20]
  jmp edx
 }
}

extern "C" void __cdecl RadialLocalRequestRecord(const u8* frame,u32 result,u32 player,u32 number){
 volatile u8 copy[32];for(u32 i=0;i<32;i++)copy[i]=0;
 *(u32*)(copy+8)=number;*(const u8**)(copy+12)=frame-(number==17?0x20:0x3c);
 *(u32*)(copy+16)=player;*(u32*)(copy+20)=0;
 RadialFollowRecord(4,(const u8*)copy,result);
}

// Local virtual54 send; original six args/result retained, then original LEA.
extern "C" __declspec(naked) void RadialLocalAmmoHook(){
 __asm {
  pop edx
  push edx
  push dword ptr [esp+24]
  push dword ptr [esp+24]
  push dword ptr [esp+24]
  push dword ptr [esp+24]
  push dword ptr [esp+24]
  push dword ptr [esp+24]
  call dword ptr [ebx+0x54]
  pushfd
  pushad
  mov ebx,esp
  sub esp,528
  and esp,-16
  fxsave [esp]
  push 17
  push esi
  push eax
  push ebp
  call RadialLocalRequestRecord
  add esp,16
  fxrstor [esp]
  mov esp,ebx
  popad
  popfd
  pop edx
  lea esp,[esp+24]
  lea ecx,[ebp-0x20]
  jmp edx
 }
}

// Local virtual54 send; original six args/result retained, then original LEA.
extern "C" __declspec(naked) void RadialLocalMedicHook(){
 __asm {
  pop edx
  push edx
  push dword ptr [esp+24]
  push dword ptr [esp+24]
  push dword ptr [esp+24]
  push dword ptr [esp+24]
  push dword ptr [esp+24]
  push dword ptr [esp+24]
  call dword ptr [ebx+0x54]
  pushfd
  pushad
  mov ebx,esp
  sub esp,528
  and esp,-16
  fxsave [esp]
  push 6
  push esi
  push eax
  push ebp
  call RadialLocalRequestRecord
  add esp,16
  fxrstor [esp]
  mov esp,ebx
  popad
  popfd
  pop edx
  lea esp,[esp+24]
  lea ecx,[ebp-0x3c]
  jmp edx
 }
}

// Preserve the verified six-byte original prologue before observing arguments.
// EBP+08 number, +0C EngineString*, +10 sender, +14 channel are the same
// arguments inspected by the old downstream observer. Original native gates run next.
static void __cdecl RadialPrimaryEntryRecord(const u8* frame){
 if(!frame)return;
 void* manager=*engine<void**>(0xa08f60);void* player=manager?method<PtrMethod>(manager,0x30)(manager):0;
 if(!player||*(void**)(frame+16)!=player)return;
 RadialFollowRecord(5,frame,0);
}
extern "C" __declspec(naked) void RadialPrimaryEntryHook(){
 __asm {
  push ebp
  mov ebp,esp
  sub esp,44h
  pushfd
  pushad
  mov ebx,esp
  sub esp,528
  and esp,-16
  fxsave [esp]
  push ebp
  call RadialPrimaryEntryRecord
  add esp,4
  fxrstor [esp]
  mov esp,ebx
  popad
  popfd
  push 04C5186h
  ret
 }
}
