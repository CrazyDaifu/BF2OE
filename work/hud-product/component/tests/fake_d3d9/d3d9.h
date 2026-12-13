#pragma once
#if defined(_MSC_VER)
#include <guiddef.h>
#define EXCEPTION_EXECUTE_HANDLER 1
#define HUD_TEST_UUID __declspec(uuid("00000000-0000-0000-c000-000000000046"))
#else
#define HUD_TEST_UUID
#endif
// Portable test double ONLY. Compile production apply headers against this file.
#include <cstdint>
#include <cstring>
#include <vector>
#include <array>
#include <cassert>
#if !defined(_WIN32)
#include <sys/mman.h>
#endif
#include <new>
using HRESULT=int32_t; using DWORD=uint32_t; using UINT=unsigned; using BOOL=int;
constexpr HRESULT S_OK=0,D3D_OK=0,E_FAIL=-1,D3DERR_DEVICELOST=-2,D3DERR_DEVICENOTRESET=-3,D3DERR_INVALIDCALL=-4,D3DERR_NOTFOUND=-5;
constexpr DWORD FALSE=0;
constexpr int IID_IUnknown=1,D3DBACKBUFFER_TYPE_MONO=0;
enum D3DRENDERSTATETYPE {D3DRS_ZWRITEENABLE=14,D3DRS_STENCILENABLE=52,D3DRS_STENCILWRITEMASK=59};
#define FAILED(hr) ((hr)<0)
#define SUCCEEDED(hr) ((hr)>=0)
#define D3DVS_VERSION(a,b) (0xfffe0000u|((a)<<8)|(b))
constexpr DWORD D3DCREATE_PUREDEVICE=0x10;
enum D3DPRIMITIVETYPE {D3DPT_TRIANGLELIST=4};
constexpr unsigned MAXD3DDECLLENGTH=64;
constexpr uint8_t D3DDECLTYPE_FLOAT2=1,D3DDECLTYPE_FLOAT3=2,D3DDECLTYPE_FLOAT4=3,D3DDECLMETHOD_DEFAULT=0,D3DDECLUSAGE_POSITION=0,D3DDECLUSAGE_COLOR=10,D3DDECLUSAGE_TEXCOORD=5;
struct D3DVERTEXELEMENT9 {uint16_t Stream,Offset;uint8_t Type,Method,Usage,UsageIndex;};
#define D3DDECL_END() {0xff,0,17,0,0,0}
struct D3DDEVICE_CREATION_PARAMETERS {DWORD BehaviorFlags=0;};
struct D3DCAPS9 {DWORD VertexShaderVersion=D3DVS_VERSION(3,0);DWORD MaxVertexShaderConst=256,MaxVertexShader30InstructionSlots=512,NumSimultaneousRTs=4;};
struct FakeRefs {
 inline static int live=0,releases=0; int refs=1;
 FakeRefs(){++live;} virtual ~FakeRefs(){--live;}
 unsigned AddRef(){return ++refs;} unsigned Release(){++releases;assert(refs>0);int n=--refs;if(!n)delete this;return n;}
};
struct HUD_TEST_UUID IUnknown:FakeRefs {};
struct IDirect3DSurface9:IUnknown {
 bool failIdentity=false;IUnknown* identity=this;
#if defined(_MSC_VER)
 HRESULT QueryInterface(REFIID,void** p){return QueryInterface(IID_IUnknown,p);}
#endif
 HRESULT QueryInterface(int iid,void** p){assert(iid==IID_IUnknown);*p=nullptr;if(failIdentity)return E_FAIL;*p=identity;identity->AddRef();return S_OK;}
};
struct IDirect3DSwapChain9:FakeRefs {
 IDirect3DSurface9* back;bool failBack=false;
 explicit IDirect3DSwapChain9(IDirect3DSurface9* s):back(s){back->AddRef();}
 ~IDirect3DSwapChain9(){back->Release();}
 HRESULT GetBackBuffer(UINT index,int type,IDirect3DSurface9** p){assert(index==0&&type==D3DBACKBUFFER_TYPE_MONO);*p=nullptr;if(failBack)return E_FAIL;*p=back;back->AddRef();return S_OK;}
};
struct IDirect3DVertexShader9:FakeRefs {
 std::vector<DWORD> words; explicit IDirect3DVertexShader9(std::vector<DWORD>w):words(std::move(w)){}
 unsigned functionCalls=0;bool failFunctionSize=false,failFunctionData=false;
 HRESULT GetFunction(void* dst,UINT* bytes){++functionCalls;if(!dst){if(failFunctionSize)return E_FAIL;*bytes=static_cast<UINT>(words.size()*4);return S_OK;}if(failFunctionData||*bytes!=words.size()*4)return E_FAIL;std::memcpy(dst,words.data(),*bytes);return S_OK;}
};
struct IDirect3DVertexBuffer9:FakeRefs {};
struct IDirect3DVertexDeclaration9:FakeRefs {
 HRESULT GetDeclaration(D3DVERTEXELEMENT9* e,UINT* n){const D3DVERTEXELEMENT9 v[]={
 {0,0,2,0,0,0},{0,12,3,0,10,0},{0,28,1,0,5,0},{0,36,1,0,5,1},D3DDECL_END()};if(*n<5)return E_FAIL;std::memcpy(e,v,sizeof(v));*n=5;return S_OK;}
};
struct IDirect3DDevice9:FakeRefs {
 // Model the production x86 pointer contract without truncation or bypass flags.
#if defined(_WIN32)
 static void* operator new(size_t n){static_assert(sizeof(void*)==4,"Windows FakeCOM fixture must be x86");void* p=::operator new(n);assert(reinterpret_cast<uintptr_t>(p)<=UINT32_MAX);return p;}
 static void operator delete(void* p){::operator delete(p);}
#else
 static void* operator new(size_t n){void* p=mmap(nullptr,n,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_32BIT,-1,0);if(p==MAP_FAILED)throw std::bad_alloc();assert(reinterpret_cast<uintptr_t>(p)<=UINT32_MAX);return p;}
 static void operator delete(void* p){munmap(p,sizeof(IDirect3DDevice9));}
#endif

 IDirect3DSurface9* primary=new IDirect3DSurface9;
 IDirect3DSurface9* other=new IDirect3DSurface9;
 IDirect3DSwapChain9* chain=new IDirect3DSwapChain9(primary);
 DWORD numRTs=4,zwrite=0,stencil=0,stencilMask=~DWORD(0),creationFlags=0;
 bool offscreen=false,extraRT=false,failTarget=false,failChain=false,failCaps=false,failState=false;
 HRESULT extraResult=D3DERR_NOTFOUND;
 IDirect3DVertexShader9* shader; IDirect3DVertexShader9* nativeShader;
 IDirect3DVertexBuffer9* vb=new IDirect3DVertexBuffer9;
 IDirect3DVertexDeclaration9* declaration=new IDirect3DVertexDeclaration9;
 std::array<float,1024> constants{},lastDrawConstants{};
 std::array<BOOL,16> booleans{};
 HRESULT cooperativeResult=D3D_OK,cooperativeAfterDraw=D3D_OK;unsigned cooperativeChecks=0,stateCalls=0,resets=0;
 HRESULT TestCooperativeLevel(){++cooperativeChecks;return cooperativeResult;}
 void stateCall(){assert(cooperativeResult==D3D_OK);++stateCalls;}
 HRESULT resetForTest(bool success){++resets;if(!success){cooperativeResult=D3DERR_DEVICELOST;return E_FAIL;}cooperativeResult=D3D_OK;constants={};awaitingConstantRestore=false;nativeShader->AddRef();shader->Release();shader=nativeShader;return D3D_OK;}
 unsigned draws=0,creates=0,sets=0,constantSets=0,lastStart=0,lastCount=0;
 struct DrawCall { UINT start,count;bool nativeShader;std::array<float,1024> constants; };
 std::vector<DrawCall>* drawTrace=nullptr;
 unsigned failDrawAt=0,cooperativeAfterDrawAt=0;
 bool awaitingConstantRestore=false;
 bool failCreate=false,failSnapshot=false,failDraw=false,failBind=false,failRestore=false,failConstantsBind=false,failConstantsRestore=false;
 bool failWideProbeRead=false,failBoundProbeRead=false;
 explicit IDirect3DDevice9(IDirect3DVertexShader9* s):shader(s),nativeShader(s){s->AddRef();}
 ~IDirect3DDevice9(){shader->Release();vb->Release();declaration->Release();chain->Release();primary->Release();other->Release();}
 HRESULT GetCreationParameters(D3DDEVICE_CREATION_PARAMETERS* p){stateCall();*p={};p->BehaviorFlags=creationFlags;return S_OK;}
 HRESULT GetDeviceCaps(D3DCAPS9* c){stateCall();*c={};c->NumSimultaneousRTs=numRTs;return failCaps?E_FAIL:S_OK;}
 HRESULT GetRenderTarget(DWORD index,IDirect3DSurface9** p){stateCall();*p=nullptr;if(index==0){if(failTarget)return E_FAIL;*p=offscreen?other:primary;(*p)->AddRef();return S_OK;}if(extraRT){*p=other;other->AddRef();}return extraResult;}
 HRESULT GetSwapChain(UINT index,IDirect3DSwapChain9** p){stateCall();assert(index==0);*p=nullptr;if(failChain)return E_FAIL;*p=chain;chain->AddRef();return S_OK;}
 HRESULT GetRenderState(D3DRENDERSTATETYPE kind,DWORD* p){stateCall();if(failState)return E_FAIL;switch(kind){case D3DRS_ZWRITEENABLE:*p=zwrite;break;case D3DRS_STENCILENABLE:*p=stencil;break;case D3DRS_STENCILWRITEMASK:*p=stencilMask;break;default:assert(false);}return S_OK;}
 HRESULT GetVertexDeclaration(IDirect3DVertexDeclaration9** p){stateCall();*p=declaration;declaration->AddRef();return S_OK;}
 HRESULT GetStreamSource(UINT,IDirect3DVertexBuffer9** p,UINT* offset,UINT* stride){stateCall();*p=vb;vb->AddRef();*offset=0;*stride=44;return S_OK;}
 HRESULT GetVertexShader(IDirect3DVertexShader9** p){stateCall();*p=shader;shader->AddRef();return S_OK;}
 HRESULT CreateVertexShader(const DWORD* words,IDirect3DVertexShader9** p){stateCall();++creates;*p=nullptr;if(failCreate)return E_FAIL;size_t n=1;while((words[n]&0xffff)!=0xffff){unsigned code=words[n]&0xffff;n+=1+(code==0xfffe?((words[n]>>16)&0x7fff):((words[n]>>24)&15));assert(n<65536);}*p=new IDirect3DVertexShader9(std::vector<DWORD>(words,words+n+1));return S_OK;}
 HRESULT GetVertexShaderConstantF(UINT slot,float* p,UINT count){stateCall();if(failSnapshot||(failWideProbeRead&&count>4)||(failBoundProbeRead&&shader!=nativeShader))return E_FAIL;std::memcpy(p,constants.data()+slot*4,count*16);return S_OK;}
 HRESULT GetVertexShaderConstantB(UINT start,BOOL* out,UINT count){stateCall();if(start+count>booleans.size())return E_FAIL;std::memcpy(out,booleans.data()+start,count*sizeof(BOOL));return S_OK;}
 HRESULT SetVertexShader(IDirect3DVertexShader9* p){stateCall();++sets;bool restore=p==nativeShader;p->AddRef();shader->Release();shader=p;return (restore?failRestore:failBind)?E_FAIL:S_OK;}
 HRESULT SetVertexShaderConstantF(UINT slot,const float* p,UINT count){stateCall();++constantSets;std::memcpy(constants.data()+slot*4,p,count*16);bool restore=awaitingConstantRestore;bool fail=restore?failConstantsRestore:failConstantsBind;awaitingConstantRestore=!restore||fail;return fail?E_FAIL:S_OK;}
 HRESULT DrawPrimitive(D3DPRIMITIVETYPE,UINT start,UINT count){
    ++draws;lastStart=start;lastCount=count;lastDrawConstants=constants;
    if(drawTrace)drawTrace->push_back({start,count,shader==nativeShader,constants});
    if(cooperativeAfterDraw!=D3D_OK&&(!cooperativeAfterDrawAt||draws==cooperativeAfterDrawAt))
        cooperativeResult=cooperativeAfterDraw;
    return (failDraw||draws==failDrawAt)?E_FAIL:S_OK;
 }
};
