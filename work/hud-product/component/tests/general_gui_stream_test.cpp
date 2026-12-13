#include "../src/apply/gui_batch_receipt.hpp"
#include "admission_fixture.hpp"
#include "../src/apply/apply_manager.hpp"
#include <cassert>
#include <cstdio>
#include <limits>
#include <map>
#include <memory>
#include <fstream>
#include <iterator>

struct Memory {
    std::map<uint32_t,uint32_t> words;unsigned reads=0;
    bool operator()(uint32_t address,uint32_t& value){
        ++reads;auto it=words.find(address);if(it==words.end())return false;value=it->second;return true;
    }
    void vertex(uint32_t address,const hudcanvas::Vertex& v){
        const float values[]={v.x,v.y,v.z};
        for(unsigned j=0;j<3;++j){uint32_t bits;std::memcpy(&bits,&values[j],4);words[address+4*j]=bits;}
    }
};
struct Fixture {
    std::unique_ptr<hud_batch::Core> core{new hud_batch::Core};
    std::unique_ptr<hudgui::FastBatchReceipt> receipt{new hudgui::FastBatchReceipt};
    Memory memory;uint32_t count=0;hud_batch::Identity owner{};
    static constexpr uint32_t quad=0x10000,thread=7;
    Fixture(){owner.manager=1;owner.controller=2;owner.cameraToken=3;owner.renderer=4;
        owner.device=5;owner.scopeSerial=6;owner.mode=1;
        owner.canvasWidthBits=0x44480000;owner.canvasHeightBits=0x44160000;}
    void append(unsigned delta,uint32_t map=0,bool weapon=false,const hudcanvas::Plane* packet=nullptr,bool gui=true){
        hud_batch::Production p{};p.quad=quad;p.thread=thread;p.delta=delta;p.count=count+delta;
        p.packet=quad+0x64+count*44;p.valid=true;p.guiScope=gui;p.producer=owner;
        for(unsigned i=0;i<delta;++i){
            const hudcanvas::Vertex v=packet?(*packet)[i]:hudcanvas::Vertex{
                11.f+float(count+i)*7,23.f+float((count+i)%4)*9,.1f+float(count+i)*.01f};
            memory.vertex(p.packet+44*i,v);
        }
        assert(core->production(p)==hud_batch::MixedProducer);
        const unsigned before=memory.reads;
        assert(receipt->observe(core->batch.generation,p,map,map?0x90000:0,memory,weapon));
        assert(memory.reads-before==delta*3); // one read, one shared XYZ receipt
        count+=delta;
    }
    hud_batch::Upload upload()const{
        hud_batch::Upload u{};u.quad=quad;u.thread=thread;u.count=count;u.flushFrame=0x50000;
        u.wrapper=0x60000;u.nativeVB=0x70000;u.start=12;u.stride=44;u.lockCount=1;
        u.lockResult=1;u.valid=true;return u;
    }
    hud_batch::Draw draw(const hud_batch::Upload& u)const{
        hud_batch::Draw d{};d.quad=quad;d.thread=thread;d.count=count;d.type=4;d.primitiveCount=count/3;
        d.flushFrame=u.flushFrame;d.wrapper=u.wrapper;d.nativeVB=u.nativeVB;d.start=u.start;d.owner=owner;
        d.valid=d.ordinary=d.streamChecked=d.declarationFloat3=d.ordinaryFrequency=true;
        d.streamVB=u.nativeVB;d.streamStride=44;return d;
    }
    bool matches()const{return receipt->generalBatchMatches(core->batch.generation,quad,count);}
};
static unsigned checks=0;
static void mixed_stream(){
    Fixture f;f.append(3);f.append(6);f.append(3);auto u=f.upload();
    const unsigned before=f.memory.reads;
    assert(!f.receipt->verifyUpload(*f.core,u,f.memory));
    assert(f.memory.reads-before==f.count*3);
    assert(f.receipt->generalUploaded&&f.matches()&&!f.receipt->uploaded);
    assert(f.receipt->fast==1&&f.receipt->slow==2&&!f.receipt->fastOnly);
    assert(!f.receipt->matches(f.core->batch.generation,Fixture::quad,12));
    assert(!f.receipt->weaponGuiBatchMatches(f.core->batch.generation,Fixture::quad,12));
    assert(f.receipt->minZ==.1f&&f.receipt->maxZ==.1f+11*.01f);
    assert(!f.receipt->generalBatchMatches(f.core->batch.generation+1,Fixture::quad,12));
    assert(!f.receipt->generalBatchMatches(f.core->batch.generation,Fixture::quad+4,12));
    assert(!f.receipt->generalBatchMatches(f.core->batch.generation,Fixture::quad,9));
    assert(!f.receipt->generalBatchMatches(f.core->batch.generation,Fixture::quad,11));
    auto d=f.draw(u);assert(!f.core->wantsCompleteBatchStream(d)); // no current upload ticket
    assert(f.core->upload(u)==hud_batch::Ok&&f.core->wantsCompleteBatchStream(d));
    ++d.owner.controller;assert(!f.core->wantsCompleteBatchStream(d));
    d=f.draw(u);++d.nativeVB;assert(!f.core->wantsCompleteBatchStream(d));
    d=f.draw(u);f.core->ticket.valid=false;assert(!f.core->wantsCompleteBatchStream(d));
    f.receipt->reset(f.core->batch.generation+1,Fixture::quad);
    assert(f.receipt->generalPositionsValid&&!f.receipt->generalUploaded&&!f.receipt->hasCoverPacket);
    assert(f.receipt->minZ==0&&f.receipt->maxZ==0&&!f.matches());++checks;
}
static void fast_nonrect(){
    Fixture f;const hudcanvas::Plane nonrect{{{10,10,.2f},{31,11,.4f},{35,49,.6f},
        {12,13,.3f},{27,48,.8f},{9,42,.5f}}};
    f.append(6,0,false,&nonrect);auto u=f.upload();
    assert(f.receipt->verifyUpload(*f.core,u,f.memory));
    assert(f.receipt->uploaded&&f.receipt->matches(f.core->batch.generation,Fixture::quad,6));
    assert(f.matches()&&f.receipt->planes[0][4].z==.8f);
    assert(f.receipt->minZ==.2f&&f.receipt->maxZ==.8f);++checks;
}
static void changed_copy(){
    for(bool fast:{false,true})for(unsigned axis=0;axis<3;++axis){
        Fixture f;if(fast)f.append(6);else{f.append(3);f.append(6);f.append(3);}
        auto u=f.upload();f.core->ticket.valid=true;
        ++f.memory.words[Fixture::quad+0x64+4*44+axis*4];
        assert(!f.receipt->verifyUpload(*f.core,u,f.memory));
        assert(f.core->batch.poisoned&&!f.core->ticket.valid&&!f.receipt->generalUploaded&&!f.matches());
        assert(!f.receipt->generalPositionsValid&&(!fast||!f.receipt->valid));
        assert(f.core->upload(u)==hud_batch::UploadUnproven);++checks;
    }
    Fixture unread;unread.append(3);unread.append(6);unread.memory.words.erase(Fixture::quad+0x64+44);
    auto u=unread.upload();assert(!unread.receipt->verifyUpload(*unread.core,u,unread.memory));
    assert(unread.core->batch.poisoned&&!unread.matches());++checks;
}
static void nonfinite(){
    for(bool fast:{false,true})for(unsigned axis=0;axis<3;++axis){
        Fixture f;hudcanvas::Plane p{{{11,12,.2f},{21,32,.4f},{32,41,.6f},{11,12,.2f},{32,41,.6f},{12,42,.8f}}};
        if(axis==0)p[1].x=std::numeric_limits<float>::quiet_NaN();
        if(axis==1)p[1].y=std::numeric_limits<float>::infinity();
        if(axis==2)p[1].z=std::numeric_limits<float>::quiet_NaN();
        f.append(fast?6:3,0,false,&p);auto u=f.upload();
        assert(f.receipt->verifyUpload(*f.core,u,f.memory)==fast);
        assert(!f.receipt->generalPositionsValid&&!f.receipt->generalUploaded&&!f.matches());
        assert(f.receipt->uploaded==fast); // original fast receipt still means exact fast XYZ
        ++checks;
    }
}
static void cover_packets(){
    const hudcanvas::Plane cover{{{-400,-300,.5f},{399,-300,.5f},{399,299,.5f},
        {-400,-300,.5f},{399,299,.5f},{-400,299,.5f}}};
    for(unsigned delta:{3u,6u}){Fixture f;f.append(delta,0,false,&cover);auto u=f.upload();
        assert(f.receipt->verifyUpload(*f.core,u,f.memory)==(delta==6));
        assert(f.receipt->hasCoverPacket&&f.receipt->generalUploaded&&!f.matches());++checks;}
    // Two actual slow triangles may have covering UNION bounds, while neither
    // native packet covers the canvas. Do not pair them into a fictional +6.
    Fixture split;const hudcanvas::Plane left{{{-400,-300,.5f},{-1,-300,.5f},{-1,299,.5f}}};
    const hudcanvas::Plane right{{{0,-300,.5f},{399,-300,.5f},{399,299,.5f}}};
    split.append(3,0,false,&left);split.append(3,0,false,&right);auto u=split.upload();
    assert(!split.receipt->verifyUpload(*split.core,u,split.memory));
    assert(!split.receipt->hasCoverPacket&&split.matches()&&!split.receipt->uploaded);++checks;
}
static void typed_and_weapon(){
    Fixture mixed;mixed.append(3);mixed.append(6,12);mixed.append(3);auto u=mixed.upload();
    const unsigned before=mixed.memory.reads;
    assert(!mixed.receipt->verifyUpload(*mixed.core,u,mixed.memory));
    assert(!mixed.receipt->generalUploaded&&!mixed.matches()&&mixed.receipt->mapScopes==12);
    assert(mixed.memory.reads==before); // typed Map does not pay an unusable general recheck
    assert(!mixed.receipt->mapUploaded);++checks;
    Fixture map;map.append(3,12);map.append(6,12);u=map.upload();
    map.receipt->verifyUpload(*map.core,u,map.memory);
    assert(map.receipt->mapUploaded);
    assert(map.receipt->mapBatchMatches(map.core->batch.generation,Fixture::quad,map.count)&&!map.matches());++checks;
    Fixture fastMap;fastMap.append(6,12);u=fastMap.upload();
    const unsigned fastMapBefore=fastMap.memory.reads;
    assert(fastMap.receipt->verifyUpload(*fastMap.core,u,fastMap.memory)&&fastMap.receipt->mapUploaded);
    assert(fastMap.memory.reads-fastMapBefore==fastMap.count*3);++checks;
    Fixture weapon;weapon.append(3,0,true);weapon.append(3,0,true);u=weapon.upload();
    assert(!weapon.receipt->verifyUpload(*weapon.core,u,weapon.memory));
    assert(weapon.receipt->weaponGuiBatchMatches(weapon.core->batch.generation,Fixture::quad,6));
    assert(!weapon.receipt->uploaded&&!weapon.receipt->matches(weapon.core->batch.generation,Fixture::quad,6));++checks;
    Fixture roles;roles.append(3,0,true);roles.append(3);u=roles.upload();
    assert(!roles.receipt->verifyUpload(*roles.core,u,roles.memory)&&roles.matches());
    assert(!roles.receipt->weaponGuiBatchMatches(roles.core->batch.generation,Fixture::quad,6));++checks;
}
static void upload_failures(){
    for(unsigned fault=0;fault<22;++fault){
        Fixture f;f.append(3);if(fault==21)++f.owner.controller;f.append(6);auto u=f.upload();
        switch(fault){
        case 0:u.valid=false;break;case 1:u.lockResult=0;break;case 2:u.zeroSentinel=1;break;
        case 3:++u.quad;break;case 4:--u.count;break;case 5:++u.thread;break;
        case 6:u.flushFrame=0;break;case 7:u.wrapper=0;break;case 8:u.nativeVB=0;break;
        case 9:++u.stride;break;case 10:++u.lockCount;break;case 11:u.start=hud_batch::Capacity-f.count;break;
        case 12:++f.receipt->generation;break;case 13:f.core->batch.present=false;break;
        case 14:f.core->batch.poisoned=true;break;case 15:f.core->batch.allObservedGui=false;break;
        case 16:++f.core->batch.thread;break;case 17:++f.core->boundThread;break;
        case 18:f.core->disabled=true;break;case 19:f.core->stopped=true;break;
        case 20:++f.core->batch.quad;break;default:break;
        }
        assert(!f.receipt->verifyUpload(*f.core,u,f.memory));
        assert(!f.receipt->generalUploaded&&!f.matches());++checks;
    }
    Fixture stale;stale.append(3);stale.append(6);auto u=stale.upload();
    assert(!stale.receipt->verifyUpload(*stale.core,u,stale.memory)&&stale.matches());
    u.lockResult=0;assert(!stale.receipt->verifyUpload(*stale.core,u,stale.memory)&&!stale.matches());++checks;
    Fixture gui;gui.append(3);gui.append(3,0,false,nullptr,false);u=gui.upload();
    assert(!gui.receipt->verifyUpload(*gui.core,u,gui.memory)&&!gui.matches());++checks;
}
using Vec4=std::array<float,4>;
using ShaderOutputs=std::array<Vec4,12>;
// Test-only evaluator for this actual stock program's MOV/MUL/DP4 subset.
// It compares the same prefix before/after; it makes no GPU rounding claim.
static ShaderOutputs execute_stock(const std::vector<hudp0::Word>& words,
    const std::array<Vec4,16>& inputs,const std::array<float,1024>& constants){
    const auto p=hudp0::inspect(words);std::array<Vec4,32> temps{};ShaderOutputs outputs{};
    auto read=[&](hudp0::Word word,unsigned lane){
        const unsigned t=hudp0::type(word),n=hudp0::number(word),c=(word>>(16+lane*2))&3;
        float value=t==0?temps[n][c]:t==1?inputs[n][c]:constants[n*4+c];
        const unsigned modifier=(word>>24)&15;assert(modifier<=1);return modifier?-value:value;
    };
    for(const auto& ins:p.instructions){
        if(ins.opcode==31||ins.opcode==0)continue;
        assert(ins.opcode==1||ins.opcode==5||ins.opcode==9);
        const auto d=words[ins.at+1];Vec4 result{};
        for(unsigned lane=0;lane<4;++lane)if(d&(1u<<(16+lane))){
            if(ins.opcode==1)result[lane]=read(words[ins.at+2],lane);
            else if(ins.opcode==5)result[lane]=read(words[ins.at+2],lane)*read(words[ins.at+3],lane);
            else for(unsigned c=0;c<4;++c)result[lane]+=read(words[ins.at+2],c)*read(words[ins.at+3],c);
        }
        auto& output=hudp0::type(d)==0?temps[hudp0::number(d)]:outputs[hudp0::outputIndex(p,d)];
        for(unsigned lane=0;lane<4;++lane)if(d&(1u<<(16+lane)))output[lane]=result[lane];
    }
    return outputs;
}
static hudbatchmath::Source gui_source(){
    hudbatchmath::Source s;s.renderer=4;s.camera=3;s.epoch=1;s.mode=1;
    s.domainSites=hudbatchmath::NativeDomainMask;s.width=800;s.height=600;s.nearPlane=.01f;s.farDistance=1;
    s.world=hudmath::identity();s.world[1][1]=-1;s.view=hudmath::identity();
    s.projection[0][0]=2.f/800;s.projection[1][1]=2.f/600;
    s.projection[2][2]=s.projection[3][3]=1;s.projection[3][2]=-.01f;return s;
}
static void integration(const std::vector<hudp0::Word>& words,int side,unsigned fault){
    using namespace hudapply;
    auto* shader=new IDirect3DVertexShader9(words);auto* device=new IDirect3DDevice9(shader);
    Fixture f;f.owner.device=uint32_t(uintptr_t(device));auto source=gui_source();hudbatchmath::Emission emission;
    const auto viewport=hudlayoutplan::Viewport::make(1600,900);
    const float parent[5]={0,0,0,0,1};const auto placed=hudlayoutplan::Placement::resolve(parent,side,viewport);
    assert(placed.valid&&placed.resolved[0]==placed.source[0]+placed.shift);
    std::vector<hudcanvas::Vertex> vertices;
    const bool fast=fault==1||fault==6;
    for(unsigned packetIndex=0;packetIndex<(fast?1u:3u);++packetIndex){
        const unsigned delta=fast?6u:packetIndex==1?6u:3u;hudcanvas::Plane packet{};
        for(unsigned i=0;i<delta;++i){
            const float authoredX=side<0?-400.f+float((i+packetIndex)%3)*7:
                side>0?400.f-float((i+packetIndex)%3)*7:-17.f+float(i)*7;
            packet[i]={authoredX+placed.shift,13.f+float((i*3+packetIndex)%5)*11,.2f+float(i)*.03f};
        }
        if(fault==2){packet[0]={-400,-300,.5f};packet[1]={399,-300,.5f};packet[2]={399,299,.5f};}
        if(fault==8)packet[delta-1].z=1.5f;
        const unsigned old=f.count;f.append(delta,fault==3?12u:fault==4&&packetIndex==1?12u:0u,false,&packet);
        emission.observe(f.core->batch.generation,old,f.count,&source);
        for(unsigned i=0;i<delta;++i)vertices.push_back(packet[i]);
        if(fault==2)break; // a REAL covering +3 cannot borrow general stream authority
    }
    auto upload=f.upload();upload.nativeVB=uint32_t(uintptr_t(device->vb));
    const bool fastReceipt=f.receipt->verifyUpload(*f.core,upload,f.memory);
    if(fault==3){f.receipt->verifyUpload(*f.core,upload,f.memory);assert(f.receipt->mapUploaded);}
    assert(f.core->upload(upload)==hud_batch::Ok);auto draw=f.draw(upload);draw.shaderStructural=true;
    if(fault==7)++draw.owner.controller;
    hudbatchmath::DrawEvidence evidence;evidence.viewportObserved=true;evidence.target=9;
    evidence.width=evidence.targetWidth=1600;evidence.height=evidence.targetHeight=900;
    for(unsigned i=0;i<device->constants.size();++i)device->constants[i]=float(i)*.00001f;
    for(unsigned i=0;i<4;++i)for(unsigned j=0;j<4;++j){
        device->constants[i*4+j]=source.world[j][i];device->constants[(i+4)*4+j]=source.view[j][i];
        device->constants[(i+8)*4+j]=source.projection[j][i];
    }
    const auto originalConstants=device->constants;
    if(fault==5||fault==6)source.dirty=1;
    const auto candidates=Admission::candidates(*f.core,draw,*f.receipt);
    const auto general=CanvasPolicy::generalBatch(*f.core,draw,emission,&source,evidence,*f.receipt,true);
    const bool accepted=fault==0||fault==1||fault==3;
    if(fault==3){assert(candidates.map&&!candidates.general&&!general);}
    else if(accepted){assert(candidates.general&&general&&general.kind==Kind::GeneralGuiQuad);}
    else assert(!general);
    if(fault==2||fault==4)assert(!candidates.general);
    if(fault==5||fault==6)assert(general.reason==AdmissionReason::Math);
    Admission::Decision decision;
    hudcanvas::Plane plane{};if(fast)plane=f.receipt->planes[0];
    auto admission=resolveAdmission(*f.core,draw,emission,&source,evidence,plane,fastReceipt,true,*f.receipt,device,&decision);
    assert(admission.valid()==accepted&&!f.core->ticket.valid);
    if(accepted){assert(admission.kind()==Kind::GeneralGuiQuad&&decision.route==Admission::DecisionRoute::Canvas);}
    // A second resolution cannot borrow the already consumed Core upload ticket.
    auto second=resolveAdmission(*f.core,draw,emission,&source,evidence,plane,fastReceipt,true,*f.receipt,device);
    assert(!second.valid());
    Manager manager(true);auto outcome=manager.draw(7,device,D3DPT_TRIANGLELIST,upload.start,draw.primitiveCount,admission);
    if(outcome.disposition==Disposition::NativeFallback){assert(!outcome.submitted);device->DrawPrimitive(D3DPT_TRIANGLELIST,upload.start,draw.primitiveCount);}
    assert(outcome.applied==accepted&&outcome.submitted==accepted&&device->draws==1);
    assert(device->lastStart==upload.start&&device->lastCount==draw.primitiveCount);
    assert(device->shader==shader&&device->constants==originalConstants);
    if(accepted){
        auto observed=manager.inspectShader(7,device);assert(observed.entry&&observed.entry->preservedClone&&!observed.entry->clone);
        const auto& rewritten=observed.entry->preservedClone->words;
        for(const auto& vertex:vertices){
            std::array<Vec4,16> input{};input[0]={vertex.x,vertex.y,vertex.z,1};
            input[1]={.2f,.4f,.7f,.9f};input[2]={.13f,.67f,0,1};input[3]={.37f,.83f,0,1};
            const auto before=execute_stock(words,input,originalConstants);
            const auto after=execute_stock(rewritten,input,device->lastDrawConstants);
            assert(std::memcmp(&before[0][1],&after[0][1],3*sizeof(float))==0);
            for(unsigned i=1;i<before.size();++i)assert(before[i]==after[i]); // color + both UV outputs
            const double pixel=(double(after[0][0])+1)*800;
            const double expected=800+double(vertex.x)*1.5;
            assert(std::fabs(pixel-expected)<.001); // upstream owner's shift is applied exactly once
            if(fault==0&&side&&(&vertex==&vertices.front()))assert(std::fabs(pixel-(side<0?0.:1600.))<.001);
        }
        auto repeat=manager.draw(7,device,D3DPT_TRIANGLELIST,upload.start,draw.primitiveCount,admission);
        assert(!repeat.submitted&&device->draws==1); // consumed Admission never issues another draw
    }else assert(device->creates==0);
    assert(manager.requestStop()==StopStatus::Busy&&manager.serviceStop(7)==StopStatus::Drained);
    device->Release();shader->Release();assert(FakeRefs::live==0);++checks;
}
int main(int argc,char** argv){mixed_stream();fast_nonrect();changed_copy();nonfinite();cover_packets();typed_and_weapon();upload_failures();
    assert(argc==2);std::ifstream input(argv[1],std::ios::binary);assert(input);
    const std::vector<char> bytes((std::istreambuf_iterator<char>(input)),{});assert(!bytes.empty()&&bytes.size()%4==0);
    std::vector<hudp0::Word> words(bytes.size()/4);std::memcpy(words.data(),bytes.data(),bytes.size());
    assert(words[0]==0xfffe0101u&&words.size()==131);
    for(int side:{-1,0,1})integration(words,side,0);
    for(unsigned fault=1;fault<=8;++fault)integration(words,1,fault);
    std::printf("General GUI stream receipt + stock VS1.1 Admission/Manager: %u focused cases PASS (FakeCOM/offline, no game)\n",checks);}
