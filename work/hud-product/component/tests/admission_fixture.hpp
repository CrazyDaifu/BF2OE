#pragma once
#include "../src/apply/admission.hpp"
#include <cassert>
#include <memory>
#include <cstring>

// Owned fixture counterpart of BatchObserve's resolve/fall-through sequence.
// Production has only Admission::resolve; this helper does not authorize a plan.
inline const hudgui::FastBatchReceipt EmptyAdmissionPackets{};
inline hudapply::Admission resolveAdmission(hud_batch::Core& core,hud_batch::Draw draw,
    const hudbatchmath::Emission& emission,const hudbatchmath::Source* source,
    const hudbatchmath::DrawEvidence& evidence,const hudcanvas::Plane& plane,
    bool uploaded,bool halfPixel,const hudgui::FastBatchReceipt& packets,
    IDirect3DDevice9* device,hudapply::Admission::Decision* observed=nullptr) {
    const auto candidates=hudapply::Admission::candidates(core,draw,packets);
    hudapply::Admission::Decision decision;
    auto admitted=hudapply::Admission::resolve(core,draw,candidates,emission,source,evidence,
        plane,uploaded,packets,halfPixel,device,decision);
    if(decision.route==hudapply::Admission::DecisionRoute::None)core.draw(draw);
    if(observed)*observed=decision;
    return admitted;
}

// A role fixture builds and verifies actual complete append/upload evidence;
// its bool cannot be passed straight into the production Admission API.
inline hudapply::Admission resolvePlaneFixture(hud_batch::Core& core,hud_batch::Draw draw,
    const hudbatchmath::Emission& emission,const hudbatchmath::Source* source,
    const hudbatchmath::DrawEvidence& evidence,const hudcanvas::Plane& plane,
    bool uploaded,bool halfPixel,IDirect3DDevice9* device,bool weaponRole=false) {
    if(!weaponRole)return resolveAdmission(core,draw,emission,source,evidence,plane,
        uploaded,halfPixel,EmptyAdmissionPackets,device);
    auto packets=std::make_unique<hudgui::FastBatchReceipt>();
    if(draw.count==6){
        hud_batch::Production p;p.quad=draw.quad;p.thread=draw.thread;p.count=p.delta=6;
        p.packet=p.quad+0x64;p.valid=p.guiScope=true;p.producer=draw.owner;
        auto read=[&](uint32_t address,uint32_t& bits){
            const uint32_t offset=address-p.packet,vertex=offset/44,axis=offset%44/4;
            if(vertex>=6||axis>=3||offset%4)return false;
            const auto& v=plane[vertex];const float value=axis==0?v.x:axis==1?v.y:v.z;
            std::memcpy(&bits,&value,4);return true;};
        assert(packets->observe(core.batch.generation,p,0,read,true));
        if(uploaded)assert(packets->verifyUpload(core,core.ticket.source,read));
    }
    return resolveAdmission(core,draw,emission,source,evidence,plane,uploaded,halfPixel,*packets,device);
}
