#include "admission_fixture.hpp"
// COMPILE/LINK ONLY in BUILD_LIVE.cmd. Running requires separate authorization.
// Disposable real D3D9 harness, never a game provenance/visual-acceptance claim.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d9.h>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <thread>
#include <stdexcept>
#include "../src/apply/apply_manager.hpp"
#include "../src/device_trace.hpp"
#include "../src/applied_position_log.hpp"
#if !defined(_M_IX86)
#error Build the Reset probe as x86.
#endif
namespace {
static hudapply::Manager manager(true); // process lifetime: no destructor COM releases
void require(bool value,const char* why){if(!value)throw std::runtime_error(why);}
void hr(HRESULT value,const char* why){require(SUCCEEDED(value),why);}
struct Resources {
 HWND window=nullptr;HINSTANCE instance=GetModuleHandleW(nullptr);bool registered=false;
 IDirect3D9* d3d=nullptr;IDirect3DDevice9* device=nullptr;
 IDirect3DVertexShader9* shader=nullptr;IDirect3DVertexBuffer9* vb=nullptr;
 IDirect3DVertexDeclaration9* declaration=nullptr;bool scene=false;
 ~Resources(){
  if(scene&&device&&device->TestCooperativeLevel()==D3D_OK)device->EndScene();
  manager.requestStop();
  if(manager.serviceStop(GetCurrentThreadId())!=hudapply::StopStatus::Drained)
   std::fprintf(stderr,"Cleanup: drain unacknowledged; no retry/wait or hot unload; process-lifetime refs remain.\n");
  if(device&&SUCCEEDED(device->TestCooperativeLevel())){device->SetStreamSource(0,nullptr,0,0);device->SetVertexShader(nullptr);device->SetVertexDeclaration(nullptr);}
  if(vb)vb->Release();
  if(declaration)declaration->Release();
  if(shader)shader->Release();
  if(device)device->Release();
  if(d3d)d3d->Release();
  if(window)DestroyWindow(window);
  if(registered)UnregisterClassW(L"HudCorrectiveResetProbe",instance);
 }
};
struct Vertex {float x,y,z,color[4],uv[2],uv2[2];};
static_assert(sizeof(Vertex)==44,"Native declaration stride");
const hudcanvas::Plane plane{{{-400.5f,-300.5f,.5f},{399.5f,-300.5f,.5f},{399.5f,299.5f,.5f},{-400.5f,-300.5f,.5f},{399.5f,299.5f,.5f},{-400.5f,299.5f,.5f}}};
std::vector<hudp0::Word> load(const char* path){
 std::ifstream input(path,std::ios::binary);require(bool(input),"shader fixture file missing");
 std::vector<char> bytes((std::istreambuf_iterator<char>(input)),{});
 require(bytes.size()>=8&&bytes.size()%4==0&&bytes.size()<=65536*4,"fixture size");
 std::vector<hudp0::Word> words(bytes.size()/4);std::memcpy(words.data(),bytes.data(),bytes.size());return words;
}
// Synthetic host provenance: real Core.production/upload/consume, actual device,
// VB/declaration/viewport, and file-backed shader. Not evidence about game hooks.
hudapply::Admission receipt(Resources& r,const hudcanvas::Plane& geometry=plane,const std::vector<float>* capturedMatrices=nullptr,hudbatchmath::DrawEvidence* observed=nullptr){
 const uint32_t thread=GetCurrentThreadId();
 Vertex* uploaded=nullptr;hr(r.vb->Lock(0,0,reinterpret_cast<void**>(&uploaded),D3DLOCK_READONLY),"verify managed upload");
 bool exact=true;for(unsigned i=0;i<6;++i)exact=exact&&uploaded[i].x==geometry[i].x&&uploaded[i].y==geometry[i].y&&uploaded[i].z==geometry[i].z;
 const uint32_t lockReceipt=static_cast<uint32_t>(reinterpret_cast<uintptr_t>(uploaded));
 hr(r.vb->Unlock(),"verify upload unlock");require(exact,"managed float3 plane unchanged across Reset");
 hud_batch::Core core;hud_batch::Draw draw;hudbatchmath::Emission emission;
 hudbatchmath::Source source;hudbatchmath::DrawEvidence evidence;
 source.renderer=2;source.camera=1;source.epoch=1;source.mode=1;
 source.domainSites=hudbatchmath::NativeDomainMask;source.width=800;source.height=600;
 source.nearPlane=.01f;source.farDistance=1;source.world=hudmath::identity();source.world[1][1]=-1;
 source.view=hudmath::identity();source.projection[0][0]=2.f/800;source.projection[1][1]=2.f/600;
 source.projection[2][2]=1;source.projection[3][2]=-.01f;source.projection[3][3]=1;
 if(capturedMatrices){require(capturedMatrices->size()>=12*4,"captured matrix constants");
  for(unsigned row=0;row<4;++row)for(unsigned col=0;col<4;++col){
   source.world[row][col]=(*capturedMatrices)[col*4+row];
   source.view[row][col]=(*capturedMatrices)[(4+col)*4+row];
   source.projection[row][col]=(*capturedMatrices)[(8+col)*4+row];}}
 D3DVIEWPORT9 viewport={};IDirect3DSurface9* target=nullptr;D3DSURFACE_DESC desc={};
 hr(r.device->GetViewport(&viewport),"GetViewport");hr(r.device->GetRenderTarget(0,&target),"GetRenderTarget");require(target!=nullptr,"render target missing");
 const HRESULT descResult=target->GetDesc(&desc);evidence.target=reinterpret_cast<uintptr_t>(target);target->Release();hr(descResult,"GetDesc");
 evidence.viewportObserved=true;evidence.x=viewport.X;evidence.y=viewport.Y;
 evidence.width=viewport.Width;evidence.height=viewport.Height;evidence.targetWidth=desc.Width;evidence.targetHeight=desc.Height;
 hud_batch::Production p;p.quad=0x10000;p.thread=thread;p.count=p.delta=6;p.packet=p.quad+0x64;p.valid=true;p.guiScope=true;
 p.producer.manager=0x30000;p.producer.controller=0x40000;p.producer.cameraToken=source.camera;
 p.producer.renderer=source.renderer;p.producer.device=static_cast<uint32_t>(reinterpret_cast<uintptr_t>(r.device));
 p.producer.canvasWidthBits=0x44480000;p.producer.canvasHeightBits=0x44160000;p.producer.mode=1;
 require(core.production(p)==hud_batch::MixedProducer,"generic production");emission.observe(core.batch.generation,0,6,&source);
 hud_batch::Upload u;u.quad=p.quad;u.thread=thread;u.count=6;u.flushFrame=0x60000;u.wrapper=0x70000;
 u.nativeVB=static_cast<uint32_t>(reinterpret_cast<uintptr_t>(r.vb));u.stride=44;u.lockCount=1;u.lockResult=lockReceipt;u.valid=true;
 require(core.upload(u)==hud_batch::Ok,"upload receipt");
 draw.quad=u.quad;draw.thread=thread;draw.count=6;draw.primitiveCount=2;draw.type=4;draw.start=0;
 draw.flushFrame=u.flushFrame;draw.wrapper=u.wrapper;draw.nativeVB=u.nativeVB;draw.owner=p.producer;
 draw.ordinary=draw.valid=draw.streamChecked=draw.declarationFloat3=draw.ordinaryFrequency=draw.shaderStructural=true;
 draw.streamVB=u.nativeVB;draw.streamStride=44;
 auto admitted=resolvePlaneFixture(core,draw,emission,&source,evidence,geometry,true,true,r.device);
 require(admitted.valid()&&!core.ticket.valid,"fresh fullcanvas admission");if(observed)*observed=evidence;return admitted;
}
void bind(Resources& r,unsigned slot,const hudp0::Matrix& saved){
 hr(r.device->SetVertexDeclaration(r.declaration),"SetVertexDeclaration");
 hr(r.device->SetStreamSource(0,r.vb,0,44),"SetStreamSource");
 hr(r.device->SetStreamSourceFreq(0,1),"SetStreamSourceFreq");
 hr(r.device->SetVertexShader(r.shader),"SetVertexShader");
 hr(r.device->SetPixelShader(nullptr),"SetPixelShader");
 hr(r.device->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE),"CullMode");
 hr(r.device->SetRenderState(D3DRS_ZENABLE,FALSE),"ZEnable");
 hr(r.device->SetRenderState(D3DRS_ZWRITEENABLE,FALSE),"ZWriteEnable");
 hr(r.device->SetRenderState(D3DRS_STENCILENABLE,FALSE),"StencilEnable");
 hr(r.device->SetTextureStageState(0,D3DTSS_COLOROP,D3DTOP_SELECTARG1),"ColorOp");
 hr(r.device->SetTextureStageState(0,D3DTSS_COLORARG1,D3DTA_DIFFUSE),"ColorArg");
 hr(r.device->SetVertexShaderConstantF(slot,saved[0].data(),4),"seed four constants");
}
// Real-D3D negative receipt cases, compile-only until separately authorized.
void protectionCases(Resources& r){
 require(hudapply::captureProtection(r.device).admitted,"primary BB protected default");
 hr(r.device->SetRenderState(D3DRS_ZWRITEENABLE,TRUE),"test ZWrite on");
 require(hudapply::captureProtection(r.device).reason==hudapply::ProtectionReason::DepthWriteEnabled,"reject depth writer");
 hr(r.device->SetRenderState(D3DRS_ZWRITEENABLE,FALSE),"restore ZWrite");
 hr(r.device->SetRenderState(D3DRS_ZENABLE,TRUE),"test readonly depth");
 require(hudapply::captureProtection(r.device).admitted,"readonly depth allowed");
 hr(r.device->SetRenderState(D3DRS_ZENABLE,FALSE),"restore depth test");
 hr(r.device->SetRenderState(D3DRS_STENCILENABLE,TRUE),"test stencil on");
 hr(r.device->SetRenderState(D3DRS_STENCILWRITEMASK,0xffffffff),"test stencil mask");
 require(hudapply::captureProtection(r.device).reason==hudapply::ProtectionReason::StencilWriteEnabled,"reject stencil writer");
 hr(r.device->SetRenderState(D3DRS_STENCILWRITEMASK,0),"test readonly stencil");
 require(hudapply::captureProtection(r.device).admitted,"readonly stencil allowed");
 hr(r.device->SetRenderState(D3DRS_STENCILENABLE,FALSE),"restore stencil");
 // Same dimensions do not establish COM identity. Release all temporary default
 // pool targets before Reset; none is held by the manager.
 IDirect3DSurface9* back=nullptr;IDirect3DSurface9* offscreen=nullptr;
 hr(r.device->GetRenderTarget(0,&back),"test original RT");D3DSURFACE_DESC desc={};
 HRESULT result=back->GetDesc(&desc);
 if(SUCCEEDED(result))result=r.device->CreateRenderTarget(desc.Width,desc.Height,desc.Format,D3DMULTISAMPLE_NONE,0,FALSE,&offscreen,nullptr);
 if(FAILED(result)){back->Release();hr(result,"create same-size offscreen");}
 result=r.device->SetRenderTarget(0,offscreen);
 if(FAILED(result)){offscreen->Release();back->Release();hr(result,"bind offscreen");}
 const auto offscreenReceipt=hudapply::captureProtection(r.device);
 result=r.device->SetRenderTarget(0,back);offscreen->Release();back->Release();
 hr(result,"restore primary RT");require(offscreenReceipt.reason==hudapply::ProtectionReason::NotPrimaryBackBuffer,"reject same-size offscreen");
 require(hudapply::captureProtection(r.device).admitted,"primary restored after negative cases");
}
static hudreport::DeviceTrace trace;
void drawAndCheck(Resources& r,unsigned slot,const hudp0::Matrix& saved){
 const auto tid=GetCurrentThreadId(),dev=DWORD(uintptr_t(r.device));
 require(manager.deviceReady(tid,r.device),"probe device ready");
 trace.availability(tid,dev,true,manager.monitorStats());
 hudbatchmath::DrawEvidence view{};
 auto admission=receipt(r,plane,nullptr,&view);
 hr(r.device->BeginScene(),"BeginScene");r.scene=true;
 const auto result=manager.draw(GetCurrentThreadId(),r.device,D3DPT_TRIANGLELIST,0,2,admission);
 const HRESULT end=r.device->EndScene();r.scene=false;hr(end,"EndScene");
 require(result.disposition==hudapply::Disposition::Submitted&&result.submitted&&result.applied,"exactly one corrective submission");
 hr(result.draw,"DrawPrimitive");hr(result.restore,"scoped restoration");
 IDirect3DVertexShader9* current=nullptr;hr(r.device->GetVertexShader(&current),"GetVertexShader");
 const bool same=current==r.shader;if(current)current->Release();require(same,"original VS identity restored");
 hudp0::Matrix actual{};hr(r.device->GetVertexShaderConstantF(slot,actual[0].data(),4),"read restored constants");
 require(actual==saved,"four constants restored exactly");
 const bool first=trace.firstDraw(tid,dev,view,result,manager);
 require((first||trace.submitted)&&trace.target==view.target&&trace.width==view.width&&trace.height==view.height,"primary receipt");
 require(!trace.firstDraw(tid,dev,view,result,manager),"dedupe primary receipt");
}
// Pixel output from the actual production Manager, not a FakeCOM draw counter.
// This test owns its hidden window/device/backbuffer and never calls Present.
std::vector<hudp0::Word> pixelProgram(){
 using namespace hudp0;
 std::vector<Word> w{0xfffe0300u,op(31,2),0x80000000u,dst(1,0),op(31,2),0x8000000au,dst(1,1),
  op(31,2),0x80000000u,dst(6,0),op(31,2),0x8000000au,dst(6,1)};
 for(unsigned lane=0;lane<4;++lane)w.insert(w.end(),{op(9,3),dst(6,0,1u<<lane),src(1,0),src(2,lane)});
 w.insert(w.end(),{op(1,2),dst(6,1),src(1,1),0x0000ffffu});return w;
}
struct Pixels {unsigned count=0;int left=1600,top=900,right=-1,bottom=-1;
 int width()const{return right<left?0:right-left+1;}int height()const{return bottom<top?0:bottom-top+1;}};
Pixels pixels(Resources& r){
 IDirect3DSurface9* back=nullptr;IDirect3DSurface9* cpu=nullptr;D3DSURFACE_DESC desc{};
 hr(r.device->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,&back),"pixel backbuffer");
 HRESULT result=back->GetDesc(&desc);
 if(SUCCEEDED(result))result=r.device->CreateOffscreenPlainSurface(desc.Width,desc.Height,desc.Format,D3DPOOL_SYSTEMMEM,&cpu,nullptr);
 if(SUCCEEDED(result))result=r.device->GetRenderTargetData(back,cpu);back->Release();
 if(FAILED(result)){if(cpu)cpu->Release();hr(result,"pixel readback");}
 require(desc.Width==1600&&desc.Height==900&&(desc.Format==D3DFMT_X8R8G8B8||desc.Format==D3DFMT_A8R8G8B8),"pixel surface format/dimensions");
 D3DLOCKED_RECT locked{};result=cpu->LockRect(&locked,nullptr,D3DLOCK_READONLY);
 if(FAILED(result)){cpu->Release();hr(result,"pixel lock");}
 Pixels p;
 for(unsigned y=0;y<desc.Height;++y){const auto row=reinterpret_cast<const DWORD*>(static_cast<const BYTE*>(locked.pBits)+y*locked.Pitch);
  for(unsigned x=0;x<desc.Width;++x)if((row[x]&0x00ffffffu)!=0){++p.count;p.left=(std::min)(p.left,int(x));p.right=(std::max)(p.right,int(x));p.top=(std::min)(p.top,int(y));p.bottom=(std::max)(p.bottom,int(y));}}
 result=cpu->UnlockRect();cpu->Release();hr(result,"pixel unlock");return p;
}
void pixelCases(Resources& r,unsigned slot,const hudp0::Matrix& saved){
 const hudp0::Matrix source{{{{.0025f,0,0,0}},{{0,-2.f/600,0,0}},{{0,0,1,-.01f}},{{0,0,0,1}}}};
 const hudcanvas::Plane ordinary{{{-100,-100,.5f},{100,-100,.5f},{100,100,.5f},{-100,-100,.5f},{100,100,.5f},{-100,100,.5f}}};
 for(unsigned shape=0;shape<3;++shape){auto geometry=shape==0?ordinary:plane;
  if(shape==2)for(auto& v:geometry){v.x*=1.5f;v.y*=1.5f;}
  Vertex* v=nullptr;hr(r.vb->Lock(0,0,reinterpret_cast<void**>(&v),0),"pixel VB lock");
  for(unsigned i=0;i<6;++i){v[i]={};v[i].x=geometry[i].x;v[i].y=geometry[i].y;v[i].z=geometry[i].z;for(float& c:v[i].color)c=1;}
  hr(r.vb->Unlock(),"pixel VB unlock");
  Pixels before{},after{};
  for(unsigned corrected=0;corrected<2;++corrected){bind(r,slot,saved);
   hr(r.device->SetVertexShaderConstantF(0,source[0].data(),4),"pixel source constants");
   hr(r.device->Clear(0,nullptr,D3DCLEAR_TARGET,0,1,0),"pixel clear");
   hr(r.device->BeginScene(),"pixel BeginScene");r.scene=true;
   if(corrected){auto a=receipt(r,geometry);hudapply::PositionProbe probe;
    const auto o=manager.draw(GetCurrentThreadId(),r.device,D3DPT_TRIANGLELIST,0,2,a,&probe);
    require(o.applied&&o.submitted&&o.disposition==hudapply::Disposition::Submitted,"pixel corrective draw admitted");hr(o.draw,"pixel corrective draw");hr(o.restore,"pixel corrective restore");
    require(probe.originalCaptured&&probe.boundObserved&&probe.shaderMatched&&probe.constantsMatched,"actual same-draw shader/constant readback");
    hudreport::Context c;c.pid=GetCurrentProcessId();FILETIME created{},exit{},kernel{},user{};
    require(GetProcessTimes(GetCurrentProcess(),&created,&exit,&kernel,&user)!=0,"pixel process creation");
    c.creation=(uint64_t(created.dwHighDateTime)<<32)|created.dwLowDateTime;c.serial=shape+1;c.kind=unsigned(a.kind());c.width=1600;c.height=900;c.nativeRows=source;
    require(hudreport::write(L"HudPositionPixelReceipt.fixture.log",c,probe,o),"bounded applied receipt written in fixture directory");}
   else hr(r.device->DrawPrimitive(D3DPT_TRIANGLELIST,0,2),"pixel native draw");
   hr(r.device->EndScene(),"pixel EndScene");r.scene=false;
   (corrected?after:before)=pixels(r);
   IDirect3DVertexShader9* current=nullptr;hr(r.device->GetVertexShader(&current),"pixel restored VS");const bool same=current==r.shader;if(current)current->Release();require(same,"pixel original VS restored");
   hudp0::Matrix actual{};hr(r.device->GetVertexShaderConstantF(slot,actual[0].data(),4),"pixel restored constants");require(actual==saved,"pixel constants restored exactly");
  }
  std::printf("pixel_case=%s original=%dx%d corrected=%dx%d pixels=%u/%u restored=1\n",shape==0?"ordinary-gui":shape==1?"fullscreen":"overscan",before.width(),before.height(),after.width(),after.height(),before.count,after.count);
  if(shape==0)require(before.width()==400&&before.height()==300&&after.width()==300&&after.height()==300,"pixel 16:9 ordinary GUI height-preserving width");
  else if(shape==1)require(before.width()==1599&&before.height()==900&&after.width()==1600&&after.height()==900&&after.count==1600u*900,"pixel fullscreen retains destination half-pixel alignment");
  else require(before.width()==1600&&before.height()==900&&after.width()==1600&&after.height()==900&&before.count==1600u*900&&after.count==before.count,"pixel overscan coverage preserved");
 }
 std::puts("PASS actual D3D9 production Manager pixel output and restoration; synthetic geometry only, no game/visual acceptance.");
}
void capturedPixelCases(Resources& r,unsigned slot,const hudp0::Matrix& saved,const char* constantsPath){
 std::ifstream input(constantsPath,std::ios::binary);std::vector<float> live(256*4);
 require(bool(input.read(reinterpret_cast<char*>(live.data()),live.size()*sizeof(float))),"captured constant snapshot");
 // Actual observed mini-Map XY bounds; COLOR is explicitly synthetic. The old
 // receipts did not capture vertex COLOR, so neither case is a game-color claim.
 const hudcanvas::Plane geometry{{{197,-300,-.5f},{394,-300,-.5f},{394,-103,-.5f},{197,-300,-.5f},{394,-103,-.5f},{197,-103,-.5f}}};
 for(float alpha:{1.f,.01f}){Vertex* v=nullptr;hr(r.vb->Lock(0,0,reinterpret_cast<void**>(&v),0),"captured VB lock");
  for(unsigned i=0;i<6;++i){v[i]={};v[i].x=geometry[i].x;v[i].y=geometry[i].y;v[i].z=geometry[i].z;for(float& c:v[i].color)c=1;v[i].color[3]=alpha;}
  hr(r.vb->Unlock(),"captured VB unlock");Pixels before{},after{};
  for(unsigned corrected=0;corrected<2;++corrected){bind(r,slot,saved);
   hr(r.device->SetVertexShaderConstantF(0,live.data(),256),"captured original constants");
   hr(r.device->SetVertexShaderConstantF(slot,saved[0].data(),4),"captured scratch sentinel");
   hr(r.device->SetVertexShaderConstantB(0,std::array<BOOL,16>{}.data(),16),"captured booleans zero (recorded mask=0)");
   hr(r.device->Clear(0,nullptr,D3DCLEAR_TARGET,0,1,0),"captured clear");hr(r.device->BeginScene(),"captured BeginScene");r.scene=true;
   if(corrected){auto a=receipt(r,geometry,&live);hudapply::PositionProbe probe;
    const auto o=manager.draw(GetCurrentThreadId(),r.device,D3DPT_TRIANGLELIST,0,2,a,&probe);
    require(o.submitted&&o.applied&&probe.boundObserved&&probe.shaderMatched&&probe.constantsMatched,"captured draw/binding");hr(o.draw,"captured corrected Draw");hr(o.restore,"captured restore");}
   else hr(r.device->DrawPrimitive(D3DPT_TRIANGLELIST,0,2),"captured original Draw");
   hr(r.device->EndScene(),"captured EndScene");r.scene=false;(corrected?after:before)=pixels(r);
   IDirect3DVertexShader9* current=nullptr;hr(r.device->GetVertexShader(&current),"captured restored VS");const bool same=current==r.shader;if(current)current->Release();require(same,"captured VS restored");
   hudp0::Matrix actual{};hr(r.device->GetVertexShaderConstantF(slot,actual[0].data(),4),"captured restored constants");require(actual==saved,"captured constants restored");
  }
  const bool same=before.left==after.left&&before.top==after.top&&before.right==after.right&&before.bottom==after.bottom&&before.count==after.count;
  require(before.count&&after.count,"captured nonempty output");
  std::printf("captured_alpha=%g original=%dx%d@%d,%d corrected=%dx%d@%d,%d pixels=%u/%u sameGeometry=%u restored=1\n",double(alpha),before.width(),before.height(),before.left,before.top,after.width(),after.height(),after.left,after.top,before.count,after.count,unsigned(same));
  if(alpha==1.f)require(same,"ordinary alpha actual captured Shader already matches target");
 }
 std::puts("PASS captured original VS/constants versus production clone; synthetic COLOR cases, no actual game visual acceptance.");
}
}
int main(int argc,char** argv){
 try {
  const bool capturedEvidence=argc==4&&std::strcmp(argv[1],"--captured-pixel-evidence")==0;
  const bool pixelEvidence=capturedEvidence||(argc==2&&std::strcmp(argv[1],"--pixel-evidence")==0);
  Resources r;WNDCLASSW wc={};wc.lpfnWndProc=DefWindowProcW;wc.hInstance=r.instance;wc.lpszClassName=L"HudCorrectiveResetProbe";
  require(RegisterClassW(&wc)!=0,"RegisterClass");r.registered=true;
  r.window=CreateWindowW(wc.lpszClassName,L"Compile-only reset fixture",WS_OVERLAPPEDWINDOW,0,0,320,240,nullptr,nullptr,r.instance,nullptr);
  require(r.window!=nullptr,"CreateWindow"); // deliberately never ShowWindow
  r.d3d=Direct3DCreate9(D3D_SDK_VERSION);require(r.d3d!=nullptr,"Direct3DCreate9");
  D3DADAPTER_IDENTIFIER9 adapter={};hr(r.d3d->GetAdapterIdentifier(D3DADAPTER_DEFAULT,0,&adapter),"GetAdapterIdentifier");
  std::printf("adapter=%s driver=%s vendor=%04lx device=%04lx type=HAL VP=software hidden_window=1 Present=NOT_CALLED\n",adapter.Description,adapter.Driver,adapter.VendorId,adapter.DeviceId);
  D3DCAPS9 caps={};
  if(FAILED(r.d3d->GetDeviceCaps(D3DADAPTER_DEFAULT,D3DDEVTYPE_HAL,&caps))||caps.VertexShaderVersion<D3DVS_VERSION(3,0)||caps.MaxVertexShaderConst<4){
   std::puts("SKIP unsupported HAL VS3 capabilities");return 77;
  }
  D3DPRESENT_PARAMETERS pp={};pp.Windowed=TRUE;pp.SwapEffect=D3DSWAPEFFECT_DISCARD;pp.hDeviceWindow=r.window;
  pp.BackBufferWidth=pixelEvidence?1600:1280;pp.BackBufferHeight=pixelEvidence?900:720;pp.BackBufferFormat=D3DFMT_UNKNOWN;pp.PresentationInterval=D3DPRESENT_INTERVAL_IMMEDIATE;
  if(FAILED(r.d3d->CreateDevice(D3DADAPTER_DEFAULT,D3DDEVTYPE_HAL,r.window,D3DCREATE_SOFTWARE_VERTEXPROCESSING,&pp,&r.device))){
   std::puts("SKIP HAL software-vertex-processing device unavailable");return 77;
  }
  const auto words=capturedEvidence?load(argv[2]):pixelEvidence?pixelProgram():load(argc>1?argv[1]:"tests/fixtures/baseline__QuadWithTexture__tex__VS.bin");
  hudp0::Caps limits;limits.constants=caps.MaxVertexShaderConst>256?256:caps.MaxVertexShaderConst;
  limits.slots=caps.MaxVertexShader30InstructionSlots>32768?32768:caps.MaxVertexShader30InstructionSlots;
  const auto rewritten=hudapply::rewritePosition(words,limits);const unsigned slot=rewritten.constantBase;
  hr(r.device->CreateVertexShader(reinterpret_cast<const DWORD*>(words.data()),&r.shader),"CreateVertexShader");
  const D3DVERTEXELEMENT9 declaration[]={
   {0,0,D3DDECLTYPE_FLOAT3,D3DDECLMETHOD_DEFAULT,D3DDECLUSAGE_POSITION,0},
   {0,12,D3DDECLTYPE_FLOAT4,D3DDECLMETHOD_DEFAULT,D3DDECLUSAGE_COLOR,0},
   {0,28,D3DDECLTYPE_FLOAT2,D3DDECLMETHOD_DEFAULT,D3DDECLUSAGE_TEXCOORD,0},
   {0,36,D3DDECLTYPE_FLOAT2,D3DDECLMETHOD_DEFAULT,D3DDECLUSAGE_TEXCOORD,1},D3DDECL_END()};
  hr(r.device->CreateVertexDeclaration(declaration,&r.declaration),"CreateVertexDeclaration");
  hr(r.device->CreateVertexBuffer(6u*static_cast<UINT>(sizeof(Vertex)),0,0,D3DPOOL_MANAGED,&r.vb,nullptr),"managed VB");
  Vertex* vertices=nullptr;hr(r.vb->Lock(0,0,reinterpret_cast<void**>(&vertices),0),"VB Lock");
  for(unsigned i=0;i<6;++i){vertices[i]={plane[i].x,plane[i].y,plane[i].z,{1,1,1,1},{0,0},{0,0}};}
  hr(r.vb->Unlock(),"VB Unlock");
  const hudp0::Matrix saved{{{{.11f,.12f,.13f,.14f}},{{.21f,.22f,.23f,.24f}},{{.31f,.32f,.33f,.34f}},{{.41f,.42f,.43f,.44f}}}};
  if(capturedEvidence){capturedPixelCases(r,slot,saved,argv[3]);return 0;}
  if(pixelEvidence){pixelCases(r,slot,saved);return 0;}
  bind(r,slot,saved);protectionCases(r);drawAndCheck(r,slot,saved);
  require(manager.builds()==1&&manager.hits()==0&&manager.cacheLive()==1,"first cache build");
  // No default-pool resource, render-target ref, or state block is retained.
  // Original VS, clone, managed VB and declaration remain alive across Reset.
  hr(r.device->Reset(&pp),"Reset with retained shader identities");
  require(manager.deviceReady(GetCurrentThreadId(),r.device),"same device ready after Reset");
  bind(r,slot,saved);drawAndCheck(r,slot,saved);
  require(manager.builds()==1&&manager.hits()==1&&manager.cacheLive()==1,"same-device exact-VS cache hit after Reset");
  // This fixture owns the actual Reset boundary. No production hook is implied.
  const auto tid=GetCurrentThreadId();
  require(manager.beforeReset(tid)&&manager.cacheLive()==0&&manager.nativeFallbackSafe(),"owned drain");
  pp.BackBufferWidth=1600;pp.BackBufferHeight=900;
  pp.EnableAutoDepthStencil=FALSE;
  const HRESULT resetHr=r.device->Reset(&pp);
  hr(resetHr,"resize after explicit drain");
  require(manager.deviceReady(tid,r.device),"ready after resize");
  IDirect3DSurface9* depth=nullptr;
  const HRESULT depthHr=r.device->GetDepthStencilSurface(&depth);
  if(depth)depth->Release();
  require(depthHr==D3DERR_NOTFOUND&&!depth,"no depth after successful reset");
  bind(r,slot,saved);drawAndCheck(r,slot,saved);
  require(trace.width==1600&&trace.height==900&&manager.builds()==2&&
          manager.monitorStats().beforeResetCalls==1&&manager.monitorStats().beforeResetDrained==1,
          "new viewport consumed on primary without depth");
  std::printf("fixture attempt=2 successfulResets=2 hr=%08x depthHr=%08x before=1 drained=1 viewport=1600x900 primaryDraw=1\n",unsigned(resetHr),unsigned(depthHr));
  hudapply::StopStatus requested=hudapply::StopStatus::Drained;
  std::thread control([&]{requested=manager.requestStop();});control.join();
  require(requested==hudapply::StopStatus::Busy&&manager.cacheLive()==1,"external Stop did not drain COM");
  require(manager.serviceStop(GetCurrentThreadId())==hudapply::StopStatus::Drained&&manager.cacheLive()==0,"render-thread drain ACK");
  std::puts("PASS real D3D9 same-device Reset, exact shader cache hit, restoration and render-thread Stop drain. Synthetic harness only; no game acceptance.");return 0;
 }catch(const std::exception& e){std::fprintf(stderr,"FAIL Reset probe: %s\n",e.what());return 1;}
}
