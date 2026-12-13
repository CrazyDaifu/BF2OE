#include "../src/apply/protection_receipt.hpp"
#include <cstdio>
#include <initializer_list>
using namespace hudapply;
struct Fixture {
 IUnknown primaryIdentity,otherIdentity;
 IDirect3DSurface9 target,back,extra;
 IDirect3DSwapChain9 chain;
 IDirect3DDevice9 device;
 Fixture(){target.identity=back.identity=&primaryIdentity;extra.identity=&otherIdentity;
  target.control=back.control=extra.control=&device.control;
  target.queryName="target_identity";back.queryName="back_identity";
  chain.back=&back;chain.control=&device.control;device.target=&target;device.chain=&chain;}
 void refs(){assert(primaryIdentity.refs==1&&otherIdentity.refs==1&&target.refs==1&&back.refs==1&&extra.refs==1&&chain.refs==1);}
 ProtectionReceipt run(){auto r=captureProtection(&device);refs();assert(r.admitted==(r.reason==ProtectionReason::Admitted));return r;}
};
int main(){unsigned n=0;
 assert(captureProtection(nullptr).reason==ProtectionReason::MissingDevice);++n;
 {Fixture f;assert(&f.target!=&f.back);assert(f.run().admitted);assert(f.device.control.stateQueries==2);++n;}
 {Fixture f;f.device.caps.NumSimultaneousRTs=4;assert(f.run().admitted);++n;}
 {Fixture f;f.device.stencil=1;f.device.mask=0;assert(f.run().admitted);assert(f.device.control.stateQueries==3);++n;}
 {Fixture f;f.target.identity=&f.otherIdentity;assert(f.run().reason==ProtectionReason::NotPrimaryBackBuffer);++n;}
 {Fixture f;f.device.caps.NumSimultaneousRTs=4;f.device.mrt[3]=&f.extra;assert(f.run().reason==ProtectionReason::ExtraMrt);++n;}
 {Fixture f;f.device.caps.NumSimultaneousRTs=2;f.device.extraNullSuccess=true;assert(f.run().reason==ProtectionReason::MrtUnreadable);++n;}
 {Fixture f;f.device.zwrite=1;assert(f.run().reason==ProtectionReason::DepthWriteEnabled);++n;}
 {Fixture f;f.device.stencil=1;f.device.mask=1;assert(f.run().reason==ProtectionReason::StencilWriteEnabled);++n;}
 for(DWORD caps:{0u,5u}){Fixture f;f.device.caps.NumSimultaneousRTs=caps;assert(f.run().reason==ProtectionReason::CapsUnsupported);++n;}
 for(HRESULT hr:{D3DERR_DEVICELOST,E_FAIL,HRESULT(1)}){Fixture f;f.device.control.cooperative=hr;assert(f.run().reason==ProtectionReason::DeviceNotReady);assert(f.device.control.queries==0&&f.device.control.stateQueries==0&&f.device.cooperativeCalls==1);++n;}
 for(const char* failure:{"caps","target","swapchain","backbuffer","target_identity","back_identity","mrt","zwrite","stencil","mask"}){
  Fixture f;f.device.caps.NumSimultaneousRTs=2;f.device.stencil=1;f.device.mask=0;f.device.control.fail=failure;assert(!f.run().admitted);++n;
 }
 for(unsigned nullCase=0;nullCase<5;++nullCase){Fixture f;
  if(nullCase==0)f.device.nullTarget=true;
 if(nullCase==1)f.device.nullChain=true;
 if(nullCase==2)f.chain.nullBack=true;
  if(nullCase==3)f.target.nullIdentity=true;
 if(nullCase==4)f.back.nullIdentity=true;
  assert(!f.run().admitted);++n;
 }
 std::printf("PASS protection receipt %u scenarios: actual production helper, canonical COM identity, no MRT/depth/stencil writes, all temporary refs restored; no native D3D execution.\n",n);
}
