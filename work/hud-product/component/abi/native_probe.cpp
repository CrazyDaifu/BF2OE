// Isolated native-machine harness, NOT a game integration test. Compile only by
// default. Deliberately defines observers instead of linking diagnostic_dll.cpp.
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "live_stubs.hpp"
#if !defined(_M_IX86)
#error x86 only
#endif
extern "C" {
void ProbeCase(); void FinishEntry(); void FinishSibling(); void FinishEpilogue(); void FinishDraw(); void MockDraw();
void FinishFast(); void FinishSlow(); void FinishUploadNull(); void FinishUploadCopy();
DWORD Quad[64]={};
DWORD FastCalls=0,SlowCalls=0,UploadCalls=0,BranchTaken=0,ObserverOK=0;
DWORD SplitEntryCalls=0,SplitExitCalls=0,ContinueSplitEntry=0,ContinueSplitExit=0;
DWORD ContinueSlow=0,ContinueUploadNull=0,ContinueUploadCopy=0;
DWORD ProbeKind=0,ProbeResidue=0,HarnessStack=0;
DWORD ProbeOutcome=0,CorrectiveCalls=0,AccountingCalls=0,LastErrorAfter=0;
__declspec(align(16)) BYTE FakeStack[4096]={};
__declspec(align(16)) BYTE HarnessFx[512]={},BeforeFx[512]={},AfterFx[512]={},DrawFx[512]={},SeedXmm[128]={};
DWORD BeforeRegs[9]={},AfterRegs[9]={};
WORD SeedControl=0x027f; DWORD SeedMxcsr=0x3f80,CleanMxcsr=0x1f80;
DWORD EntryCalls=0,ExitCalls=0,DrawCalls=0,NativeCalls=0,DrawArgsOK=0;
DWORD Node[3]={0x12345678,0,0},Renderer[4]={},FakeDevice[1]={},Vtable[82]={};
volatile LONG HudStubActive=0;
DWORD ContinueEntry=0,ContinueSibling=0,ContinueEpilogue=0,ContinueDrawEnd=0;
}
static bool SameFP(const BYTE* a,const BYTE* b) {
 // Compare architecturally defined bytes only, not reserved padding.
 if(memcmp(a,b,5)||memcmp(a+6,b+6,26))return false;
 for(unsigned i=0;i<8;++i)if(memcmp(a+32+16*i,b+32+16*i,10))return false;
 return !memcmp(a+160,b+160,128); // XMM0-7
}
static bool Check(DWORD kind) {
 DWORD expected[9];memcpy(expected,BeforeRegs,sizeof expected);
 if(kind==9){expected[5]=13;expected[6]=Node[2];}
 if(kind==10){expected[7]=13;expected[6]=4;}
 if(kind==0){expected[3]-=4;expected[5]=Node[0];expected[6]=BeforeRegs[1];}
 if(kind==1||kind==2)expected[8]=(expected[8]&~0x8d5u)|(kind==1?0x44u:0u);
 if(kind==3&&!ProbeOutcome){expected[7]=0x8876086c;expected[6]=0xdead0033;expected[5]=0xdead0022;expected[8]=(expected[8]&~0xcd5u)|(0xc93u&0xcd5u);}
 if(kind==3&&ProbeOutcome)expected[7]=ProbeOutcome==1?0:0x8876086c;
 if(kind==4){expected[2]=0x12341234;expected[3]+=0x3c;}
 if(kind==5||kind==6){expected[1]-=1;expected[8]=(expected[8]&~0x8d5u)|(kind==6?0x44u:0u);}
 if(kind==7||kind==8){expected[8]=(expected[8]&~0x8d5u)|(kind==7?0x44u:0x4u);if(kind==8)expected[5]=Quad[0x60/4];}
 for(unsigned i=0;i<8;++i)if(expected[i]!=AfterRegs[i]){printf("GPR/ESP mismatch case=%lu residue=%lu index=%u expected=%08lx actual=%08lx\n",kind,ProbeResidue,i,expected[i],AfterRegs[i]);return false;}
 if(((expected[8]^AfterRegs[8])&0xcd5u)!=0){puts("EFLAGS mismatch");return false;}
 if(!SameFP(BeforeFx,AfterFx)){puts("x87/XMM/FCW/FSW/tag/MXCSR mismatch");return false;}
 if(SplitEntryCalls!=(kind==9)||SplitExitCalls!=(kind==10)){puts("split observer mismatch");return false;}
 if(HudStubActive!=0){puts("unbalanced active counter");return false;}
 if(EntryCalls!=(kind==0)||ExitCalls!=(kind==1||kind==2)||DrawCalls!=(kind==3)){puts("observer call count mismatch");return false;}
 if(FastCalls!=(kind==4)||SlowCalls!=(kind==5||kind==6)||UploadCalls!=(kind==7||kind==8)){puts("batch observer call count mismatch");return false;}
 if(kind>=4&&kind<=8&&!ObserverOK){puts("batch observer frame/commit/DF mismatch");return false;}
 if((kind==5||kind==6)&&Quad[0x60/4]!=3){puts("native +3 not replayed once");return false;}
 if(kind>=5&&kind<=8&&BranchTaken!=(kind==5||kind==8)){puts("wrong slow/upload branch");return false;}
 if(kind==1&&Node[2]!=2){puts("wrong zero sibling continuation");return false;}
 if(kind==2&&Node[2]!=1){puts("wrong nonzero sibling continuation");return false;}
 if(NativeCalls!=(kind==3&&!ProbeOutcome)){puts("native draw duplicated or skipped");return false;}
 if(kind==3&&!ProbeOutcome&&(!DrawArgsOK||!SameFP(BeforeFx,DrawFx))){puts("native draw args/pre-draw FP mismatch");return false;}
 if(CorrectiveCalls!=(kind==3&&ProbeOutcome>=1&&ProbeOutcome<=3)||AccountingCalls!=(kind==3)){puts("corrective/accounting count mismatch");return false;}
 if(kind==3&&LastErrorAfter!=(ProbeOutcome?0x12345678u:0xface1234u)){puts("LastError boundary mismatch");return false;}
 return true;
}
int main() {
 if(!IsProcessorFeaturePresent(PF_XMMI_INSTRUCTIONS_AVAILABLE)){puts("SKIP: OS SSE/FXSAVE support absent");return 2;}
 ContinueEntry=reinterpret_cast<DWORD>(&FinishEntry);ContinueSibling=reinterpret_cast<DWORD>(&FinishSibling);ContinueEpilogue=reinterpret_cast<DWORD>(&FinishEpilogue);ContinueDrawEnd=reinterpret_cast<DWORD>(&FinishDraw);
 ContinueSplitEntry=ContinueSplitExit=reinterpret_cast<DWORD>(&FinishFast);
 ContinueSlow=reinterpret_cast<DWORD>(&FinishSlow);ContinueUploadNull=reinterpret_cast<DWORD>(&FinishUploadNull);ContinueUploadCopy=reinterpret_cast<DWORD>(&FinishUploadCopy);
 Vtable[0x144/4]=reinterpret_cast<DWORD>(&MockDraw);FakeDevice[0]=reinterpret_cast<DWORD>(Vtable);Renderer[3]=reinterpret_cast<DWORD>(FakeDevice);
 for(unsigned i=0;i<sizeof SeedXmm;++i)SeedXmm[i]=static_cast<BYTE>(i*37+11);
 for(ProbeOutcome=0;ProbeOutcome<6;++ProbeOutcome)for(ProbeResidue=0;ProbeResidue<16;++ProbeResidue)for(ProbeKind=0;ProbeKind<11;++ProbeKind){
  SplitEntryCalls=SplitExitCalls=0;
  CorrectiveCalls=AccountingCalls=LastErrorAfter=0;
  FastCalls=SlowCalls=UploadCalls=BranchTaken=ObserverOK=0;
  Quad[0x60/4]=(ProbeKind==4?6:(ProbeKind>=7?21:0));
  EntryCalls=ExitCalls=DrawCalls=NativeCalls=DrawArgsOK=0;Node[1]=(ProbeKind==2?1:0);Node[2]=0;
  memset(BeforeFx,0,sizeof BeforeFx);memset(AfterFx,0,sizeof AfterFx);memset(DrawFx,0,sizeof DrawFx);
  SetLastError(0x12345678);ProbeCase();if(!Check(ProbeKind))return 1;
 }
 puts("PASS: 1056 isolated native cases (6 outcomes x 11 seams/branches x 16 stack residues).");
 puts("NOT covered: live game ABI, exceptions/unwind, reentrancy, full/pending x87 stacks, transaction lifecycle or topology.");return 0;
}
