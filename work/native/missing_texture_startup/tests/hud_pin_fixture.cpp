#include <windows.h>
#include <cstdio>
#include <cstring>

// Uses the exact production SHA and hudPin copied by the fixture runner.
namespace bf2oe_ai_route {
#include "hud_test_sha.inc"
}
static DWORD lastError=0;
static int mode=0,closed=0;
static DWORD WINAPI getLastErrorMock(){return lastError;}
static HANDLE WINAPI createMock(LPCWSTR,DWORD,DWORD,LPSECURITY_ATTRIBUTES,DWORD,DWORD,HANDLE){
 if(mode==1||mode==2){lastError=mode==1?ERROR_FILE_NOT_FOUND:ERROR_ACCESS_DENIED;return INVALID_HANDLE_VALUE;}
 return reinterpret_cast<HANDLE>(1);
}
static BOOL WINAPI infoMock(HANDLE,LPBY_HANDLE_FILE_INFORMATION info){
 if(mode==3){lastError=ERROR_ACCESS_DENIED;return FALSE;}
 info->nFileSizeLow=mode==4?2:3;info->nFileSizeHigh=0;return TRUE;
}
static BOOL WINAPI readMock(HANDLE,LPVOID buffer,DWORD count,LPDWORD got,LPOVERLAPPED){
 if(mode==5){lastError=ERROR_ACCESS_DENIED;return FALSE;}
 *got=mode==6?count-1:count;std::memcpy(buffer,mode==7?"xyz":"abc",*got);return TRUE;
}
static BOOL WINAPI closeMock(HANDLE){++closed;return TRUE;}
struct Context {
 struct {decltype(&CreateFileW) createFile=createMock;decltype(&GetFileInformationByHandle) fileInformation=infoMock;
  decltype(&ReadFile) readFile=readMock;decltype(&CloseHandle) closeHandle=closeMock;} ai;
 struct {decltype(&GetLastError) GetLastError=getLastErrorMock;} platform;
} context;
#include "hud_test_pin.inc"
int main(){
 const BYTE expected[32]={0xba,0x78,0x16,0xbf,0x8f,0x01,0xcf,0xea,0x41,0x41,0x40,0xde,0x5d,0xae,0x22,0x23,0xb0,0x03,0x61,0xa3,0x96,0x17,0x7a,0x9c,0xb4,0x10,0xff,0x61,0xf2,0x00,0x15,0xad};
 const DWORD errors[]={0,ERROR_FILE_NOT_FOUND,ERROR_ACCESS_DENIED,ERROR_ACCESS_DENIED,ERROR_REVISION_MISMATCH,ERROR_ACCESS_DENIED,ERROR_READ_FAULT,ERROR_REVISION_MISMATCH};
 for(mode=0;mode<8;++mode){closed=0;lastError=0;DWORD failure=999;HANDLE h=hudPin(L"fixture",3,expected,failure);
  if((h!=INVALID_HANDLE_VALUE)!=(mode==0)||failure!=errors[mode]||closed!=(mode>=3?1:0)){
   std::printf("FAIL mode=%d error=%lu closed=%d\n",mode,failure,closed);return 1;}
 }
 context.ai.readFile=nullptr;DWORD failure=0;
 if(hudPin(L"fixture",3,expected,failure)!=INVALID_HANDLE_VALUE||failure!=ERROR_PROC_NOT_FOUND)return 2;
 std::puts("PASS hudPin valid, missing, denied, metadata, size, read, short read, content mismatch, missing API");return 0;
}
