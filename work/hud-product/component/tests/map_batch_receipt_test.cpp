#include "admission_fixture.hpp"
#include "../src/apply/apply_manager.hpp"
#include <cassert>
#include <cstdint>
#include <cstring>
#include <memory>
#include <unordered_map>
#include <cstdio>
#include <limits>
#include <fstream>
#include <iterator>
struct Memory {
    std::unordered_map<uint32_t,uint32_t> words;
    bool operator()(uint32_t address,uint32_t& value) {
        auto it=words.find(address);if(it==words.end())return false;value=it->second;return true;
    }
    void vertex(uint32_t address,float x,float y,float z) {
        float values[3]={x,y,z};
        for(unsigned j=0;j<3;++j){uint32_t bits=0;std::memcpy(&bits,&values[j],4);words[address+4*j]=bits;}
    }
};
static hudbatchmath::Source map_source() {
    hudbatchmath::Source s;s.renderer=4;s.camera=3;s.epoch=1;s.mode=1;
    s.domainSites=hudbatchmath::NativeDomainMask;s.width=800;s.height=600;
    s.nearPlane=.01f;s.farDistance=1;s.world=hudmath::identity();s.world[1][1]=-1;
    s.view=hudmath::identity();s.projection[0][0]=2.f/800;s.projection[1][1]=2.f/600;
    s.projection[2][2]=1;s.projection[3][2]=-.01f;s.projection[3][3]=1;return s;
}
static void run_case(bool full,bool wrong_scope,bool wrong_identity,bool mutate_upload,bool mixedNonMap=false,uint32_t uniformScope=12) {
    using namespace hud_batch;
    auto core=std::make_unique<Core>();
    auto receipt=std::make_unique<hudgui::FastBatchReceipt>();
    Memory memory;const uint32_t quad=0x10000,thread=7;uint32_t count=0;
    const auto source=map_source();hudbatchmath::Emission emission;
    for(uint32_t n=0;n<247;++n){
        Production p{};p.quad=quad;p.thread=thread;p.delta=3;p.count=count+3;
        p.packet=quad+0x64+count*Stride;p.valid=true;p.guiScope=true;
        p.producer.manager=1;p.producer.controller=2;p.producer.cameraToken=3;
        p.producer.renderer=4;p.producer.device=5;p.producer.scopeSerial=6;
        p.producer.canvasWidthBits=0x44480000;p.producer.canvasHeightBits=0x44160000;
        const uint32_t scope=n==30&&mixedNonMap?0u:((wrong_scope&&n==30)?(uniformScope==12?4u:12u):uniformScope);
        const uint32_t identity=(wrong_identity&&n==30)?0x90001u:0x90000u;
        for(unsigned i=0;i<3;++i){
            const uint32_t index=count+i;float x,y;
            if(full){x=(index%2)?400.f:-400.f;y=(index%3)?300.f:-300.f;}
            else{x=197.f+float(index%198);y=-300.f+float((index*37)%198);}
            memory.vertex(p.packet+i*Stride,x,y,.5f);
        }
        const Reason produced=core->production(p);
        assert(produced==MixedProducer||produced==Ok);
        emission.observe(core->batch.generation,count,p.count,&source);
        // Even an enclosing weapon-role declaration cannot repurpose typed Map
        // packets as reticle geometry or change their existing canvas policy.
        assert(receipt->observe(core->batch.generation,p,scope,identity,memory,true));
        count+=3;
    }
    Upload u{};u.quad=quad;u.thread=thread;u.count=count;u.flushFrame=0x50000;
    u.wrapper=0x60000;u.nativeVB=0x70000;u.start=12;u.stride=Stride;u.lockCount=1;
    u.lockResult=1;u.valid=true;
    if(mutate_upload)memory.vertex(quad+0x64+30*Stride,123.f,456.f,.5f);
    receipt->verifyUpload(*core,u,memory);
    const bool verified=receipt->mapUploaded;
    assert(!receipt->weaponGuiBatchMatches(core->batch.generation,quad,count));
    if(mutate_upload){assert(!verified);assert(core->batch.poisoned);return;}
    if(wrong_scope||wrong_identity||mixedNonMap||(uniformScope!=4&&uniformScope!=12)){
        assert(!verified);
        assert(!receipt->mapBatchMatches(core->batch.generation,quad,count));
        return;
    }
    assert(verified&&emission.valid&&emission.covered==count);
    assert(receipt->mapVertices==741&&receipt->slow==247&&receipt->fast==0);
    assert(receipt->mapBounds.valid&&receipt->mapBoundsComplete);
    assert(receipt->mapBoundsCoverViewport()==full);
    assert(receipt->mapBatchMatches(core->batch.generation,quad,count));
    assert(core->upload(u)==Ok);
    Draw draw{};draw.quad=quad;draw.thread=thread;draw.count=count;draw.primitiveCount=count/3;
    draw.type=4;draw.start=u.start;draw.flushFrame=u.flushFrame;draw.wrapper=u.wrapper;
    draw.nativeVB=u.nativeVB;draw.owner=core->batch.producer;draw.ordinary=draw.valid=true;
    draw.declarationFloat3=draw.ordinaryFrequency=draw.shaderStructural=true;draw.streamChecked=true;
    draw.streamVB=u.nativeVB;draw.streamStride=Stride;
    hudbatchmath::DrawEvidence evidence;evidence.viewportObserved=true;evidence.target=9;
    evidence.width=evidence.targetWidth=1920;evidence.height=evidence.targetHeight=1080;
    const auto policy=hudapply::CanvasPolicy::mapBatch(*core,draw,emission,&source,evidence,*receipt,true);
    assert(policy&&policy.kind==(full?hudapply::Kind::FullCanvas:hudapply::Kind::GeneralGuiQuad));
    assert(policy.plan.valid&&policy.plan.mapping==(full?hudlayoutplan::Mapping::Stretch:hudlayoutplan::Mapping::Centered));
    const float expectedX=full?2.f/800.f:2.f*1080.f/(600.f*1920.f);
    assert(hudmath::close(policy.rows[0][0],expectedX));
    assert(policy.rows[0][3]==0);
    // A typed full Map preserves its native source rows, including authored
    // World scale. A mini still needs the established aspect-preserving domain.
    auto scaled=source;scaled.world[0][0]=2;auto scaledEmission=emission;scaledEmission.source=scaled;
    const auto scaledPolicy=hudapply::CanvasPolicy::mapBatch(*core,draw,scaledEmission,&scaled,evidence,*receipt,true);
    if(full){assert(scaledPolicy&&scaledPolicy.plan.mapping==hudlayoutplan::Mapping::Stretch);
        assert(scaledPolicy.rows==hudmath::sourceRows(scaled.world,scaled.view,scaled.projection));}
    else assert(!scaledPolicy&&scaledPolicy.reason==hudapply::AdmissionReason::Math);
    auto admitted=resolveAdmission(*core,draw,emission,&source,evidence,hudcanvas::Plane{},false,true,*receipt,reinterpret_cast<IDirect3DDevice9*>(uintptr_t(5)));
    assert(admitted.valid()&&admitted.kind()==policy.kind&&!core->ticket.valid);
}
static unsigned geometryCases=0;
static unsigned singleTriangleCases=0;
static void single_triangle_submit() {
    const std::string file=__FILE__;
    std::ifstream input(file.substr(0,file.find_last_of("/\\"))+"/fixtures/position_compat/bf2-vsFFPMasked-vs_3_0.bin",std::ios::binary);
    assert(input);const std::vector<char> bytes((std::istreambuf_iterator<char>(input)),{});
    assert(!bytes.empty()&&bytes.size()%4==0);std::vector<DWORD> words(bytes.size()/4);
    std::memcpy(words.data(),bytes.data(),bytes.size());
    for(unsigned fault=0;fault<9;++fault){
        auto* shader=new IDirect3DVertexShader9(words);auto* device=new IDirect3DDevice9(shader);
        auto core=std::make_unique<hud_batch::Core>();auto receipt=std::make_unique<hudgui::FastBatchReceipt>();
        Memory memory;auto source=map_source();hudbatchmath::Emission emission;
        hud_batch::Production p{};p.quad=0x10000;p.thread=7;p.count=p.delta=3;p.packet=p.quad+0x64;p.valid=p.guiScope=true;
        p.producer.manager=1;p.producer.controller=2;p.producer.cameraToken=3;p.producer.renderer=4;
        p.producer.device=uint32_t(uintptr_t(device));p.producer.scopeSerial=6;p.producer.mode=1;
        p.producer.canvasWidthBits=0x44480000;p.producer.canvasHeightBits=0x44160000;
        // Input geometry already includes the one upstream Map-layout shift.
        const bool nonMini=fault>=7;const float upstream=nonMini?0.f:-400.f/3.f;
        const float x=fault==4?std::numeric_limits<float>::quiet_NaN():-395.f+upstream;
        memory.vertex(p.packet,x,130,.5f);memory.vertex(p.packet+44,-235+upstream,130,.5f);memory.vertex(p.packet+88,-235+upstream,290,.5f);
        assert(core->production(p)==hud_batch::MixedProducer);emission.observe(core->batch.generation,0,3,&source);
        assert(receipt->observe(core->batch.generation,p,fault==2?8:nonMini?4:12,fault==3?0:0x90000,memory));
        hud_batch::Upload u{};u.quad=p.quad;u.thread=7;u.count=3;u.flushFrame=0x50000;u.wrapper=0x60000;
        u.nativeVB=uint32_t(uintptr_t(device->vb));u.start=12;u.stride=44;u.lockCount=1;u.lockResult=1;u.valid=true;
        if(fault==5)memory.vertex(p.packet+44,-234+upstream,130,.5f);
        receipt->verifyUpload(*core,u,memory);
        const bool uploaded=receipt->mapUploaded;
        assert(uploaded==(fault!=2&&fault!=3&&fault!=5));
        assert(core->upload(u)==(fault==5?hud_batch::UploadUnproven:hud_batch::Ok));
        hud_batch::Draw draw{};draw.quad=p.quad;draw.thread=7;draw.count=3;draw.primitiveCount=1;draw.type=4;
        draw.start=u.start;draw.flushFrame=u.flushFrame;draw.wrapper=u.wrapper;draw.nativeVB=u.nativeVB;draw.owner=p.producer;
        draw.ordinary=draw.valid=draw.declarationFloat3=draw.ordinaryFrequency=draw.shaderStructural=draw.streamChecked=true;
        draw.streamVB=u.nativeVB;draw.streamStride=44;
        hudbatchmath::DrawEvidence evidence;evidence.viewportObserved=true;evidence.target=9;
        evidence.width=evidence.targetWidth=1600;evidence.height=evidence.targetHeight=900;
        if(fault==6)source.domainSites=0;
        auto admission=resolveAdmission(*core,draw,emission,&source,evidence,hudcanvas::Plane{},false,true,*receipt,device);
        const bool accepted=fault<2||nonMini;assert(admission.valid()==accepted&&!core->ticket.valid);
        device->failDraw=fault==1||fault==8;hudapply::Manager manager(true);const auto initial=device->constants;
        const auto outcome=manager.draw(7,device,D3DPT_TRIANGLELIST,12,1,admission);
        if(outcome.disposition==hudapply::Disposition::NativeFallback){assert(!outcome.submitted);device->DrawPrimitive(D3DPT_TRIANGLELIST,12,1);}
        assert(device->draws==1&&device->lastStart==12&&device->lastCount==1);
        assert(outcome.submitted==accepted&&outcome.applied==accepted&&device->shader==shader&&device->constants==initial);
        if(accepted){assert(outcome.disposition==hudapply::Disposition::Submitted&&SUCCEEDED(outcome.restore));
            assert(FAILED(outcome.draw)==(fault==1||fault==8));
            const auto rewritten=hudapply::rewritePosition(words,hudp0::Caps{});
            assert(!rewritten.words.empty()&&device->lastDrawConstants[rewritten.constantBase*4+3]==0);
            const float ndc=device->lastDrawConstants[rewritten.constantBase*4]*x;
            assert(std::fabs((ndc+1)*800-(nonMini?207.5f:7.5f))<.001f);}
        else assert(device->creates==0);
        assert(manager.requestStop()==hudapply::StopStatus::Busy);
        assert(manager.serviceStop(7)==hudapply::StopStatus::Drained&&manager.cacheLive()==0);
        device->Release();shader->Release();++singleTriangleCases;
    }
    assert(FakeRefs::live==0);
}
struct DrawSession {
    hud_batch::Core* core=nullptr;
    hudgui::FastBatchReceipt* receipt=nullptr;
};
static void geometry_case(float minX,float minY,float maxX,float maxY,
                          unsigned width,unsigned height,int upstreamSide,
                          unsigned vertices=6,bool reflected=false,bool invalidBounds=false,bool fastAppend=false,
                          const DrawSession* session=nullptr,uint32_t mapScope=12) {
    using namespace hud_batch;
    auto ownedCore=std::make_unique<Core>();auto ownedReceipt=std::make_unique<hudgui::FastBatchReceipt>();
    auto* core=session&&session->core?session->core:ownedCore.get();
    auto* receipt=session&&session->receipt?session->receipt:ownedReceipt.get();
    Bf2oeHudLayout::Canvas canvas;assert(Bf2oeHudLayout::ViewportCanvas(width,height,0,0,canvas));
    // This input models the translation already applied by the upstream layout
    // owner. The receipt never receives or infers an anchor side.
    const float upstream=float(upstreamSide*(canvas.edgeDelta>0?canvas.edgeDelta:0));
    Memory memory;auto source=map_source();if(reflected)source.world[0][0]=-1;
    hudbatchmath::Emission emission;const uint32_t quad=0x10000,thread=7;uint32_t count=0;
    const unsigned corners[6][2]={{0,0},{1,0},{1,1},{0,0},{1,1},{0,1}};
    while(count<vertices){Production p{};p.quad=quad;p.thread=thread;p.delta=fastAppend?6:3;p.count=count+p.delta;
        p.packet=quad+0x64+count*Stride;p.valid=p.guiScope=true;
        p.producer.manager=1;p.producer.controller=2;p.producer.cameraToken=3;p.producer.renderer=4;
        p.producer.device=5;p.producer.scopeSerial=6;p.producer.mode=1;
        p.producer.canvasWidthBits=0x44480000;p.producer.canvasHeightBits=0x44160000;
        for(unsigned i=0;i<p.delta;++i){const auto& corner=corners[(count+i)%6];
            float x=(corner[0]?maxX:minX)+upstream;const float y=corner[1]?maxY:minY;
            if(invalidBounds&&count+i==0)x=std::numeric_limits<float>::quiet_NaN();
            memory.vertex(p.packet+i*Stride,x,y,.5f);}
        assert(core->production(p)==MixedProducer);emission.observe(core->batch.generation,count,p.count,&source);
        assert(receipt->observe(core->batch.generation,p,mapScope,0x90000,memory));count+=p.delta;
    }
    Upload u{};u.quad=quad;u.thread=thread;u.count=count;u.flushFrame=0x50000;
    u.wrapper=0x60000;u.nativeVB=0x70000;u.start=12;u.stride=Stride;u.lockCount=1;u.lockResult=1;u.valid=true;
    receipt->verifyUpload(*core,u,memory);assert(receipt->mapUploaded);assert(core->upload(u)==Ok);
    Draw draw{};draw.quad=quad;draw.thread=thread;draw.count=count;draw.primitiveCount=count/3;
    draw.type=4;draw.start=u.start;draw.flushFrame=u.flushFrame;draw.wrapper=u.wrapper;draw.nativeVB=u.nativeVB;
    draw.owner=core->batch.producer;draw.ordinary=draw.valid=draw.declarationFloat3=draw.ordinaryFrequency=draw.shaderStructural=draw.streamChecked=true;
    draw.streamVB=u.nativeVB;draw.streamStride=Stride;
    hudbatchmath::DrawEvidence evidence;evidence.viewportObserved=true;evidence.target=9;
    evidence.width=evidence.targetWidth=width;evidence.height=evidence.targetHeight=height;
    const auto policy=hudapply::CanvasPolicy::mapBatch(*core,draw,emission,&source,evidence,*receipt,true);
    const bool full=receipt->mapBoundsCoverViewport();
    if(invalidBounds){assert(!policy&&policy.batchReason==hudapply::BatchGeometryReason::MapScope);}
    else {
        assert(policy&&policy.kind==(full?hudapply::Kind::FullCanvas:hudapply::Kind::GeneralGuiQuad));
        const float orientation=reflected?-1.f:1.f;
        const float expectedScale=orientation*float(full?2.0/800:Bf2oeHudLayout::CenteredNdcScaleX(canvas));
        assert(hudmath::close(policy.rows[0][0],expectedScale)&&policy.rows[0][3]==0);
        if(!full){
            const double ndc=double(policy.rows[0][0])*(double(minX)+upstream)+policy.rows[0][3];
            const double expectedPixel=double(width)*.5+orientation*(double(minX)+upstream)*canvas.pixelScale;
            assert(std::fabs((ndc+1)*width*.5-expectedPixel)<.001);
        }
        assert(policy.rows[1][1]==-2.f/600&&policy.rows[1][3]==0);
        // Policy observation is repeatable, never accumulates a second offset.
        const auto again=hudapply::CanvasPolicy::mapBatch(*core,draw,emission,&source,evidence,*receipt,true);
        assert(again&&again.rows==policy.rows&&core->ticket.valid);
    }
    auto admitted=resolveAdmission(*core,draw,emission,&source,evidence,hudcanvas::Plane{},false,true,*receipt,reinterpret_cast<IDirect3DDevice9*>(uintptr_t(5)));
    assert(admitted.valid()==!invalidBounds&&!core->ticket.valid);++geometryCases;
}
int main() {
    run_case(false,false,false,false);run_case(true,false,false,false);
    run_case(false,true,false,false);run_case(false,false,true,false);
    run_case(false,false,false,true);run_case(false,false,false,false,true);
    run_case(false,false,false,false,false,4);run_case(true,false,false,false,false,4);
    run_case(false,true,false,false,false,4); // reverse mode change must also reject
    run_case(false,false,false,false,false,8); // no unrelated typed-scope expansion
    // Left/right Map backgrounds and tiny icon draws arrive already translated
    // by the common Map rectangle. Canvas correction never translates again.
    for(unsigned vertices:{3u,6u,30u})for(const auto& viewport:{std::pair<unsigned,unsigned>{800,600},{1600,900},{2520,1080}}){
        geometry_case(-414,130,-254,290,viewport.first,viewport.second,-1,vertices);
        geometry_case(-320,208,-308,220,viewport.first,viewport.second,-1,vertices);
        geometry_case(197,-300,394,-103,viewport.first,viewport.second,1,vertices);
        geometry_case(290,-220,302,-208,viewport.first,viewport.second,1,vertices);
    }
    geometry_case(-395,-285,-195,-85,900,900,-1); // narrower viewport: no extra edge motion
    for(const auto& viewport:{std::pair<unsigned,unsigned>{800,600},{1600,900},{2520,1080}})
        geometry_case(-400,-300,400,300,viewport.first,viewport.second,0); // large/full map has no mini shift
    geometry_case(-450,-350,450,350,2520,1080,0); // overscan/fullscreen preservation
    geometry_case(-395,-285,-195,-85,1600,900,-1,6,true); // original camera orientation preserved
    geometry_case(-395,130,-235,290,1600,900,-1,3,false,true); // nonfinite single triangle rejects
    geometry_case(-395,-285,-195,-85,1600,900,-1,6,false,false,true); // real fast +6 append
    geometry_case(195,-285,395,-85,2520,1080,1,12,false,false,true);
    // Maxi/commander rectangles get canvas normalization without an edge shift.
    for(const auto& viewport:{std::pair<unsigned,unsigned>{800,600},{1600,900},{2520,1080}}){
        geometry_case(-122,-271,390,241,viewport.first,viewport.second,0,6,false,false,false,nullptr,4);
        geometry_case(-161,-281,400,280,viewport.first,viewport.second,0,30,false,false,false,nullptr,4);
    }
    geometry_case(-400,-300,400,300,1600,900,0,6,false,false,false,nullptr,4);
    geometry_case(-450,-350,450,350,2520,1080,0,6,false,false,false,nullptr,4);
    // Several material flushes share the same upstream owner translation.
    // Receipt/Core reuse cannot introduce a second layout decision.
    auto sharedCore=std::make_unique<hud_batch::Core>();
    auto sharedReceipt=std::make_unique<hudgui::FastBatchReceipt>();
    DrawSession session{sharedCore.get(),sharedReceipt.get()};
    const float footprints[][4]={{-414,130,-254,290},{-320,208,-308,220},{-3,-3,3,3},{-700,140,-500,160}};
    for(const auto& bounds:footprints)
        geometry_case(bounds[0],bounds[1],bounds[2],bounds[3],1600,900,-1,3,false,false,false,&session);
    assert(sharedCore->stats.generations==4);
    single_triangle_submit();
    std::printf("Map batch policy: 10 receipt cases + %u upstream-layout/canvas cases + %u single-triangle submission cases; uniform mini/nonmini, no draw-layout state, fullscreen preserve PASS\n",geometryCases,singleTriangleCases);
}
