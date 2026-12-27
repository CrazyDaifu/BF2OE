#pragma once
#include "model_tube.hpp"
#include "optic_attachment.hpp"
#include <windows.h>
#include <atomic>

namespace bf2oe_model {
// Bounded value cache. A collision is a miss, never a different weapon's seed.
// The sight service supplies monotonic revisions, including after address reuse.
struct Catalog {
    struct Item {uintptr_t mesh;U revision,lod;Selection shape;};
    // A hint for deferred resource preparation, never permission to draw.
    std::atomic<bool> hasShared{false};
    SRWLOCK lock=SRWLOCK_INIT;
    Item table[256][4]{};
    // Exact (vertex count, primitive count) negative filter built on upload.
    // A retained bit is only a reason to check the current slot and revision.
    std::atomic<U> shapes[vertexLimit+1][(faceLimit+31)/32]{};
    std::atomic<U> tubes[128]{},dense[128]{};
    static U tubeHash(U vertices,U faces){return (vertices*2654435761u+faces*2246822519u)>>20;}
    bool possibleTube(U vertices,U faces)const{
        const auto k=tubeHash(vertices,faces);
        return (tubes[k/32].load(std::memory_order_relaxed)&(1u<<(k%32)))!=0;
    }
    bool possibleDense(U vertices,U faces)const{
        if(vertices>denseVertices||faces>denseFaces||vertices<4||faces<2)return false;
        const auto k=tubeHash(vertices,faces);
        return (dense[k/32].load(std::memory_order_relaxed)&(1u<<(k%32)))!=0;
    }
    void noteDense(const Anchor& a){
        if(a.vertices<=vertexLimit&&a.faces<=faceLimit)return;
        const auto k=tubeHash(a.vertices,a.faces);
        dense[k/32].fetch_or(1u<<(k%32),std::memory_order_relaxed);
    }
    bool possible(U vertices,U faces)const{
        if(vertices>vertexLimit||faces>faceLimit)return possibleDense(vertices,faces);
        return vertices>=4&&vertices<=vertexLimit&&faces&&faces<=faceLimit&&
            (shapes[vertices][(faces-1)/32].load(std::memory_order_relaxed)&(1u<<((faces-1)%32)));
    }
    static U bucket(uintptr_t mesh,U lod){
        return ((U(mesh>>4)*2654435761u)>>24)^(lod*37u&255u);
    }
    bool put(uintptr_t mesh,U revision,U lod,const Selection& value){
        if(!mesh||!revision||lod>=MaxLods||!TryAcquireSRWLockExclusive(&lock))return false;
        auto& row=table[bucket(mesh,lod)];
        Item* slot=row;
        for(auto& entry:row){
            if(entry.mesh==mesh&&entry.lod==lod){slot=&entry;break;}
            if(entry.revision<slot->revision)slot=&entry;
        }
        const bool publish=revision>=slot->revision;
        if(publish){
            *slot={mesh,revision,lod,value};
            if(value.sharedSegment)hasShared.store(true,std::memory_order_relaxed);
            for(U i=0;i<value.guideCount;++i){
                const auto& hint=value.guides[i];
                noteDense(hint);
                if(hint.filled)hasShared.store(true,std::memory_order_relaxed);
                if(hint.vertices<=vertexLimit&&hint.faces&&hint.faces<=faceLimit)
                    shapes[hint.vertices][(hint.faces-1)/32].fetch_or(1u<<((hint.faces-1)%32),std::memory_order_relaxed);
            }
            const auto& alt=value.alternate;
            if(value.otherFaces&&alt.vertices<=vertexLimit&&alt.faces&&alt.faces<=faceLimit)
                shapes[alt.vertices][(alt.faces-1)/32].fetch_or(1u<<((alt.faces-1)%32),std::memory_order_relaxed);
            const auto& a=value.anchor;
            const auto& layer=value.overlay;
            if(a.role==Role::Curved||a.filled)noteDense(a);
            if(a.rectangular)hasShared.store(true,std::memory_order_relaxed);
            if(a.role==Role::Tube&&layer.role==Role::Flat&&layer.vertices<=vertexLimit&&
               layer.faces&&layer.faces<=faceLimit){
                shapes[layer.vertices][(layer.faces-1)/32].fetch_or(1u<<((layer.faces-1)%32),std::memory_order_relaxed);
            }
            if(a.role==Role::Tube&&(layer.role!=Role::Flat||value.eyeFaces)){
                const auto k=tubeHash(a.vertices,a.faces);
                tubes[k/32].fetch_or(1u<<(k%32),std::memory_order_relaxed);
            }
            if((a.role==Role::Curved||a.role==Role::Dual||a.role==Role::Flat||a.role==Role::Ring)&&a.vertices<=vertexLimit&&a.faces&&a.faces<=faceLimit)
                shapes[a.vertices][(a.faces-1)/32].fetch_or(1u<<((a.faces-1)%32),std::memory_order_relaxed);
        }
        ReleaseSRWLockExclusive(&lock);
        return publish;
    }
    bool get(uintptr_t mesh,U revision,U lod,Selection& out){
        out={};
        if(!mesh||!revision||lod>=MaxLods||!TryAcquireSRWLockShared(&lock))return false;
        bool found=false;
        for(const auto& entry:table[bucket(mesh,lod)]){
            if(entry.mesh==mesh&&entry.revision==revision&&entry.lod==lod){
                found=true;out=entry.shape;break;
            }
        }
        ReleaseSRWLockShared(&lock);
        return found;
    }
};
inline Catalog catalog{};
struct Displayed {
    uintptr_t instance=0,mesh=0;
    U lod=0,revision=0;
    Attachment link{};
    bool changed(uintptr_t live,uintptr_t definition,U currentLod,U currentRevision)const{
        return instance&&instance==live&&mesh&&mesh==definition&&revision&&revision==currentRevision&&
               lod<MaxLods&&currentLod<MaxLods&&lod!=currentLod;
    }
};
inline constexpr float axisThreshold=.66f;
struct Observation {
    Selection selection{};
    Screen pixel{};
    uintptr_t mesh=0,instance=0;
    U revision=0,lod=0,width=0,height=0;
    const char* status="not_sampled";
    float axis_score()const{
        // Match the existing depth origin search neighborhood. A small
        // pane must not lose eligibility merely because its diameter shrinks.
        const float travel=3.5f*(std::min)(64.f,(std::max)(8.f,std::floor(height/18.75f)));
        if(!pixel.valid||!width||!height)return 0;
        const float dx=std::fabs(pixel.x-width*.5f)/(std::max)(travel,(pixel.right-pixel.left)*.5f);
        const float dy=std::fabs(pixel.y-height*.5f)/(std::max)(travel,(pixel.bottom-pixel.top)*.5f);
        const auto& a=selection.anchor;
        const float geometry=a.quality>0?a.quality:.85f;
        return .60f*(std::max)(0.f,1.f-.5f*(std::max)(dx,dy))+.18f*pixel.facing+.22f*geometry;
    }
    bool near_axis()const{return axis_score()>=axisThreshold;}
    bool glass(bool opticalMaterial=false)const{
        if(selection.anchor.role==Role::Flat&&selection.flat==1&&!selection.curved){
            const auto& a=selection.anchor;
            if(opticalMaterial&&a.matchedFaces&&!selection.rings&&a.quality>0)return true;
            return a.filled&&near_axis();
        }
        return selection.unique()&&selection.curved==1&&
            (selection.anchor.role==Role::Curved||
             (selection.anchor.role==Role::Dual&&selection.eyeFaces&&selection.eyeFaces<=eyeLimit));
    }
    bool seed()const{
        // A flat panel may simply be a reticle. Never use it as the seed.
        const auto& a=selection.anchor;
        return pixel.valid&&((a.role==Role::Curved||a.role==Role::Dual)||
            (!selection.curved&&selection.rings==1&&
             ((a.role==Role::Tube&&a.paired)||a.role==Role::Ring)));
    }
};
}
