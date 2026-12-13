#pragma once
#if defined(_MSC_VER)
#include <guiddef.h>
#define EXCEPTION_EXECUTE_HANDLER 1
#define HUD_TEST_UUID __declspec(uuid("00000000-0000-0000-c000-000000000046"))
#else
#define HUD_TEST_UUID
#endif
#include <cstdint>
#include <cassert>
#include <string>
#include <array>
using HRESULT=int32_t;using DWORD=uint32_t;using ULONG=uint32_t;
constexpr HRESULT D3D_OK=0,E_FAIL=-1,D3DERR_NOTFOUND=-2,D3DERR_DEVICELOST=-3;
constexpr DWORD FALSE=0;
#define FAILED(x) ((x)<0)
constexpr int IID_IUnknown=1,D3DBACKBUFFER_TYPE_MONO=0;
enum D3DRENDERSTATETYPE {D3DRS_ZWRITEENABLE=14,D3DRS_STENCILENABLE=52,D3DRS_STENCILWRITEMASK=59};
struct D3DCAPS9{DWORD NumSimultaneousRTs=1;};
struct Control {
 std::string fail;unsigned queries=0,stateQueries=0;HRESULT cooperative=D3D_OK;
 bool bad(const char* name){assert(cooperative==D3D_OK);++queries;return fail==name;}
};
struct HUD_TEST_UUID IUnknown {
 ULONG refs=1;virtual ~IUnknown(){assert(refs==1);}
 ULONG AddRef(){return ++refs;}ULONG Release(){assert(refs>1);return --refs;}
};
struct IDirect3DSurface9:IUnknown {
 IUnknown* identity=nullptr;Control* control=nullptr;const char* queryName="identity";
 bool nullIdentity=false;
#if defined(_MSC_VER)
 HRESULT QueryInterface(REFIID,void** p){return QueryInterface(IID_IUnknown,p);}
#endif
 HRESULT QueryInterface(int iid,void** p){assert(iid==IID_IUnknown);bool bad=control->bad(queryName);*p=nullptr;
 if(!nullIdentity){identity->AddRef();*p=identity;}return bad?E_FAIL:D3D_OK;}
};
struct IDirect3DSwapChain9:IUnknown {
 IDirect3DSurface9* back=nullptr;Control* control=nullptr;bool nullBack=false;
 HRESULT GetBackBuffer(DWORD index,int type,IDirect3DSurface9** p){assert(index==0&&type==D3DBACKBUFFER_TYPE_MONO);bool bad=control->bad("backbuffer");*p=nullptr;
 if(!nullBack){back->AddRef();*p=back;}return bad?E_FAIL:D3D_OK;}
};
struct IDirect3DDevice9 {
 Control control;D3DCAPS9 caps;IDirect3DSurface9* target=nullptr;IDirect3DSwapChain9* chain=nullptr;
 std::array<IDirect3DSurface9*,4> mrt{};bool nullTarget=false,nullChain=false,extraNullSuccess=false;
 DWORD zwrite=0,stencil=0,mask=0xff;unsigned cooperativeCalls=0;
 HRESULT TestCooperativeLevel(){++cooperativeCalls;return control.cooperative;}
 HRESULT GetDeviceCaps(D3DCAPS9* p){if(control.bad("caps"))return E_FAIL;
 *p=caps;return D3D_OK;}
 HRESULT GetRenderTarget(DWORD index,IDirect3DSurface9** p){
  bool bad=control.bad(index?"mrt":"target");*p=index?mrt[index]:(nullTarget?nullptr:target);
 if(*p)(*p)->AddRef();
  if(bad)return E_FAIL;
 if(index&&!*p)return extraNullSuccess?D3D_OK:D3DERR_NOTFOUND;
 return D3D_OK;
 }
 HRESULT GetSwapChain(DWORD index,IDirect3DSwapChain9** p){assert(index==0);bool bad=control.bad("swapchain");*p=nullptr;
 if(!nullChain){chain->AddRef();*p=chain;}return bad?E_FAIL:D3D_OK;}
 HRESULT GetRenderState(D3DRENDERSTATETYPE type,DWORD* p){++control.stateQueries;
  if(type==D3DRS_ZWRITEENABLE){if(control.bad("zwrite"))return E_FAIL;
 *p=zwrite;}
  else if(type==D3DRS_STENCILENABLE){if(control.bad("stencil"))return E_FAIL;
 *p=stencil;}
  else {assert(type==D3DRS_STENCILWRITEMASK);
 if(control.bad("mask"))return E_FAIL;
 *p=mask;}
  return D3D_OK;
 }
};
