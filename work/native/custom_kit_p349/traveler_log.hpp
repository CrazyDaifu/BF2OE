// One bounded latest Traveler transaction, beside the actual process EXE.
// The caller supplies copied names and scalar snapshots while objects are live.
// This file never dereferences a game object or changes a gameplay decision.
struct TravelerLogObject {
 U address,id,temp,parent,flags,exiting,observed;
};
// Copied scalar evidence for reason40. No later log-time object dereferences.
struct TravelerLogAmmo {U phase,slot,item,itemId,itemTemplate,iface,component,vtable,owner,source,temp,linkedLength,rejection,sourceSlot;};
struct TravelerLogSnapshot {
 U ticket,epoch,result,reason,destinationClass,attachCaller;
 TravelerLogObject actor,oldKit,incoming,oldAux,newAux,badParent,badChild;
 char kitName[64],primaryName[64],secondaryName[64];
 TravelerLogAmmo ammo;
};
struct TravelerLogStats {
 U magic,version,attempts,writes,disabled,busy,apiErrors,pathErrors,openErrors,writeErrors;
 U lastError,lastPid,lastTick,lastTicket,lastEpoch,lastStage;
};
extern "C" __declspec(dllexport) TravelerLogStats CustomKitP349TravelerLogTrace={0x314c5654,1};
typedef U (__stdcall* TravelerLogModule)(const char*);
typedef U (__stdcall* TravelerLogProc)(U,const char*);
typedef U (__stdcall* TravelerLogModulePath)(U,unsigned short*,U);
typedef int (__stdcall* TravelerLogDirectory)(const unsigned short*,void*);
typedef void* (__stdcall* TravelerLogOpen)(const unsigned short*,U,U,void*,U,U,void*);
typedef int (__stdcall* TravelerLogWriteFile)(void*,const void*,U,U*,void*);
typedef int (__stdcall* TravelerLogClose)(void*);
typedef U (__stdcall* TravelerLogScalar)();
static TravelerLogModulePath TravelerLogReadModulePath=0;
static TravelerLogDirectory TravelerLogCreateDirectory=0;
static TravelerLogOpen TravelerLogCreateFile=0;
static TravelerLogWriteFile TravelerLogWriteBytes=0;
static TravelerLogClose TravelerLogCloseFile=0;
static TravelerLogScalar TravelerLogReadError=0,TravelerLogReadPid=0,TravelerLogReadTick=0;
static bool TravelerLogBusy=false;
// The synchronous commit owns these small static buffers. No large game-stack
// frame, allocation, CRT, global hook, exception handler or periodic polling.
static unsigned short TravelerLogPath[1024];
static char TravelerLogText[4096];
static U TravelerLogLength=0;
static bool TravelerLogOverflow=false;
struct TravelerLogScope {TravelerLogScope(){TravelerLogBusy=true;}~TravelerLogScope(){TravelerLogBusy=false;}};
static bool TravelerLogResolve(){
 if(TravelerLogReadModulePath&&TravelerLogCreateDirectory&&TravelerLogCreateFile&&TravelerLogWriteBytes&&TravelerLogCloseFile&&TravelerLogReadError&&TravelerLogReadPid&&TravelerLogReadTick)return true;
 TravelerLogModule module=*(TravelerLogModule*)0x87f148;TravelerLogProc proc=*(TravelerLogProc*)0x87f14c;
 if(!module||!proc)return false;U kernel=module("kernel32.dll");if(!kernel)return false;
 TravelerLogReadModulePath=(TravelerLogModulePath)proc(kernel,"GetModuleFileNameW");
 TravelerLogCreateDirectory=(TravelerLogDirectory)proc(kernel,"CreateDirectoryW");
 TravelerLogCreateFile=(TravelerLogOpen)proc(kernel,"CreateFileW");
 TravelerLogWriteBytes=(TravelerLogWriteFile)proc(kernel,"WriteFile");
 TravelerLogCloseFile=(TravelerLogClose)proc(kernel,"CloseHandle");
 TravelerLogReadError=(TravelerLogScalar)proc(kernel,"GetLastError");
 TravelerLogReadPid=(TravelerLogScalar)proc(kernel,"GetCurrentProcessId");
 TravelerLogReadTick=(TravelerLogScalar)proc(kernel,"GetTickCount");
 return TravelerLogReadModulePath&&TravelerLogCreateDirectory&&TravelerLogCreateFile&&TravelerLogWriteBytes&&TravelerLogCloseFile&&TravelerLogReadError&&TravelerLogReadPid&&TravelerLogReadTick;
}
static void TravelerLogCharacter(char value){if(TravelerLogLength<sizeof(TravelerLogText))TravelerLogText[TravelerLogLength++]=value;else TravelerLogOverflow=true;}
static void TravelerLogLiteral(const char* text){while(*text)TravelerLogCharacter(*text++);}
static void TravelerLogUnsigned(U value){char digits[10];U count=0;do{digits[count++]=(char)('0'+value%10u);value/=10u;}while(value);while(count)TravelerLogCharacter(digits[--count]);}
static void TravelerLogHex(U value){TravelerLogLiteral("0x");for(U shift=32;shift;){shift-=4;TravelerLogCharacter("0123456789ABCDEF"[(value>>shift)&15u]);}}
static void TravelerLogName(const char* text){
 // Render arbitrary call-name bytes as an ASCII-safe field, including line
 // controls. Names cannot inject a fake phase/identity into the diagnostic.
 if(text)for(U n=0;n<64&&text[n];++n){B value=(B)text[n];if(value>=32&&value<=126&&value!='\\')TravelerLogCharacter((char)value);else{TravelerLogLiteral("\\x");TravelerLogCharacter("0123456789ABCDEF"[value>>4]);TravelerLogCharacter("0123456789ABCDEF"[value&15]);}}
}
static void TravelerLogValue(const char* name,U value,bool hex=false){TravelerLogLiteral(name);TravelerLogCharacter('=');if(hex)TravelerLogHex(value);else TravelerLogUnsigned(value);TravelerLogLiteral("\r\n");}
static void TravelerLogIdentity(const char* name,const TravelerLogObject& value){
 TravelerLogLiteral(name);TravelerLogLiteral(": observed=");TravelerLogUnsigned(value.observed);
 TravelerLogLiteral(" address=");TravelerLogHex(value.address);TravelerLogLiteral(" id=");TravelerLogUnsigned(value.id);
 TravelerLogLiteral(" template=");TravelerLogHex(value.temp);TravelerLogLiteral(" parent=");TravelerLogHex(value.parent);
 TravelerLogLiteral(" flags=");TravelerLogHex(value.flags);TravelerLogLiteral(" exiting=");TravelerLogUnsigned(value.exiting);TravelerLogLiteral("\r\n");
}
static bool TravelerLogAppendPath(U& length,const char* suffix){
 for(U n=0;suffix[n];++n){if(length+1>=1024){CustomKitP349TravelerLogTrace.lastError=206;return false;}TravelerLogPath[length++]=(B)suffix[n];}TravelerLogPath[length]=0;return true;
}
static bool TravelerLogDirectoryOkay(){
 if(TravelerLogCreateDirectory(TravelerLogPath,0))return true;
 U error=TravelerLogReadError();if(error==183)return true;CustomKitP349TravelerLogTrace.lastError=error;return false;
}
static bool TravelerLogPreparePath(){
 U length=TravelerLogReadModulePath(0,TravelerLogPath,1024);if(!length||length>=1024){CustomKitP349TravelerLogTrace.lastError=length>=1024?206:TravelerLogReadError();return false;}
 while(length&&TravelerLogPath[length-1]!='\\'&&TravelerLogPath[length-1]!='/')--length;
 if(!length){CustomKitP349TravelerLogTrace.lastError=161;return false;}TravelerLogPath[length]=0;
 if(!TravelerLogAppendPath(length,"BF2OE")||!TravelerLogDirectoryOkay())return false;
 if(!TravelerLogAppendPath(length,"\\logs")||!TravelerLogDirectoryOkay())return false;
 if(!TravelerLogAppendPath(length,"\\BF2OE.Traveler.txt")){CustomKitP349TravelerLogTrace.lastError=206;return false;}return true;
}
static bool TravelerLogWrite(bool enabled,const char* phase,const TravelerLogSnapshot& snapshot){
 if(!enabled){++CustomKitP349TravelerLogTrace.disabled;return false;}
 if(TravelerLogBusy){++CustomKitP349TravelerLogTrace.busy;return false;}TravelerLogScope scope;++CustomKitP349TravelerLogTrace.attempts;
 if(!TravelerLogResolve()){++CustomKitP349TravelerLogTrace.apiErrors;CustomKitP349TravelerLogTrace.lastError=127;return false;}
 CustomKitP349TravelerLogTrace.lastError=0;CustomKitP349TravelerLogTrace.lastPid=TravelerLogReadPid();CustomKitP349TravelerLogTrace.lastTick=TravelerLogReadTick();CustomKitP349TravelerLogTrace.lastTicket=snapshot.ticket;CustomKitP349TravelerLogTrace.lastEpoch=snapshot.epoch;
 U stage=2166136261u;if(phase)for(U n=0;n<64&&phase[n];++n)stage=(stage^(B)phase[n])*16777619u;CustomKitP349TravelerLogTrace.lastStage=stage;
 if(!TravelerLogPreparePath()){++CustomKitP349TravelerLogTrace.pathErrors;return false;}
 TravelerLogLength=0;TravelerLogOverflow=false;TravelerLogLiteral("BF2OE.Traveler/2\r\nphase=");TravelerLogName(phase);TravelerLogLiteral("\r\n");
 TravelerLogValue("pid",CustomKitP349TravelerLogTrace.lastPid);TravelerLogValue("tick",CustomKitP349TravelerLogTrace.lastTick);TravelerLogValue("ticket",snapshot.ticket);TravelerLogValue("epoch",snapshot.epoch);TravelerLogValue("result",snapshot.result);TravelerLogValue("reason",snapshot.reason);TravelerLogValue("destinationClass",snapshot.destinationClass);
 TravelerLogLiteral("kitName=");TravelerLogName(snapshot.kitName);TravelerLogLiteral("\r\nprimaryName=");TravelerLogName(snapshot.primaryName);TravelerLogLiteral("\r\nsecondaryName=");TravelerLogName(snapshot.secondaryName);TravelerLogLiteral("\r\n");
 TravelerLogValue("ammoPhase",snapshot.ammo.phase);TravelerLogValue("ammoSlot",snapshot.ammo.slot);TravelerLogValue("ammoRejection",snapshot.ammo.rejection);
 TravelerLogValue("ammoItem",snapshot.ammo.item,true);TravelerLogValue("ammoItemId",snapshot.ammo.itemId);TravelerLogValue("ammoItemTemplate",snapshot.ammo.itemTemplate,true);TravelerLogValue("ammoInterface",snapshot.ammo.iface,true);
 TravelerLogValue("ammoComponent",snapshot.ammo.component,true);TravelerLogValue("ammoVtable",snapshot.ammo.vtable,true);TravelerLogValue("ammoOwner",snapshot.ammo.owner,true);
 TravelerLogValue("ammoSharedSource",snapshot.ammo.source,true);TravelerLogValue("ammoSharedSourceSlot",snapshot.ammo.sourceSlot);TravelerLogValue("ammoTemplate",snapshot.ammo.temp,true);TravelerLogValue("ammoLinkedNameLength",snapshot.ammo.linkedLength);
 TravelerLogIdentity("actor",snapshot.actor);TravelerLogIdentity("oldKit",snapshot.oldKit);TravelerLogIdentity("incoming",snapshot.incoming);TravelerLogIdentity("oldAux",snapshot.oldAux);TravelerLogIdentity("newAux",snapshot.newAux);
 TravelerLogValue("attachCaller",snapshot.attachCaller,true);TravelerLogIdentity("badParent",snapshot.badParent);TravelerLogIdentity("badChild",snapshot.badChild);
 if(TravelerLogOverflow){++CustomKitP349TravelerLogTrace.writeErrors;CustomKitP349TravelerLogTrace.lastError=122;return false;}
 // CREATE_ALWAYS truncates the previous phase/transaction. Close hands the
 // bounded record to Windows; a process crash needs no physical disk flush.
 void* file=TravelerLogCreateFile(TravelerLogPath,0x40000000u,1,0,2,0x80,0);
 if(file==(void*)0xffffffffu){++CustomKitP349TravelerLogTrace.openErrors;CustomKitP349TravelerLogTrace.lastError=TravelerLogReadError();return false;}
 U written=0;bool okay=TravelerLogWriteBytes(file,TravelerLogText,TravelerLogLength,&written,0)!=0&&written==TravelerLogLength;
 U error=okay?0:TravelerLogReadError();if(!okay&&!error)error=29;
 if(!TravelerLogCloseFile(file)){if(okay)error=TravelerLogReadError();okay=false;}
 if(!okay){++CustomKitP349TravelerLogTrace.writeErrors;CustomKitP349TravelerLogTrace.lastError=error;return false;}
 ++CustomKitP349TravelerLogTrace.writes;return true;
}
