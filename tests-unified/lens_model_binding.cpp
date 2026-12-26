// Test-only x86 owner, material and view binding with a real D3D9 device.
// No production hooks installed. The simulated records are owned by this DLL.
#include "../lens-mvp/source/component.cpp"
#include "../lens-mvp/source/R6BridgeX86.cpp"
#include "test_marker.hpp"
namespace binding_test {
namespace pose=bf2oe_sight_pose;
using namespace bf2oe_model;
static bf2oe_fov_probe::Sample sample;
static BOOL __cdecl ads(){return TRUE;}
static int __cdecl read(bf2oe_fov_probe::Sample* p){*p=sample;return 1;}
template<class T> void put(BYTE* p,size_t offset,T value){memcpy(p+offset,&value,sizeof value);}
#define VERIFY(x) do{if(!(x))return __LINE__;}while(false)
static int sight=0;
static bool pairedMode=false,applied=false;
static int __cdecl controls(int request,unsigned,unsigned,unsigned){
    if(request==5)return pairedMode?1:2;
    if(request==1)return 1;
    if(request==2)return applied;
    if(request==4)return 0x3fc00000;
    if(request==6||request==9||request==bf2oe_lens_effect::EnemyTeamRequest)return 1;
    if(request==bf2oe_lens_effect::AdsHudReferenceRequest)return 3620;
    return request==bf2oe_lens_effect::AdsReticleSightRequest?sight:0;
}
static int check(Device* wrapped,const Anchor& a,const Anchor& tube,const Anchor& ring,FILE* output){
    auto d=wrapped->real;
    static BYTE image[0x240000]{};
    BYTE renderer[0x200]{},table[256]{},view[0x440]{},gun[0x80]{},zoomData[0x40]{};
    BYTE instance[0x300]{},definition[0x200]{},group[32]{},lod[72]{},materials[16]{};
    BYTE g[0x200]{},record[0x140]{},list[512]{};
    constexpr BYTE get[]={0x8b,0x81,0xfc,0,0,0,0xc3};
    memcpy(image+pose::NearViewGetter,get,sizeof get);
    put(image,pose::RendererGlobal,renderer);put(renderer,0,table);put(table,0xd4,image+pose::NearViewGetter);
    put(renderer,0x0c,wrapped);put(renderer,pose::ViewSlot,view);put(view,0,image+pose::ViewTable);
    put(view,16,320.f);put(view,20,240.f);put(view,0x28,.01f);
    float world[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    memcpy(view+pose::ViewInverseMatrix,world,sizeof world);
    float projection[16]={.75f,0,0,0,0,1,0,0,0,0,1,1,0,0,-.01f,0};
    memcpy(view+pose::ViewProjectionMatrix,projection,sizeof projection);
    memcpy(view+0xfc,projection,sizeof projection);
    memcpy(instance+0x84,projection,sizeof projection);
    put(gun,0x38,instance);put(zoomData,0xc,1u);
    put(instance,0,image+pose::BundledMeshTable);put(instance,0x2ac,gun);
    put(instance,0x258,definition);put(instance,0x268,1.f);put(instance,0x284,lod);
    put(instance,0x288,materials);definition[0x4c]=1;
    put(definition,0x114,group);put(definition,0x118,group+32);put(definition,0xd0,group+16);
    put(group,4,lod);put(group,8,lod+72);put(group,20,materials);put(group,24,materials+16);
    put(materials,4,list);put(materials,8,list+sizeof list);put(list,4*a.slot,g);
    put(g,0,image+0x21a6cc);put(g,8,definition);put(g,0x160,1u);put(g,0x164,a.base);
    put(g,0x168,120u);put(g,0x170,a.vertices);put(g,0x16c,a.faces);
    put(record,0,g);put(record,0x114,3*a.faces);put(record,0x118,instance+0x34);
    put(definition,0xb8,120u+24*a.faces);
    float* bones[]={world};put(instance,0x25c,bones);put(instance,0x1d8,bones);
    put(definition,0x120,1u);put(instance,0x1dc,1u);put(lod,0,1u);
    sample.ads=sample.player=sample.actor=sample.level=1;
    sample.weapon=uintptr_t(gun);sample.zoom=uintptr_t(zoomData);
    const float z=120*a.rx/30;
    world[12]=-a.x+.5f*z;world[13]=-a.y;world[14]=z-a.z;
    pose::imageBase=image;pose::capture.store(&bf2oe_sight_render::capture);
    fovReadCallback.store(&read);adsActiveCallback.store(&ads);
    const auto key=uintptr_t(definition);
    const auto revision=bf2oe_sight::BeginMesh(key);
    Selection s{};s.anchor=a;s.curved=1;
    VERIFY(revision&&catalog.put(key,revision,0,s));
    Observation proof{};
    auto lookup=[&](){observe(proof,sample,uintptr_t(wrapped),320,240);return proof.seed();};
    VERIFY(lookup()&&std::fabs(proof.pixel.x-220)<.001f);
    // The draw's native VP is authoritative, including camera translation.
    put(instance,0x84+12*4,z*.125f);VERIFY(!lookup());
    put(view,0xfc+12*4,z*.125f);
    VERIFY(lookup()&&std::fabs(proof.pixel.x-240)<.001f);
    put(instance,0x84+12*4,0.f);put(view,0xfc+12*4,0.f);
    put(instance,0x1d8,instance+0x260);VERIFY(!lookup());put(instance,0x1d8,bones);
    // FOV and displayed LOD need not switch on the same frame.
    sample.level=2;put(zoomData,0xc,2u);VERIFY(lookup()&&proof.lod==0);
    sample.level=1;put(zoomData,0xc,1u);
    world[12]=-a.x-.5f*z;
    VERIFY(lookup()&&std::fabs(proof.pixel.x-100)<.001f);
    put(instance,0x290,1u);VERIFY(!lookup());put(instance,0x290,0u);
    put(renderer,0x0c,d);VERIFY(!lookup());put(renderer,0x0c,wrapped);
    put(instance,0x1dc,2u);VERIFY(!lookup());put(instance,0x1dc,1u);
    put(zoomData,0xc,2u);VERIFY(!lookup());put(zoomData,0xc,1u);
    using namespace r6bridge;
    ConfigureForOwnedAdapter({uintptr_t(image),false,true},nullptr);
    ObserveLifecycle();BeginFrame(42);
    Scope scope{};Token token{};MaterialSnapshot material{};
    material.format=5;material.alpha=1;material.techniqueLength=8;
    material.classification=MaterialClass::KnownReject;
    material.reason=MaterialReason::TechniqueMismatch;
    memcpy(material.technique,"TestPane",8);
    const UINT first=120+3*a.faces;
    DipTuple tuple{uintptr_t(wrapped),D3DPT_TRIANGLELIST,INT(a.base),0,a.vertices,first,a.faces};
    scopes_.Begin(scope,GetCurrentThreadId(),42,tuple,material,uintptr_t(g),uintptr_t(record));
    VERIFY(Current(token)&&Consume(token,tuple,DrawRole::Original,material));
    VERIFY(MatchesOpticSegment(token,uintptr_t(instance),key,0,a.slot,a.base,a.vertices,a.faces,first));
    VERIFY(!MatchesOpticSegment(token,uintptr_t(instance),key,0,a.slot+1,a.base,a.vertices,a.faces,first));
    VERIFY(!MatchesOpticSegment(token,uintptr_t(instance),key,0,a.slot,a.base,a.vertices,a.faces,first+1));
    Displayed prior{};
    VERIFY(DisplayedOpticLod(token,uintptr_t(gun),prior.instance,prior.mesh,prior.lod));
    prior.revision=revision;
    VERIFY(prior.instance==uintptr_t(instance)&&prior.mesh==key&&prior.lod==0);
    VERIFY(!prior.changed(prior.instance,key,0,revision));
    VERIFY(!prior.changed(prior.instance,key,1,revision+1));
    BYTE sibling[sizeof instance];memcpy(sibling,instance,sizeof sibling);
    put(record,0x118,sibling+0x34);
    Displayed rejected{};
    VERIFY(!DisplayedOpticLod(token,uintptr_t(gun),rejected.instance,rejected.mesh,rejected.lod));
    VERIFY(!MatchesOpticSegment(token,uintptr_t(instance),key,0,a.slot,a.base,a.vertices,a.faces,first));
    put(record,0x118,instance+0x34);
    put(record,0x114,1u);
    VERIFY(!MatchesOpticSegment(token,uintptr_t(instance),key,0,a.slot,a.base,a.vertices,a.faces,121));
    put(record,0x114,0u);
    VERIFY(MatchesOpticSegment(token,uintptr_t(instance),key,0,a.slot,a.base,a.vertices,a.faces,120));
    put(record,0x114,3*a.faces);
    // The first real selection must work in the default mode before F8.
    VERIFY(wrapped->mode==LensMode::Normal);
    effectControlCallback.store(&controls);
    coverage::Ref<IDirect3DSurface9> back;
    VERIFY(d->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,back.out())==S_OK);
    LARGE_INTEGER startQpc{},warmQpc{},firstQpc{},endQpc{},frequency{};QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&startQpc);
    wrapped->draw_marker(back.p);
    QueryPerformanceCounter(&warmQpc);
    const auto shader=wrapped->modelPass.geometry.ps[1].p;
    const auto seed=wrapped->zoom.gpu.raw.seedPixel.p;
    const auto scene=wrapped->zoom.gpu.scene.p;
    const auto mask=wrapped->zoom.gpu.mask.p;
    VERIFY(shader&&seed&&scene&&mask&&!wrapped->modelPass.preparePending);
    VERIFY(wrapped->BeginScene()==S_OK);
    VERIFY(wrapped->Clear(0,nullptr,D3DCLEAR_ZBUFFER,0,1,0)==S_OK);
    D3DRECT rim[]={{65,85,70,155},{131,85,136,155},{70,85,131,90},{70,151,131,156}};
    VERIFY(d->Clear(4,rim,D3DCLEAR_ZBUFFER,0,.3f,0)==S_OK);
    VERIFY(d->SetRenderState(D3DRS_ALPHABLENDENABLE,TRUE)==S_OK);
    VERIFY(d->SetRenderState(D3DRS_ZWRITEENABLE,FALSE)==S_OK);
    coverage::DrawArgs draw{D3DPT_TRIANGLELIST,INT(a.base),0,a.vertices,first,a.faces};
    VERIFY(d->SetRenderState(D3DRS_DESTBLEND,D3DBLEND_ONE)==S_OK);
    VERIFY(!wrapped->draw_model_optic(draw,token,material));
    VERIFY(d->SetRenderState(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA)==S_OK);
    VERIFY(d->SetRenderState(D3DRS_ZWRITEENABLE,TRUE)==S_OK);
    VERIFY(!wrapped->draw_model_optic(draw,token,material));
    VERIFY(d->SetRenderState(D3DRS_ZWRITEENABLE,FALSE)==S_OK);
    put(record,0x118,sibling+0x34);
    VERIFY(!wrapped->draw_model_optic(draw,token,material));put(record,0x118,instance+0x34);
    auto invalid=material;invalid.reason=MaterialReason::ReadFault;invalid.classification=MaterialClass::Unknown;
    VERIFY(!wrapped->draw_model_optic(draw,token,invalid));
    VERIFY(!wrapped->modelPass.attempted);
    // The actual LOD advances independently of the FOV. Do not wait eight frames.
    BYTE levels[144]{},slots[32]{};
    put(levels+72,0,1u);memcpy(slots+16,materials,16);
    put(group,4,levels);put(group,8,levels+144);put(group,20,slots);put(group,24,slots+32);
    put(instance,0x290,1u);put(instance,0x284,levels+72);put(instance,0x288,slots+16);
    VERIFY(catalog.put(key,revision,1,s));
    VERIFY(lookup()&&proof.lod==1&&prior.changed(proof.instance,proof.mesh,proof.lod,proof.revision));
    // A sibling is never a substitute for the currently displayed LOD.
    put(record,0x118,sibling+0x34);
    VERIFY(!wrapped->draw_model_optic(draw,token,material)&&!wrapped->modelPass.attempted);
    put(record,0x118,instance+0x34);
    QueryPerformanceCounter(&firstQpc);
    VERIFY(wrapped->try_lens(draw,nullptr,material,&token,false)==S_OK);
    QueryPerformanceCounter(&endQpc);
    fprintf(output,"prewarm_us=%.2f first_path_us=%.2f\n",
        1e6*(warmQpc.QuadPart-startQpc.QuadPart)/frequency.QuadPart,
        1e6*(endQpc.QuadPart-firstQpc.QuadPart)/frequency.QuadPart);
    VERIFY(shader==wrapped->modelPass.geometry.ps[1].p&&seed==wrapped->zoom.gpu.raw.seedPixel.p&&
        scene==wrapped->zoom.gpu.scene.p&&mask==wrapped->zoom.gpu.mask.p);
    VERIFY(wrapped->frameComposited&&wrapped->currentLiveMask);
    auto& t=wrapped->performance.frame().sceneReceipt.modelTiming;
    VERIFY(t.weapon==sample.weapon&&t.level==sample.level&&t.lod==1&&t.submitQpc>=t.matchQpc&&t.matchQpc&&!t.conflict);
    VERIFY(!wrapped->draw_model_optic(draw,token,material));
    VERIFY(wrapped->EndScene()==S_OK);
    scopes_.End(scope,false);
    VERIFY(!MatchesOpticSegment(token,uintptr_t(instance),key,1,a.slot,a.base,a.vertices,a.faces,first));
    wrapped->clear_probe();++wrapped->frameSerial;wrapped->frameComposited=false;
    wrapped->modelPass.suspend();
    VERIFY(!wrapped->modelPass.geometry.width&&wrapped->modelPass.geometry.ps[1].p==shader);
    wrapped->draw_marker(back.p);
    VERIFY(wrapped->modelPass.geometry.ps[1].p==shader&&wrapped->zoom.gpu.raw.seedPixel.p==seed);
    // Actual single-part opaque L86A2 LOD. Construct a controlled camera
    // and hardware depth opening. No transparent DIP or reticle mesh exists.
    const D3DVERTEXELEMENT9 decl[]={
        {0,0,D3DDECLTYPE_FLOAT3,D3DDECLMETHOD_DEFAULT,D3DDECLUSAGE_POSITION,0},
        {0,12,D3DDECLTYPE_FLOAT3,D3DDECLMETHOD_DEFAULT,D3DDECLUSAGE_NORMAL,0},
        {0,24,D3DDECLTYPE_D3DCOLOR,D3DDECLMETHOD_DEFAULT,D3DDECLUSAGE_BLENDINDICES,0},D3DDECL_END()};
    coverage::Ref<IDirect3DVertexDeclaration9> layout;
    VERIFY(d->CreateVertexDeclaration(decl,layout.out())==S_OK);
    BYTE declaration[16]{};put(declaration,8,layout.p);
    std::vector<BYTE> nativeVB(48*tube.vertices),nativeIB(6*tube.faces);
    FILE* model=fopen("tube.bin","rb");VERIFY(model);
    VERIFY(fread(nativeVB.data(),48,tube.vertices,model)==tube.vertices);
    VERIFY(fread(nativeIB.data(),6,tube.faces,model)==tube.faces);fclose(model);
    put(definition,0x90,nativeVB.data());put(definition,0x98,nativeIB.data());
    put(definition,0xa0,declaration);put(definition,0xac,4u);
    put(definition,0xb0,48u);put(definition,0xb4,tube.vertices);
    put(definition,0xd4,group+32);put(definition,0xd8,group+32);
    put(group,28,slots+32);put(slots+16,8,list+4);put(slots+16,12,list+4);
    VERIFY(tube.part==0&&tube.base==0&&tube.faces>320&&tube.vertices>192);
    put(g,0x160,0u);put(g,0x164,tube.base);put(g,0x168,0u);put(g,0x170,tube.vertices);
    put(g,0x16c,tube.faces);put(record,0x114,0u);put(list,4*tube.slot,g);put(definition,0xb8,3*tube.faces);
    bf2oe_sight_mesh::snapshot(definition);
    const float distance=120*tube.rx/30;
    world[12]=-tube.x;world[13]=-tube.y;world[14]=distance-tube.z;
    VERIFY(lookup()&&proof.selection.anchor.role==Role::Tube);
    effectControlCallback.store(&controls);
    VERIFY(wrapped->BeginScene()==S_OK);
    VERIFY(wrapped->Clear(0,nullptr,D3DCLEAR_ZBUFFER,0,1,0)==S_OK);
    // The wrapper must wait for the actual opaque draw: no rim exists yet.
    VERIFY(d->Clear(0,nullptr,D3DCLEAR_TARGET,0xff181818,1,0)==S_OK);
    D3DRECT dot{170,117,174,124};
    VERIFY(d->Clear(1,&dot,D3DCLEAR_TARGET,0xffeeeeee,1,0)==S_OK);
    struct V{float x,y,z,w;DWORD color;};
    coverage::Ref<IDirect3DVertexBuffer9> vb;coverage::Ref<IDirect3DIndexBuffer9> ib;
    constexpr DWORD fvf=D3DFVF_XYZRHW|D3DFVF_DIFFUSE;
    VERIFY(d->CreateVertexBuffer(tube.vertices*sizeof(V),D3DUSAGE_WRITEONLY,fvf,D3DPOOL_DEFAULT,vb.out(),nullptr)==S_OK);
    VERIFY(d->CreateIndexBuffer(tube.faces*6,D3DUSAGE_WRITEONLY,D3DFMT_INDEX16,D3DPOOL_DEFAULT,ib.out(),nullptr)==S_OK);
    V* vs=nullptr;WORD* is=nullptr;
    VERIFY(vb.p->Lock(0,0,(void**)&vs,0)==S_OK&&ib.p->Lock(0,0,(void**)&is,0)==S_OK);
    for(unsigned j=0;j<tube.vertices;j++){
        float values[12];memcpy(values,nativeVB.data()+48*j,48);
        const float zEye=values[2]+distance-tube.z;
        VERIFY(zEye>.01f);
        vs[j]={159.5f+120.f*(values[0]-tube.x)/zEye,119.5f-120.f*(values[1]-tube.y)/zEye,
            1.f-.01f/zEye,1.f/zEye,0xff402010};
    }
    memcpy(is,nativeIB.data(),6*tube.faces);
    VERIFY(ib.p->Unlock()==S_OK&&vb.p->Unlock()==S_OK);
    VERIFY(d->SetStreamSource(0,vb.p,0,sizeof(V))==S_OK&&d->SetIndices(ib.p)==S_OK);
    VERIFY(d->SetVertexShader(nullptr)==S_OK&&d->SetPixelShader(nullptr)==S_OK&&d->SetFVF(fvf)==S_OK);
    VERIFY(d->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE)==S_OK&&d->SetRenderState(D3DRS_LIGHTING,FALSE)==S_OK);
    VERIFY(d->SetRenderState(D3DRS_ZFUNC,D3DCMP_LESSEQUAL)==S_OK);
    VERIFY(d->SetRenderState(D3DRS_ALPHABLENDENABLE,FALSE)==S_OK);
    VERIFY(d->SetRenderState(D3DRS_ZENABLE,D3DZB_TRUE)==S_OK);
    VERIFY(d->SetRenderState(D3DRS_ZWRITEENABLE,TRUE)==S_OK);
    // Reference color and a four-connected CPU oracle from the unmodified
    // reference pass, using the exact same real vertices and indices.
    VERIFY(d->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,0,0,tube.vertices,0,tube.faces)==S_OK);
    D3DSURFACE_DESC desc{};VERIFY(back.p->GetDesc(&desc)==S_OK);
    coverage::Ref<IDirect3DSurface9> readSurface;
    VERIFY(d->CreateOffscreenPlainSurface(320,240,desc.Format,D3DPOOL_SYSTEMMEM,readSurface.out(),nullptr)==S_OK);
    VERIFY(d->GetRenderTargetData(back.p,readSurface.p)==S_OK);
    D3DLOCKED_RECT data{};VERIFY(readSurface.p->LockRect(&data,nullptr,D3DLOCK_READONLY)==S_OK);
    std::vector<DWORD> original(320*240);
    for(int y=0;y<240;++y)memcpy(original.data()+320*y,(BYTE*)data.pBits+y*data.Pitch,320*4);
    VERIFY(readSurface.p->UnlockRect()==S_OK);
    std::vector<BYTE> aperture(320*240);
    std::vector<int> queue{120*320+160};aperture[queue[0]]=1;
    for(size_t i=0;i<queue.size();++i){
        int j=queue[i];VERIFY(j>319&&j<239*320&&j%320!=0&&j%320!=319);
        for(int p:{j-1,j+1,j-320,j+320}){
            if(!aperture[p]&&(original[p]&0xffffff)!=0x402010u){
                aperture[p]=1;queue.push_back(p);
            }
        }
    }
    VERIFY(queue.size()>500);
    VERIFY(d->Clear(0,nullptr,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER,0xff181818,1,0)==S_OK);
    VERIFY(d->Clear(1,&dot,D3DCLEAR_TARGET,0xffeeeeee,1,0)==S_OK);
    tuple={uintptr_t(wrapped),D3DPT_TRIANGLELIST,0,0,tube.vertices,0,tube.faces};
    material={MaterialClass::KnownReject,MaterialReason::AlphaMismatch,5,0};
    draw={D3DPT_TRIANGLELIST,0,0,tube.vertices,0,tube.faces};
    scopes_.Begin(scope,GetCurrentThreadId(),42,tuple,material,uintptr_t(g),uintptr_t(record));
    VERIFY(Current(token)&&Consume(token,tuple,DrawRole::Original,material));
    VERIFY(!wrapped->draw_model_optic(draw,token,material,true));
    sight=bf2oe_hud_gui::GenericSide;
    VERIFY(!wrapped->draw_model_optic(draw,token,material,true));
    sight=bf2oe_hud_gui::NativeAim;
    VERIFY(!wrapped->draw_model_optic(draw,token,material));
    VERIFY(!wrapped->modelPass.attempted);
    scopes_.End(scope,false);
    scopes_.Begin(scope,GetCurrentThreadId(),42,tuple,material,uintptr_t(g),uintptr_t(record));
    VERIFY(wrapped->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,0,0,tube.vertices,0,tube.faces)==S_OK);
    VERIFY(!strcmp(wrapped->performance.frame().sceneReceipt.mask,"model_opaque_tube"));
    scopes_.End(scope,false);
    VERIFY(wrapped->EndScene()==S_OK);
    VERIFY(d->GetRenderTargetData(back.p,readSurface.p)==S_OK);
    VERIFY(readSurface.p->LockRect(&data,nullptr,D3DLOCK_READONLY)==S_OK);
    unsigned changed=0,escaped=0;
    for(int y=0;y<240;y++)for(int x=0;x<320;x++){
        const auto pixel=((DWORD*)((BYTE*)data.pBits+y*data.Pitch))[x]&0xffffff;
        const bool inside=aperture[320*y+x]!=0;
        const auto before=original[320*y+x]&0xffffff;
        if(pixel!=before){if(inside)++changed;else ++escaped;}
    }
    VERIFY(readSurface.p->UnlockRect()==S_OK);
    fprintf(output,"solid area=%u changed=%u outside=%u\n",unsigned(queue.size()),changed,escaped);
    if(!changed){
        auto& ctx=wrapped->modelPass.geometry;
        for(auto plane:{&ctx.axis,&ctx.bounds,&ctx.rows,&ctx.checked}){
            bool one=plane==&ctx.axis||plane==&ctx.bounds;
            coverage::Ref<IDirect3DSurface9> r;
            VERIFY(d->CreateOffscreenPlainSurface(plane==&ctx.axis||plane==&ctx.rows?2:1,one?1:240,D3DFMT_A32B32G32R32F,D3DPOOL_SYSTEMMEM,r.out(),nullptr)==S_OK);
            VERIFY(d->GetRenderTargetData(plane->rt.p,r.p)==S_OK);
            VERIFY(r.p->LockRect(&data,nullptr,D3DLOCK_READONLY)==S_OK);
            for(int j=0;j<(one?1:240);j++){
                float* line=(float*)((BYTE*)data.pBits+data.Pitch*j);
                auto begin=aperture.begin()+320*j;
                auto first=std::find(begin,begin+320,1);
                if(one||((first!=begin+320||line[2])&&line[1]-line[0]!=std::count(begin,begin+320,1)))
                    fprintf(output,"plane %d y%d %g %g %g %g cpu=%d..%d\n",plane==&ctx.checked,j,line[0],line[1],line[2],line[3],int(first-begin),int(std::find(first,begin+320,0)-begin));
            }
            r.p->UnlockRect();
        }
    }
    VERIFY(changed>0&&escaped==0);
    d->SetStreamSource(0,nullptr,0,0);d->SetIndices(nullptr);
    // Remove only the glass from a real multi-material optic. The annulus
    // must be recognized without testing a fictitious filled center.
    ++wrapped->frameSerial;wrapped->frameComposited=false;
    Selection hollow{};hollow.anchor=ring;hollow.rings=1;
    const auto ringRevision=bf2oe_sight::BeginMesh(key);
    VERIFY(ringRevision&&catalog.put(key,ringRevision,1,hollow));
    VERIFY(catalog.possible(ring.vertices,ring.faces)&&ring.part==0);
    put(g,0x160,1u);put(g,0x164,ring.base);put(g,0x170,ring.vertices);put(g,0x16c,ring.faces);
    put(slots+16,8,list+sizeof list);put(slots+16,12,list+sizeof list);
    put(list,4*ring.slot,g);put(definition,0xb8,3*ring.faces);
    world[12]=-ring.x;world[13]=-ring.y;world[14]=120*ring.rx/30-ring.z;
    VERIFY(lookup()&&proof.selection.anchor.role==Role::Ring);
    VERIFY(wrapped->BeginScene()==S_OK&&wrapped->Clear(0,nullptr,D3DCLEAR_ZBUFFER,0,1,0)==S_OK);
    D3DRECT border[]={{125,85,130,156},{191,85,196,156},{130,85,191,90},{130,151,191,156}};
    VERIFY(d->Clear(4,border,D3DCLEAR_ZBUFFER,0,.3f,0)==S_OK);
    VERIFY(d->SetRenderState(D3DRS_ALPHABLENDENABLE,TRUE)==S_OK);
    VERIFY(d->SetRenderState(D3DRS_ZWRITEENABLE,FALSE)==S_OK);
    VERIFY(d->SetRenderState(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA)==S_OK);
    tuple={uintptr_t(wrapped),D3DPT_TRIANGLELIST,INT(ring.base),0,ring.vertices,0,ring.faces};
    material={MaterialClass::Eligible,MaterialReason::None,5,1};
    draw={D3DPT_TRIANGLELIST,INT(ring.base),0,ring.vertices,0,ring.faces};
    scopes_.Begin(scope,GetCurrentThreadId(),42,tuple,material,uintptr_t(g),uintptr_t(record));
    VERIFY(Current(token)&&Consume(token,tuple,DrawRole::Original,material));
    VERIFY(wrapped->try_lens(draw,nullptr,material,&token,false)==S_OK);
    VERIFY(!strcmp(wrapped->performance.frame().sceneReceipt.mask,"model_open_ring"));
    VERIFY(wrapped->EndScene()==S_OK);
    scopes_.End(scope,false);
    // The first opaque segment has no complete rim. Simulate a later
    // segment closing the aperture before its separate reticle arrives.
    ++wrapped->frameSerial;wrapped->frameComposited=false;
    Selection layered{};layered.anchor=ring;layered.anchor.role=Role::Tube;
    layered.anchor.paired=true;layered.rings=layered.flat=1;
    layered.overlay=ring;layered.overlay.role=Role::Flat;
    layered.overlay.slot=ring.slot+1;layered.overlay.base+=100;
    VERIFY(catalog.put(key,bf2oe_sight::BeginMesh(key),1,layered));
    VERIFY(wrapped->BeginScene()==S_OK&&wrapped->Clear(0,nullptr,D3DCLEAR_ZBUFFER,0,1,0)==S_OK);
    VERIFY(d->Clear(0,nullptr,D3DCLEAR_TARGET,0xff181818,1,0)==S_OK);
    VERIFY(d->Clear(1,&dot,D3DCLEAR_TARGET,0xffeeeeee,1,0)==S_OK);
    VERIFY(d->Clear(3,border,D3DCLEAR_ZBUFFER,0,.3f,0)==S_OK);
    put(g,0x160,0u);
    VERIFY(d->SetRenderState(D3DRS_ALPHABLENDENABLE,FALSE)==S_OK);
    material={MaterialClass::KnownReject,MaterialReason::AlphaMismatch,5,0};
    scopes_.Begin(scope,GetCurrentThreadId(),42,tuple,material,uintptr_t(g),uintptr_t(record));
    VERIFY(Current(token)&&Consume(token,tuple,DrawRole::Original,material));
    VERIFY(!wrapped->draw_model_optic(draw,token,material,true)&&!wrapped->modelPass.attempted);
    scopes_.End(scope,false);
    VERIFY(d->Clear(1,border+3,D3DCLEAR_ZBUFFER,0,.3f,0)==S_OK);
    VERIFY(d->SetRenderState(D3DRS_ALPHABLENDENABLE,TRUE)==S_OK);
    put(g,0x160,1u);put(g,0x164,layered.overlay.base);
    put(list,4*layered.overlay.slot,g);
    tuple={uintptr_t(wrapped),D3DPT_TRIANGLELIST,INT(layered.overlay.base),0,ring.vertices,0,ring.faces};
    draw.base=INT(layered.overlay.base);
    material={MaterialClass::Eligible,MaterialReason::None,5,1};
    scopes_.Begin(scope,GetCurrentThreadId(),42,tuple,material,uintptr_t(g),uintptr_t(record));
    VERIFY(Current(token)&&Consume(token,tuple,DrawRole::Original,material));
    VERIFY(wrapped->try_lens(draw,nullptr,material,&token,false)==S_OK);
    VERIFY(!strcmp(wrapped->performance.frame().sceneReceipt.mask,"model_tube_before_overlay"));
    scopes_.End(scope,false);
    VERIFY(wrapped->EndScene()==S_OK);
    VERIFY(d->GetRenderTargetData(back.p,readSurface.p)==S_OK);
    VERIFY(readSurface.p->LockRect(&data,nullptr,D3DLOCK_READONLY)==S_OK);
    int delta=0;
    for(int y=0;y<240;++y)for(int x=0;x<320;++x){
        DWORD c=((DWORD*)((BYTE*)data.pBits+y*data.Pitch))[x]&255;
        if(c!=(y>=117&&y<124&&x>=170&&x<174?238:24)){
            VERIFY(x>=130&&x<191&&y>=90&&y<151);++delta;
        }
    }
    VERIFY(readSurface.p->UnlockRect()==S_OK&&delta>0);
    fprintf(output,"surface delayed-rim changed=%d\n",delta);
    // Pure tube: only three walls at the opaque draw, fourth at HUD.
    ++wrapped->frameSerial;wrapped->frameComposited=false;
    reticleScopeInstalled=true;configuredEffects|=bf2oe_lens_effect::AdsReticleClip;
    layered.overlay={};layered.flat=0;
    VERIFY(catalog.put(key,bf2oe_sight::BeginMesh(key),1,layered));
    put(g,0x160,0u);put(g,0x164,ring.base);
    tuple={uintptr_t(wrapped),D3DPT_TRIANGLELIST,INT(ring.base),0,ring.vertices,0,ring.faces};
    draw.base=INT(ring.base);
    material={MaterialClass::KnownReject,MaterialReason::AlphaMismatch,5,0};
    VERIFY(wrapped->BeginScene()==S_OK&&wrapped->Clear(0,nullptr,D3DCLEAR_ZBUFFER,0,1,0)==S_OK);
    VERIFY(d->Clear(3,border,D3DCLEAR_ZBUFFER,0,.3f,0)==S_OK);
    VERIFY(d->SetRenderState(D3DRS_ALPHABLENDENABLE,FALSE)==S_OK);
    scopes_.Begin(scope,GetCurrentThreadId(),42,tuple,material,uintptr_t(g),uintptr_t(record));
    VERIFY(Current(token)&&Consume(token,tuple,DrawRole::Original,material));
    VERIFY(!wrapped->draw_model_optic(draw,token,material,true));
    VERIFY(!wrapped->modelPass.attempted&&wrapped->modelPass.pending.owner.sight);
    scopes_.End(scope,false);
    VERIFY(d->Clear(1,border+3,D3DCLEAR_ZBUFFER,0,.3f,0)==S_OK);
    VERIFY(wrapped->complete_aperture(sample,sight,true));
    VERIFY(!strcmp(wrapped->performance.frame().sceneReceipt.mask,"tube_at_hud"));
    VERIFY(wrapped->reticleClip.frame==wrapped->frameSerial);
    VERIFY(wrapped->EndScene()==S_OK&&!wrapped->modelPass.pending.owner.sight);
    reticleScopeInstalled=false;configuredEffects&=~bf2oe_lens_effect::AdsReticleClip;
    VERIFY(d->SetRenderState(D3DRS_ALPHABLENDENABLE,TRUE)==S_OK);
    put(g,0x160,1u);
    if(FILE* f=fopen("feedback.bin","rb")){
        U h[6],count=0;
        while(fread(h,sizeof h,1,f)==1){
            VERIFY(h[1]<MaxLods&&h[5]%4==0&&h[5]<=65536);
            std::vector<DWORD> ps(h[5]/4);VERIFY(fread(ps.data(),4,ps.size(),f)==ps.size());
            auto sampler=bf2oe_shader_sampler::resolve(ps.data(),ps.size());
            Borrowed mesh{};mesh.count=h[1]+1;mesh.stride=48;
            auto& l=mesh.lod[h[1]];std::vector<Byte> verts,inds;
            for(U j=0;j<h[4];++j){
                U m[4];VERIFY(fread(m,sizeof m,1,f)==1&&m[0]<MaxSegments);
                l.n=m[0]+1;l.segments[m[0]]={mesh.vcount,mesh.icount,m[2],m[3],m[1]};
                verts.resize(48*(mesh.vcount+m[2]));inds.resize(2*(mesh.icount+3*m[3]));
                VERIFY(fread(verts.data()+48*mesh.vcount,48,m[2],f)==m[2]);
                VERIFY(fread(inds.data()+2*mesh.icount,6,m[3],f)==m[3]);
                mesh.vcount+=m[2];mesh.icount+=3*m[3];
            }
            mesh.vb=verts.data();mesh.ib=inds.data();
            auto pick=bf2oe_model::tube::for_lod(mesh,h[1],false,true);
            if(h[0]==4)pick.use_alternate();
            fprintf(output,"feedback %u expected=%u/%u got=%u/%u role=%u sampler=%u/%u\n",
                h[0],h[2],h[3],pick.anchor.vertices,pick.anchor.faces,U(pick.anchor.role),U(sampler.reason),sampler.slot);
            VERIFY(sampler.reason==bf2oe_shader_sampler::Reason::Resolved);
            if(h[0]==7){
                // Two off-axis panels. Only the authored marker distinguishes them.
                VERIFY(!pick.unique()&&sampler.slot==3);
                FILE* raw=fopen("captured-marker.bin","wb");VERIFY(raw);
                VERIFY(fwrite(ps.data(),4,ps.size(),raw)==ps.size());fclose(raw);
            }else{
                VERIFY(pick.unique()&&pick.anchor.vertices==h[2]&&pick.anchor.faces==h[3]);
                if(h[0]==4||h[0]==5)VERIFY(pick.otherFaces&&sampler.slot==3);
            }
            ++count;
        }
        fclose(f);VERIFY(count==12);
    }
    // Independent paired sheets on several bones plus a loose triangle.
    for(unsigned axes:{2u,3u,4u,5u}){
        Borrowed b{};b.stride=48;b.count=1;b.lod[0].n=1;
        b.vcount=8*axes+3;b.icount=12*axes+3;
        std::vector<Byte> v(48*b.vcount);
        std::vector<WORD> ids;
        for(unsigned sheet=0;sheet<2*axes;++sheet){
            WORD start=WORD(sheet*4);
            for(int k=0;k<4;++k){
                Point pt{(k&1)*.02f,(k>>1)*.02f,(sheet%2)*.02f};
                memcpy(&v[48*(start+k)],&pt,sizeof pt);
                v[48*(start+k)+24]=Byte(sheet/2);
            }
            for(int k:{0,1,2,2,1,3})ids.push_back(start+(sheet%2?3-k:k));
            if(sheet%2){std::swap(ids[ids.size()-1],ids[ids.size()-2]);std::swap(ids[ids.size()-4],ids[ids.size()-5]);}
        }
        for(unsigned k=b.vcount-3;k<b.vcount;++k)ids.push_back(WORD(k));
        b.vb=v.data();b.ib=(Byte*)ids.data();
        b.lod[0].segments[0]={0,0,b.vcount,b.icount/3,1};
        auto multi=select(b,0);
        VERIFY(axes==5?!multi.unique():multi.sharedSegment&&multi.lanes==axes);
    }
    // Known channel coverage: the previous winner may win a near tie but
    // cannot authorize an empty or oversized candidate.
    {
        live_mask_capture::Context input,outputMask;
        live_mask_bounds::Context reduction;
        VERIFY(live_mask_capture::prepare(d,input,desc)==S_OK);
        VERIFY(live_mask_capture::prepare(d,outputMask,desc)==S_OK);
        coverage::Ref<IDirect3DSurface9> readBox;
        VERIFY(d->CreateOffscreenPlainSurface(1,1,D3DFMT_A32B32G32R32F,D3DPOOL_SYSTEMMEM,readBox.out(),nullptr)==S_OK);
        for(int step=0;step<6;++step){
            VERIFY(d->ColorFill(input.target.p,nullptr,0)==S_OK);
            RECT left{130,110,150,130},right{169,110,189,130},oversize{5,2,315,80},last{230,110,250,130};
            if(step<3)VERIFY(d->ColorFill(input.target.p,&left,0x00ff0000)==S_OK);
            if(step>0&&step<4)VERIFY(d->ColorFill(input.target.p,&right,0x0000ff00)==S_OK);
            if(step<5)VERIFY(d->ColorFill(input.target.p,&last,0x000000ff)==S_OK);
            VERIFY(d->ColorFill(input.target.p,&oversize,0xff000000)==S_OK);
            VERIFY(d->BeginScene()==S_OK);
            auto b=live_mask_bounds::evaluate(d,reduction,input.texture.p,320,240,4,80,step!=0&&step!=2,outputMask.target.p);
            VERIFY(b.eligible&&b.restored&&d->EndScene()==S_OK);
            VERIFY(d->GetRenderTargetData(reduction.selected.surface.p,readBox.p)==S_OK);
            D3DLOCKED_RECT lock{};VERIFY(readBox.p->LockRect(&lock,nullptr,D3DLOCK_READONLY)==S_OK);
            auto x=static_cast<float*>(lock.pBits)[0];
            VERIFY(readBox.p->UnlockRect()==S_OK);
            fprintf(output,"surface competition step=%d x=%g\n",step,x);
            VERIFY(x==(step<2?130:step<4?169:step==4?230:0));
        }
    }
    // Real material topology, controlled screen projection and no near view.
    material={MaterialClass::KnownReject,MaterialReason::TechniqueMismatch,10,1};
    material.techniqueLength=11;memcpy(material.technique,"AlphaEnvMap",11);
    put(view,0x424,1u);
    memset(instance+0x84,0,64);
    put(record,0x114,0u);
    std::vector<const char*> cases={"m24_pro.bin","bocw_xm4_holoscout.bin","bf4_g18_delta.bin","bf4_m16a4_m145.bin"};
    if(GetFileAttributesA("usrif_m4eotech.bin")!=INVALID_FILE_ATTRIBUTES)
        cases.insert(cases.end(),{"usrif_m4eotech.bin","insrg_sig552_okp.bin","insrg_nagantzf.bin"});
    cases.insert(cases.end(),{"mw_scare.bin","mw_scare.bin"});
    bool secondAxis=false;
    for(auto name:cases){
        FILE* f=fopen(name,"rb");VERIFY(f);
        U h[6];VERIFY(fread(h,sizeof h,1,f)==1);
        U level=h[0],base=h[1],nv=h[2],start=h[3],nf=h[4];
        Borrowed b{};b.count=level+1;b.stride=48;
        std::vector<Byte> vtx,idx;
        auto& layer=b.lod[level];
        for(U j=0;j<h[5];++j){
            U m[4];VERIFY(fread(m,sizeof m,1,f)==1&&m[0]<MaxSegments);
            layer.n=m[0]+1;layer.segments[m[0]]={b.vcount,b.icount,m[2],m[3],m[1]};
            vtx.resize(48*(b.vcount+m[2]));idx.resize(2*(b.icount+3*m[3]));
            VERIFY(fread(vtx.data()+48*b.vcount,48,m[2],f)==m[2]);
            VERIFY(fread(idx.data()+2*b.icount,6,m[3],f)==m[3]);
            b.vcount+=m[2];b.icount+=3*m[3];
        }
        fclose(f);b.vb=vtx.data();b.ib=idx.data();
        auto chosen=bf2oe_model::tube::for_lod(b,level,false,true);
        const bool shared=!strcmp(name,"mw_scare.bin");
        if(shared){
            VERIFY(chosen.sharedSegment&&chosen.otherFaces&&chosen.eyeFaces);
            auto shuffled=idx;
            auto& raw=layer.segments[chosen.anchor.slot];
            auto first=shuffled.begin()+2*raw.index;
            std::rotate(first,first+6*(raw.faces/2),first+6*raw.faces);
            b.ib=shuffled.data();
            auto reordered=bf2oe_model::select(b,level);
            VERIFY(reordered.sharedSegment&&reordered.anchor.x==chosen.anchor.x&&
                   reordered.alternate.x==chosen.alternate.x&&reordered.eyeFaces==chosen.eyeFaces);
            first[0]=first[1]=255;
            VERIFY(!bf2oe_model::select(b,level).unique());
            b.ib=idx.data();
            const auto oldPart=vtx[48*raw.first+24];
            vtx[48*raw.first+24]=oldPart+1;
            VERIFY(!bf2oe_model::select(b,level).unique());
            vtx[48*raw.first+24]=oldPart;
            chosen.alternate.base=base;
            put(levels,0,1u);memcpy(instance+0x84,projection,sizeof projection);
            material={MaterialClass::Eligible,MaterialReason::None,10,1};
            const auto& aim=secondAxis?chosen.alternate:chosen.anchor;
            world[12]=-aim.x;world[13]=-aim.y;world[14]=.28f-aim.z;
        }
        auto& lens=chosen.anchor;
        fprintf(output,"surface %s role=%u v=%u faces=%u eye=%u\n",name,U(lens.role),lens.vertices,lens.faces,chosen.eyeFaces);
        VERIFY(chosen.unique()&&lens.vertices==nv&&lens.faces==nf);
        if(!strcmp(name,"insrg_nagantzf.bin"))VERIFY(lens.slot==4&&lens.paired);
        if(!strcmp(name,"usrif_m4eotech.bin"))VERIFY(lens.slot==8&&lens.paired);
        auto seg=layer.segments[lens.slot];lens.base=base;
        VERIFY(catalog.put(key,bf2oe_sight::BeginMesh(key),level,chosen));
        put(instance,0x290,level);put(instance,0x284,levels+72*level);put(instance,0x288,slots+16*level);
        memcpy(slots+16*level,materials,16);put(list,4*lens.slot,g);
        put(g,0x164,base);put(g,0x168,start);put(g,0x16c,nf);put(g,0x170,nv);
        put(definition,0xb8,start+3*nf);
        if(shared){
            lookup();
            VERIFY(proof.selection.sharedSegment&&proof.selection.lanes==2);
            if(secondAxis)chosen.use_alternate();
            secondAxis=!secondAxis;
        }
        VERIFY(d->CreateVertexBuffer((base+nv)*sizeof(V),D3DUSAGE_WRITEONLY,fvf,D3DPOOL_DEFAULT,vb.out(),nullptr)==S_OK);
        VERIFY(d->CreateIndexBuffer(2*(start+nf*3),D3DUSAGE_WRITEONLY,D3DFMT_INDEX16,D3DPOOL_DEFAULT,ib.out(),nullptr)==S_OK);
        VERIFY(vb.p->Lock(0,0,(void**)&vs,0)==S_OK&&ib.p->Lock(0,0,(void**)&is,0)==S_OK);
        for(U j=0;j<nv;++j){
            Point p;memcpy(&p,b.vb+48*(seg.first+j),sizeof p);
            auto end=chosen.eyeIndices+3*chosen.eyeFaces;
            float offset=chosen.eyeFaces&&std::find(chosen.eyeIndices,end,j)==end?85.f:0.f;
            vs[base+j]={160+offset+30*(p.x-lens.x)/lens.rx,120-30*(p.y-lens.y)/lens.ry,.2f,1,0xffffffff};
        }
        memcpy(is+start,b.ib+2*seg.index,6*nf);
        VERIFY(vb.p->Unlock()==S_OK&&ib.p->Unlock()==S_OK);
        VERIFY(d->SetStreamSource(0,vb.p,0,sizeof(V))==S_OK&&d->SetIndices(ib.p)==S_OK);
        tuple={uintptr_t(wrapped),D3DPT_TRIANGLELIST,INT(base),0,nv,start,nf};
        draw={D3DPT_TRIANGLELIST,INT(base),0,nv,start,nf};
        coverage::Ref<IDirect3DSurface9> intermediate;
        if(shared)VERIFY(d->CreateRenderTarget(320,240,desc.Format,D3DMULTISAMPLE_NONE,0,FALSE,intermediate.out(),nullptr)==S_OK);
        for(UINT scenario=0;scenario<(shared?5u:2u);++scenario){
            const UINT cap=scenario==1?10:80;
            const bool post=shared&&scenario>=2&&scenario<=3;
            auto* outputTarget=post?intermediate.p:back.p;
            VERIFY(d->SetRenderTarget(0,outputTarget)==S_OK);
            wrapped->mode=cap==80?LensMode::Normal:LensMode::Force;
            wrapped->maximumExtentPercent=cap;
            ++wrapped->frameSerial;wrapped->frameComposited=false;
            VERIFY(wrapped->BeginScene()==S_OK);
            VERIFY(d->Clear(0,nullptr,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER,0xff181818,1,0)==S_OK);
            if(shared){
                reticleScopeInstalled=true;
                configuredEffects|=bf2oe_lens_effect::AdsReticleClip;
                if(post){
                    wrapped->modelPass.boundary(d,S_OK,false);
                    VERIFY(!wrapped->modelPass.ready());
                }
                wrapped->modelPass.boundary(d,S_OK,true);
                VERIFY(d->SetRenderState(D3DRS_CULLMODE,D3DCULL_CW)==S_OK);
            }
            D3DRECT marks[]={dot,{255,117,259,124}};
            VERIFY(d->Clear(2,marks,D3DCLEAR_TARGET,0xffeeeeee,1,0)==S_OK);
            scopes_.Begin(scope,GetCurrentThreadId(),42,tuple,material,uintptr_t(g),uintptr_t(record));
            VERIFY(Current(token)&&Consume(token,tuple,DrawRole::Original,material));
            VERIFY(wrapped->try_lens(draw,nullptr,material,&token,false)==S_OK);
            if(shared){
                VERIFY(wrapped->performance.frame().sceneReceipt.composite.color==uintptr_t(outputTarget));
                bf2oe_manual_capture::SelectedMask actual;size_t bytes=0;
                actual.capture(d,wrapped->modelPass.hint.texture.p,wrapped->modelPass.competing.selected.texture.p,
                    false,320,240,cap,42,bytes);
                actual.expand();
                VERIFY((actual.visible>0)==(cap==80));
                if(cap==80){
                    VERIFY(actual.image.argb[120*320+160]==0xffffffff&&actual.image.argb[120*320+245]==0xff000000);
                }else VERIFY(!strcmp(actual.status,"empty"));
            }
            VERIFY(!strcmp(wrapped->performance.frame().sceneReceipt.mask,shared?"model_shared_pane":chosen.eyeFaces?"model_eye_pane":"model_native_glass"));
            coverage::Ref<IDirect3DIndexBuffer9> original;
            VERIFY(d->GetIndices(original.out())==S_OK&&original.p==ib.p);
            VERIFY(wrapped->zoom.gpu.scene.p==scene);
            if(shared){
                DWORD cull=0;VERIFY(d->GetRenderState(D3DRS_CULLMODE,&cull)==S_OK&&cull==D3DCULL_CW);
                VERIFY(d->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE)==S_OK);
            }
            scopes_.End(scope,false);
            if(shared&&post){
                // Transfer only the published mask to the real HUD target.
                VERIFY(wrapped->reticleClip.valid&&wrapped->clipModel.mesh==key);
                VERIFY(d->SetRenderTarget(0,back.p)==S_OK);
                VERIFY(d->SetRenderState(D3DRS_COLORWRITEENABLE,0)==S_OK);
                auto& diag=wrapped->performance.frame().diagnostic;
                unsigned before=diag.hudSubmitted;
                if(scenario==3)put(instance,0x290,level+1);
                bf2oe_hud_reticle::insideReticleFlush=3620;
                VERIFY(wrapped->DrawPrimitive(D3DPT_TRIANGLELIST,0,1)==S_OK);
                bf2oe_hud_reticle::insideReticleFlush=0;
                VERIFY(diag.hudSubmitted==before+(scenario==2));
                put(instance,0x290,level);
                VERIFY(d->SetRenderState(D3DRS_COLORWRITEENABLE,15)==S_OK);
            }
            VERIFY(wrapped->EndScene()==S_OK);
            VERIFY(d->GetRenderTargetData(outputTarget,readSurface.p)==S_OK);
            VERIFY(readSurface.p->LockRect(&data,nullptr,D3DLOCK_READONLY)==S_OK);
            int changes=0;
            for(int y=0;y<240;++y)for(int x=0;x<320;++x){
                DWORD c=((DWORD*)((BYTE*)data.pBits+y*data.Pitch))[x]&255;
                bool mark=y>=117&&y<124&&((x>=170&&x<174)||(x>=255&&x<259));
                if(c!=(mark?238:24)){VERIFY(x<210);++changes;}
            }
            VERIFY(readSurface.p->UnlockRect()==S_OK);
            fprintf(output,"surface cap=%u changed=%d\n",cap,changes);
            if(shared)fprintf(output,"surface shared-axis depth=%f post=%d changed=%d\n",lens.z,post,changes);
            VERIFY((cap==80)==(changes>0));
        }
    }
    bf2oe_sight::RetireMesh(key);VERIFY(!lookup());
    // No mesh or alpha draw at all. HUD must belong to the active main sight.
    configuredEffects|=bf2oe_lens_effect::AdsReticleClip;
    reticleScopeInstalled=true;
    wrapped->maximumExtentPercent=80;
    wrapped->mode=LensMode::Normal;
    for(int scenario=0;scenario<4;++scenario){
        ++wrapped->frameSerial;wrapped->frameComposited=false;
        VERIFY(wrapped->BeginScene()==S_OK);
        VERIFY(wrapped->Clear(0,nullptr,D3DCLEAR_ZBUFFER,0,1,0)==S_OK);
        VERIFY(d->Clear(0,nullptr,D3DCLEAR_TARGET,0xff181818,1,0)==S_OK);
        VERIFY(d->Clear(1,&dot,D3DCLEAR_TARGET,0xffeeeeee,1,0)==S_OK);
        VERIFY(d->Clear(scenario==2?3:4,border,D3DCLEAR_ZBUFFER,0,.3f,0)==S_OK);
        sight=scenario==1?bf2oe_hud_gui::GenericSide:bf2oe_hud_gui::NativeAim;
        bf2oe_hud_reticle::insideReticleFlush=scenario==0?3621:3620;
        VERIFY(d->SetRenderState(D3DRS_COLORWRITEENABLE,0)==S_OK);
        VERIFY(wrapped->DrawPrimitive(D3DPT_TRIANGLELIST,0,1)==S_OK);
        VERIFY(d->SetRenderState(D3DRS_COLORWRITEENABLE,15)==S_OK);
        bf2oe_hud_reticle::insideReticleFlush=0;
        VERIFY(wrapped->frameComposited==(scenario>=2));
        VERIFY(wrapped->EndScene()==S_OK);
        VERIFY(d->GetRenderTargetData(back.p,readSurface.p)==S_OK);
        VERIFY(readSurface.p->LockRect(&data,nullptr,D3DLOCK_READONLY)==S_OK);
        int delta=0;
        for(int y=0;y<240;++y)for(int x=0;x<320;++x){
            DWORD c=((DWORD*)((BYTE*)data.pBits+y*data.Pitch))[x]&255;
            if(c!=(y>=117&&y<124&&x>=170&&x<174?238:24)){
                VERIFY(x>=130&&x<191&&y>=90&&y<151);++delta;
            }
        }
        VERIFY(readSurface.p->UnlockRect()==S_OK);
        fprintf(output,"surface HUD case=%d changed=%d\n",scenario,delta);
        VERIFY((delta>0)==(scenario==3));
    }
    VERIFY(bf2oe_hud_gui::primary_optic(4,bf2oe_mcx_optic::Base));
    VERIFY(bf2oe_hud_gui::primary_optic(6,bf2oe_mcx_optic::Combined));
    VERIFY(!bf2oe_hud_gui::primary_optic(4,bf2oe_mcx_optic::Combined));
    VERIFY(!bf2oe_hud_gui::primary_optic(7,bf2oe_mcx_optic::Combined));
    VERIFY(!bf2oe_hud_gui::primary_optic(4,bf2oe_mcx_optic::Transition));
    // Two disconnected apertures: a central decoy and a moving sight with a
    // larger rectangular transparent overlay. Its outline must never leak.
    VERIFY(d->CreateVertexBuffer(8*sizeof(V),D3DUSAGE_WRITEONLY,fvf,D3DPOOL_DEFAULT,vb.out(),nullptr)==S_OK);
    VERIFY(d->CreateIndexBuffer(12,D3DUSAGE_WRITEONLY,D3DFMT_INDEX16,D3DPOOL_DEFAULT,ib.out(),nullptr)==S_OK);
    VERIFY(ib.p->Lock(0,0,(void**)&is,0)==S_OK);
    const WORD tri[]={0,1,2,2,1,3};memcpy(is,tri,12);VERIFY(ib.p->Unlock()==S_OK);
    VERIFY(d->SetIndices(ib.p)==S_OK&&d->SetStreamSource(0,vb.p,0,sizeof(V))==S_OK);
    for(int shift:{-39,39,-35,35}){
        const int cx=160+shift;
        ++wrapped->frameSerial;wrapped->frameComposited=false;
        VERIFY(wrapped->BeginScene()==S_OK&&wrapped->Clear(0,nullptr,D3DCLEAR_ZBUFFER,0,1,0)==S_OK);
        VERIFY(d->Clear(0,nullptr,D3DCLEAR_TARGET,0xff181818,1,0)==S_OK);
        D3DRECT marks[]={{164,117,168,124},{cx+3,117,cx+7,124}};
        VERIFY(d->Clear(2,marks,D3DCLEAR_TARGET,0xffeeeeee,1,0)==S_OK);
        for(int x:{160,cx}){
            D3DRECT frame[]={{x-16,104,x-12,137},{x+13,104,x+17,137},
                             {x-12,104,x+13,108},{x-12,133,x+13,137}};
            VERIFY(d->Clear(4,frame,D3DCLEAR_ZBUFFER,0,.3f,0)==S_OK);
        }
        VERIFY(vb.p->Lock(0,0,(void**)&vs,0)==S_OK);
        for(int j=0;j<8;++j)vs[j]={(j<4?cx:160)+(j&1?16.f:-16.f),j&2?136.f:104.f,.2f,1,0};
        VERIFY(vb.p->Unlock()==S_OK);
        const coverage::DrawArgs overlay{D3DPT_TRIANGLELIST,0,0,4,0,2};
        auto& pass=wrapped->modelPass;
        bool withHud=abs(shift)==39;
        reticleScopeInstalled=withHud;
        if(withHud)configuredEffects|=bf2oe_lens_effect::AdsReticleClip;
        else configuredEffects&=~bf2oe_lens_effect::AdsReticleClip;
        put(g,0x164,0u);put(g,0x168,0u);put(g,0x16c,2u);put(g,0x170,4u);
        put(definition,0xb8,6u);
        tuple={uintptr_t(wrapped),D3DPT_TRIANGLELIST,0,0,4,0,2};
        material={MaterialClass::Eligible,MaterialReason::None,10,1};
        VERIFY(d->SetRenderState(D3DRS_SRCBLEND,D3DBLEND_SRCALPHA)==S_OK);
        VERIFY(d->SetRenderState(D3DRS_ZWRITEENABLE,FALSE)==S_OK);
        VERIFY(d->SetRenderState(D3DRS_ALPHABLENDENABLE,TRUE)==S_OK);
        VERIFY(d->SetRenderState(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA)==S_OK);
        scopes_.Begin(scope,GetCurrentThreadId(),42,tuple,material,uintptr_t(g),uintptr_t(record));
        VERIFY(wrapped->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,0,0,4,0,2)==S_OK);
        scopes_.End(scope,false);
        VERIFY(pass.binding.sight==sight&&wrapped->frameComposited!=withHud);
        VERIFY(!pass.witness(d,overlay,sample,sight).submitted);
        if(withHud){
            // A later draw supports the better-ranked central aperture, but
            // the full-resolution depth contains a one-pixel breach there.
            D3DRECT breach{173,127,177,128};
            VERIFY(d->Clear(1,&breach,D3DCLEAR_ZBUFFER,0,1,0)==S_OK);
            auto decoy=overlay;decoy.base=4;
            VERIFY(pass.witness(d,decoy,sample,sight).submitted&&pass.hintCount==2);
        }
        VERIFY(bf2oe_model::still_displayed(pass.displayed,sample));
        auto mismatched=pass.displayed;++mismatched.lod;
        VERIFY(!bf2oe_model::still_displayed(mismatched,sample));
        mismatched=pass.displayed;++mismatched.revision;
        VERIFY(!bf2oe_model::still_displayed(mismatched,sample));
        auto other=sample;other.level++;
        VERIFY(!pass.support(other,sight)&&!pass.support(sample,sight+1));
        bf2oe_hud_reticle::insideReticleFlush=3620;
        VERIFY(d->SetRenderState(D3DRS_COLORWRITEENABLE,0)==S_OK);
        VERIFY(wrapped->DrawPrimitive(D3DPT_TRIANGLELIST,0,1)==S_OK);
        VERIFY(d->SetRenderState(D3DRS_COLORWRITEENABLE,15)==S_OK);
        bf2oe_hud_reticle::insideReticleFlush=0;
        VERIFY(wrapped->frameComposited&&!strcmp(wrapped->performance.frame().sceneReceipt.mask,withHud?"hud_supported_aperture":"alpha_supported_aperture"));
        if(withHud){
            bf2oe_manual_capture::SelectedMask evidence;size_t bytes=0;
            evidence.capture(d,pass.geometry.checked.tex.p,pass.geometry.bounds.tex.p,true,320,240,80,11,bytes);
            evidence.expand();
            bf2oe_capture_image::Writer png;
            auto saved=png.write(shift<0?L"selected-left.png":L"selected-right.png",320,240,evidence.image.argb,bf2oe_capture_image::Format::ExactPng);
            VERIFY(SUCCEEDED(saved.hr));
            VERIFY(evidence.visible==625&&evidence.image.argb[120*320+cx]==0xffffffff&&
                   evidence.image.argb[120*320+160]==0xff000000&&evidence.ordinal==11);
            VERIFY(wrapped->performance.frame().sceneReceipt.supportDraws==2);
            fprintf(output,"surface stage-test secondary=%d mask=%llu\n",cx,evidence.visible);
        }
        VERIFY(wrapped->EndScene()==S_OK&&!pass.support(sample,sight));
        VERIFY(d->GetRenderTargetData(back.p,readSurface.p)==S_OK);
        VERIFY(readSurface.p->LockRect(&data,nullptr,D3DLOCK_READONLY)==S_OK);
        int delta=0;
        for(int y=0;y<240;++y)for(int x=0;x<320;++x){
            DWORD c=((DWORD*)((BYTE*)data.pBits+y*data.Pitch))[x]&255;
            bool mark=y>=117&&y<124&&((x>=164&&x<168)||(x>=cx+3&&x<cx+7));
            if(c!=(mark?238:24)){VERIFY(abs(x-cx)<=12&&abs(y-120)<=12);++delta;}
        }
        VERIFY(readSurface.p->UnlockRect()==S_OK);
        fprintf(output,"surface supported offset=%d changed=%d\n",shift,delta);
        VERIFY(delta>0);
    }
    // A manually tagged, uncatalogued pane at sampler 3. No automatic model,
    // depth hole or prior Force result is available to authorize these draws.
    reticleScopeInstalled=true;
    BYTE mat[64]{},texture[128]{};
    BYTE* entry=texture;
    const char label[]="Objects/Optic_Mixed_bF2OeLeNs_Main.dds";
    put(definition,0xa8,10u);put(g,12,mat);put(mat,0,image+0x220c94);
    put(mat,0x28,&entry);put(mat,0x2c,&entry+1);put(mat,0x30,&entry+1);
    put(texture,0,image+0x1dc468);put(texture,0x5c,label);
    put(texture,0x6c,unsigned(sizeof(label)-1));put(texture,0x70,63u);
    coverage::Ref<IDirect3DTexture9> tex;
    coverage::Ref<IDirect3DSurface9> ts;
    coverage::Ref<IDirect3DPixelShader9> ps;
    VERIFY(d->CreatePixelShader(reinterpret_cast<const DWORD*>(TestMarkerPS),ps.out())==S_OK);
    VERIFY(d->CreateTexture(4,4,1,D3DUSAGE_RENDERTARGET,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,tex.out(),nullptr)==S_OK);
    VERIFY(tex.p->GetSurfaceLevel(0,ts.out())==S_OK&&d->ColorFill(ts.p,nullptr,0)==S_OK);
    coverage::Ref<IDirect3DTexture9> otherTex;
    coverage::Ref<IDirect3DSurface9> otherSurface;
    VERIFY(d->CreateTexture(4,4,1,D3DUSAGE_RENDERTARGET,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,otherTex.out(),nullptr)==S_OK);
    VERIFY(otherTex.p->GetSurfaceLevel(0,otherSurface.out())==S_OK&&d->ColorFill(otherSurface.p,nullptr,0)==S_OK);
    if(FILE* f=fopen("captured-marker.bin","rb")){
        std::vector<DWORD> actual(16384);
        size_t n=fread(actual.data(),4,actual.size(),f);fclose(f);VERIFY(n&&n<actual.size());
        auto resolved=bf2oe_shader_sampler::resolve(actual.data(),n);
        VERIFY(resolved.reason==bf2oe_shader_sampler::Reason::Resolved&&resolved.slot==3);
        put(texture,8,tex.p);
        coverage::Ref<IDirect3DPixelShader9> original;
        VERIFY(d->CreatePixelShader(actual.data(),original.out())==S_OK);
        VERIFY(d->SetPixelShader(original.p)==S_OK&&d->SetTexture(3,tex.p)==S_OK);
        scopes_.Begin(scope,GetCurrentThreadId(),42,tuple,material,uintptr_t(g),uintptr_t(record));
        VERIFY(Current(token)&&Consume(token,tuple,DrawRole::Original,material));
        auto readMarker=wrapped->read_texture_marker(&token);
        VERIFY(readMarker.status==bf2oe_texture_marker::Status::Marked&&readMarker.bindingSampler==3);
        scopes_.End(scope,false);
    }
    put(texture,8,tex.p);
    VERIFY(d->CreateVertexBuffer(7*sizeof(V),D3DUSAGE_WRITEONLY,fvf,D3DPOOL_DEFAULT,vb.out(),nullptr)==S_OK);
    VERIFY(vb.p->Lock(0,0,(void**)&vs,0)==S_OK);
    for(int j=0;j<4;++j)vs[j]={j&1?190.f:130.f,j&2?150.f:90.f,.2f,1,0};
    vs[4]={40,118,.1f,1,0xff00ff00};vs[5]={300,118,.1f,1,0xff00ff00};vs[6]={160,124,.1f,1,0xff00ff00};
    VERIFY(vb.p->Unlock()==S_OK&&d->SetStreamSource(0,vb.p,0,sizeof(V))==S_OK);
    for(int k=0;k<8;++k){
        pairedMode=k>=6;applied=k==7;
        wrapped->mode=k==4?LensMode::Force:LensMode::Normal;
        ++wrapped->frameSerial;wrapped->frameComposited=false;wrapped->selectedMarked=false;
        wrapped->worldHeat.begin_frame();wrapped->worldBoundarySeen=false;
        configuredEffects=bf2oe_lens_effect::AdsReticleClip;
        if(k==1||k==4)configuredEffects|=bf2oe_lens_effect::Thermal;
        if(k==2)configuredEffects|=bf2oe_lens_effect::EnemyHighlight;
        if(k==3||pairedMode)configuredEffects|=bf2oe_lens_effect::Magnification;
        VERIFY(wrapped->BeginScene()==S_OK);
        VERIFY(d->Clear(0,nullptr,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER,0xff204080,1,0)==S_OK);
        D3DRECT stripe{170,125,174,130};
        VERIFY(d->Clear(1,&stripe,D3DCLEAR_TARGET,0xffeeeeee,1,0)==S_OK);
        if(k==2){
            VERIFY(wrapped->worldHeat.before_world_clear(d).ready);
            D3DVIEWPORT9 vp{};VERIFY(d->GetViewport(&vp)==S_OK);
            const char* why=nullptr;
            auto* heat=wrapped->worldHeat.texture(back.p,vp,why);VERIFY(heat);
            coverage::Ref<IDirect3DSurface9> hot;VERIFY(heat->GetSurfaceLevel(0,hot.out())==S_OK);
            VERIFY(d->ColorFill(hot.p,nullptr,bf2oe_world_heat::ColdColor&0xff00ffffu)==S_OK);
            wrapped->worldBoundarySeen=true;wrapped->worldEnemyTeam=1;wrapped->worldEnemyDrawn=true;
            wrapped->worldMaskEffect=bf2oe_lens_effect::EnemyHighlight;
        }
        VERIFY(d->SetPixelShader(ps.p)==S_OK&&d->SetTexture(3,k==5?otherTex.p:tex.p)==S_OK);
        scopes_.Begin(scope,GetCurrentThreadId(),42,tuple,material,uintptr_t(g),uintptr_t(record));
        VERIFY(wrapped->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,0,0,4,0,2)==S_OK);
        scopes_.End(scope,false);
        fprintf(output,"surface shared k=%d marked=%d clip=%d drawn=%d reason=%s\n",k,wrapped->selectedMarked,
            wrapped->reticleClip.frame==wrapped->frameSerial,wrapped->frameComposited,wrapped->performance.frame().diagnostic.markerReason);
        VERIFY(wrapped->selectedMarked==(k!=5));
        VERIFY((wrapped->reticleClip.frame==wrapped->frameSerial)==(k!=5));
        VERIFY(wrapped->frameComposited==((k>0&&k<5)||k==7));
        VERIFY(d->SetPixelShader(nullptr)==S_OK&&d->SetTexture(3,nullptr)==S_OK);
        bf2oe_hud_reticle::insideReticleFlush=3620;
        VERIFY(wrapped->DrawPrimitive(D3DPT_TRIANGLELIST,4,1)==S_OK);
        bf2oe_hud_reticle::insideReticleFlush=0;
        VERIFY(wrapped->EndScene()==S_OK);
        VERIFY(d->GetRenderTargetData(back.p,readSurface.p)==S_OK);
        VERIFY(readSurface.p->LockRect(&data,nullptr,D3DLOCK_READONLY)==S_OK);
        auto pixel=[&](int x,int y){return ((DWORD*)((BYTE*)data.pBits+y*data.Pitch))[x]&0xffffff;};
        VERIFY(pixel(160,120)==0x00ff00);
        VERIFY(pixel(100,119)==(k==5?0x00ff00:0x204080));
        VERIFY(pixel(100,130)==0x204080);
        if(k==1||k==2||k==4)VERIFY(pixel(160,130)!=0x204080);
        if(k==0||k==5)VERIFY(pixel(160,130)==0x204080);
        if(k==3||k==7)VERIFY(pixel(171,127)!=0xeeeeee);
        if(k==6)VERIFY(pixel(171,127)==0xeeeeee);
        VERIFY(readSurface.p->UnlockRect()==S_OK);
    }
    // Glassless fallback: the first HUD primitive can identify the aperture
    // for either clipping or thermal separately.
    pairedMode=applied=false;
    constexpr auto clipFlag=bf2oe_lens_effect::AdsReticleClip;
    constexpr auto thermalFlag=bf2oe_lens_effect::Thermal;
    for(unsigned effects:{clipFlag,clipFlag|thermalFlag,thermalFlag}){
        const bool thermal=(effects&thermalFlag)!=0,clipping=(effects&clipFlag)!=0;
        ++wrapped->frameSerial;wrapped->frameComposited=false;
        wrapped->clear_probe();wrapped->worldHeat.begin_frame();
        configuredEffects=effects;
        VERIFY(wrapped->BeginScene()==S_OK);
        VERIFY(wrapped->Clear(0,nullptr,D3DCLEAR_ZBUFFER,0,1,0)==S_OK);
        VERIFY(d->Clear(0,nullptr,D3DCLEAR_TARGET,0xff204080,1,0)==S_OK);
        VERIFY(d->Clear(4,border,D3DCLEAR_ZBUFFER,0,.3f,0)==S_OK);
        bf2oe_hud_reticle::insideReticleFlush=3620;
        VERIFY(wrapped->DrawPrimitive(D3DPT_TRIANGLELIST,4,1)==S_OK);
        bf2oe_hud_reticle::insideReticleFlush=0;
        VERIFY(wrapped->frameComposited==thermal&&
               (wrapped->reticleClip.frame==wrapped->frameSerial)==clipping);
        VERIFY(wrapped->EndScene()==S_OK);
        VERIFY(d->GetRenderTargetData(back.p,readSurface.p)==S_OK);
        VERIFY(readSurface.p->LockRect(&data,nullptr,D3DLOCK_READONLY)==S_OK);
        auto pixel=[&](int x,int y){return ((DWORD*)((BYTE*)data.pBits+y*data.Pitch))[x]&0xffffff;};
        VERIFY(pixel(160,120)==0x00ff00&&pixel(100,119)==(clipping?0x204080:0x00ff00));
        VERIFY((pixel(160,130)!=0x204080)==thermal);
        VERIFY(readSurface.p->UnlockRect()==S_OK);
        fprintf(output,"surface shared HUD-only thermal=%d clipping=%d PASS\n",thermal,clipping);
    }
    reticleScopeInstalled=false;
    configuredEffects&=~bf2oe_lens_effect::AdsReticleClip;
    VERIFY(bf2oe_sight::BeginMesh(key)!=revision&&!lookup());
    return 0;
}
}
extern "C" int model_binding(IDirect3D9* api,IDirect3DDevice9* d,const bf2oe_model::Anchor& glass,const bf2oe_model::Anchor& tube,const bf2oe_model::Anchor& ring,FILE* output){
    if(!bf2oe_sight::Start())return -1;
    api->AddRef();d->AddRef();
    auto factory=new Factory(api);auto wrapped=new Device(d,factory);factory->Release();
    const auto line=binding_test::check(wrapped,glass,tube,ring,output);
    effectControlCallback.store(nullptr);
    bf2oe_sight_pose::capture.store(nullptr);bf2oe_sight_pose::imageBase=nullptr;
    adsActiveCallback.store(nullptr);fovReadCallback.store(nullptr);r6bridge::ConfigureForOwnedAdapter({},nullptr);
    wrapped->Release();bf2oe_sight::Stop();
    return line;
}
