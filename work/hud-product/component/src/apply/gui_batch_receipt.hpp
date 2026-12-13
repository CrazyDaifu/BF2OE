#pragma once
#include "../batch_core.hpp"
#include "fullcanvas.hpp"
#include "mixed_hud_draw.hpp"
#include <cstring>
namespace hudgui {
struct Bounds {float minX=0,minY=0,maxX=0,maxY=0;bool valid=false;
    void add(const hudcanvas::Vertex& v)noexcept {
        if(!std::isfinite(v.x)||!std::isfinite(v.y))return;
        if(!valid){minX=maxX=v.x;minY=maxY=v.y;valid=true;return;}
        if(v.x<minX)minX=v.x;
        if(v.x>maxX)maxX=v.x;
        if(v.y<minY)minY=v.y;
        if(v.y>maxY)maxY=v.y;
    }
    bool coversLegacyCanvas()const noexcept {
        return valid&&minX<=-400.f&&maxX>=399.f&&minY<=-300.f&&maxY>=299.f;
    }
};
// Fixed process-lifetime packet receipt. No VB mutation or allocation.
// Each +6 is a REAL fast append boundary; +3 never gets silently paired into quads.
struct FastBatchReceipt {
    uint64_t generation=0;uint32_t quad=0,covered=0,fast=0,slow=0,mapVertices=0,mapScopes=0,mapScopeIdentity=0;
    bool valid=false,fastOnly=false,uploaded=false,mapBoundsComplete=true,mapAllMapScope=true,
        mapPositionsValid=true,mapUploaded=false;Bounds mapBounds;
    bool allWeaponGui=false,weaponGuiPositionsValid=true,weaponGuiUploaded=false;
    bool generalPositionsValid=true,generalUploaded=false,hasCoverPacket=false,directCoverFirst=false;
    bool allDeploymentCorner=false,deploymentCoverFirst=false,allDeploymentCovers=false;
    hudapply::MixedHudDraw mixedCorner{};
    bool mixedCornerInvalid=false;
    uint32_t deploymentCornerVertices=0;
    float minZ=0,maxZ=0;
    // Exact XYZ words shared by every append, Map and weapon-role receipts.
    // No texture reads or triangle-to-quad inference are involved.
    uint32_t mapPositionBits[hud_batch::Capacity][3]{};
    hudcanvas::Plane planes[hud_batch::Capacity/6]{};
    void reset(uint64_t gen,uint32_t q)noexcept {
        generation=gen;quad=q;covered=fast=slow=mapVertices=mapScopes=mapScopeIdentity=0;
        valid=fastOnly=true;uploaded=mapUploaded=false;
        mapBoundsComplete=mapAllMapScope=mapPositionsValid=true;mapBounds={};
        allWeaponGui=weaponGuiPositionsValid=true;weaponGuiUploaded=false;
        generalPositionsValid=true;generalUploaded=hasCoverPacket=directCoverFirst=false;minZ=maxZ=0;
        allDeploymentCorner=allDeploymentCovers=true;deploymentCoverFirst=false;
        mixedCorner={};mixedCornerInvalid=false;deploymentCornerVertices=0;
    }
    template<class Read> bool observe(uint64_t gen,const hud_batch::Production& p,uint32_t mapMask,uint32_t mapIdentity,
                                     Read& read,bool weaponGui=false,bool directCover=false,
                                     bool deploymentCorner=false,bool deploymentCover=false)noexcept {
        if(p.count<p.delta)return valid=false;
        const uint32_t old=p.count-p.delta;if(!old)reset(gen,p.quad);
        if(deploymentCorner&&(p.delta==3||p.delta==6)&&deploymentCornerVertices<=UINT32_MAX-p.delta)
            deploymentCornerVertices+=p.delta;
        uploaded=weaponGuiUploaded=generalUploaded=mapUploaded=false;
        if(!gen||generation!=gen||quad!=p.quad||covered!=old||!p.valid||
           (p.delta!=3&&p.delta!=6)||p.count>=hud_batch::Capacity||
           uint64_t(p.quad)+0x64+uint64_t(old)*44!=p.packet||
           uint64_t(p.packet)+uint64_t(p.delta)*44>uint64_t(UINT32_MAX)+1)return valid=false;
        covered=p.count;if(p.delta==6)++fast;else {++slow;fastOnly=false;}
        allDeploymentCorner=allDeploymentCorner&&deploymentCorner&&p.guiScope&&!mapMask;
        const bool sightCover=directCover&&p.guiScope&&!mapMask&&p.delta==6;
        allDeploymentCovers=allDeploymentCovers&&sightCover&&deploymentCover&&weaponGui;
        if(!old){
            directCoverFirst=sightCover;
            deploymentCoverFirst=directCoverFirst&&deploymentCover;
        }else if(directCover||mapMask)directCoverFirst=deploymentCoverFirst=false;
        // Role is supplied by the current native GuiIndex-controlled subtree,
        // never by the current global index, a resource name or a partial batch.
        allWeaponGui=allWeaponGui&&weaponGui&&p.guiScope&&!mapMask;
        hudcanvas::Plane packet{};bool readable=true;
        for(uint32_t i=0;i<p.delta;++i)for(unsigned j=0;j<3;++j){uint32_t bits=0;
            if(!read(p.packet+44*i+4*j,bits)){readable=false;break;}
            mapPositionBits[old+i][j]=bits;float value;std::memcpy(&value,&bits,4);
            if(j==0)packet[i].x=value;else if(j==1)packet[i].y=value;else packet[i].z=value;
        }
        bool finitePacket=readable;Bounds packetBounds;
        if(!readable)generalPositionsValid=false;
        else for(unsigned i=0;i<p.delta;++i){
            const auto& v=packet[i];
            if(!std::isfinite(v.x)||!std::isfinite(v.y)||!std::isfinite(v.z)){
                generalPositionsValid=finitePacket=false;continue;
            }
            packetBounds.add(v);
            if(!old&&!i)minZ=maxZ=v.z;
            else {if(v.z<minZ)minZ=v.z;if(v.z>maxZ)maxZ=v.z;}
        }
        // Only a real native +3/+6 packet may preserve fullscreen coverage.
        // Separate triangles are never combined to invent a covering packet.
        const bool packetCovers=finitePacket&&packetBounds.coversLegacyCanvas();
        if(packetCovers)hasCoverPacket=true;
        // Only a current scene-marked passive branch can request a correction.
        // Retain native ranges in order; invalid evidence cannot be added as
        // a corrected range or silently reclassified within this plan.
        if(!mixedCornerInvalid)
            mixedCornerInvalid=(deploymentCorner&&(!p.guiScope||mapMask||!finitePacket||packetCovers||
                weaponGui||directCover||deploymentCover))||!mixedCorner.append(old,p.delta,deploymentCorner);
        if(allWeaponGui){
            if(!finitePacket)weaponGuiPositionsValid=false;
        }
        if(mapMask){
            // A typed Map's mini and non-mini draws share the same canvas
            // authority, but may not be merged into one mode-changing batch.
            if(mapVertices&&mapScopes!=mapMask)mapAllMapScope=false;
            mapScopes|=mapMask;mapVertices+=p.delta;
            if((mapMask!=4&&mapMask!=12)||!mapIdentity)mapAllMapScope=false;
            if(!mapScopeIdentity)mapScopeIdentity=mapIdentity;
            else if(mapScopeIdentity!=mapIdentity)mapAllMapScope=false;
            if(!readable){mapBoundsComplete=false;mapPositionsValid=false;}
            else for(unsigned i=0;i<p.delta;++i){
                mapBounds.add(packet[i]);
                if(!std::isfinite(packet[i].x)||!std::isfinite(packet[i].y)||!std::isfinite(packet[i].z))mapBoundsComplete=false;
            }
        }else mapAllMapScope=false;
        if(!readable){valid=false;return false;}
        if(p.delta==6&&fastOnly){if(old%6)return valid=false;planes[old/6]=packet;}
        return valid;
    }
    template<class Read> bool observe(uint64_t gen,const hud_batch::Production& p,uint32_t mapMask,Read& read,bool weaponGui=false)noexcept {
        return observe(gen,p,mapMask,mapMask?1u:0u,read,weaponGui);
    }
    template<class Read> bool verifyUpload(hud_batch::Core& core,const hud_batch::Upload& u,Read& read)noexcept {
        uploaded=weaponGuiUploaded=generalUploaded=mapUploaded=false;
        if(!u.valid||!u.lockResult||u.zeroSentinel||!valid||generation!=core.batch.generation||
           u.quad!=quad||u.count!=covered)return false;
        const bool guiUpload=covered&&covered<hud_batch::Capacity&&
            core.batch.present&&!core.batch.poisoned&&core.batch.allObservedGui&&core.batch.covered==covered&&
            core.batch.thread==u.thread&&core.boundThread==u.thread&&!core.disabled&&!core.stopped&&
            u.flushFrame&&u.wrapper&&u.nativeVB&&u.stride==hud_batch::Stride&&u.lockCount==1&&
            u.start<hud_batch::Capacity&&uint64_t(u.start)+covered<hud_batch::Capacity;
        const bool weapon=allWeaponGui&&weaponGuiPositionsValid&&guiUpload;
        const bool general=!mapScopes&&generalPositionsValid&&guiUpload&&core.batch.ownerContextCompatible&&
            core.batch.quad==quad&&covered%3==0;
        const bool fastBatch=fastOnly&&fast&&!slow&&covered==fast*6;
        const bool map=mapAllMapScope&&mapPositionsValid&&mapVertices==covered&&mapScopeIdentity&&
            covered&&covered<hud_batch::Capacity;
        if(!fastBatch&&!weapon&&!general&&!map)return false;
        // One exact XYZ comparison covers the complete native stream, including
        // mixed +3/+6 appends; it never grants those streams fast-plane meaning.
        for(uint32_t i=0;i<covered;++i)for(unsigned j=0;j<3;++j){uint32_t bits=0;
            if(!read(quad+0x64+i*44+4*j,bits)||bits!=mapPositionBits[i][j]){
                core.batch.poisoned=true;core.ticket.valid=false;
                generalPositionsValid=false;
                if(fastBatch)valid=false;
                if(weapon)weaponGuiPositionsValid=false;
                if(map)mapPositionsValid=false;
                return false;
            }
        }
        generalUploaded=general;weaponGuiUploaded=weapon;mapUploaded=map;uploaded=fastBatch;return uploaded;
    }
    bool mapBoundsCoverViewport()const noexcept {
        // Conservative preserve rule: a stream whose source bounds contain
        // the complete 800x600 domain may include a fullscreen layer.
        return mapBoundsComplete&&mapBounds.coversLegacyCanvas();
    }
    bool mapBatchMatches(uint64_t gen,uint32_t q,uint32_t count)const noexcept {
        return valid&&mapAllMapScope&&mapPositionsValid&&mapUploaded&&mapBounds.valid&&mapBoundsComplete&&mapScopeIdentity&&(mapScopes==4||mapScopes==12)&&
            mapVertices==count&&generation==gen&&quad==q&&covered==count&&count>=3;
    }
    bool matches(uint64_t gen,uint32_t q,uint32_t count)const noexcept {
        return valid&&fastOnly&&uploaded&&fast&&slow==0&&generation==gen&&quad==q&&covered==count&&count==fast*6;
    }
    bool guiUploadMatches(uint64_t gen,uint32_t q,uint32_t count)const noexcept {
        return valid&&generalPositionsValid&&generalUploaded&&!mapScopes&&
            generation==gen&&quad==q&&covered==count&&count>=3&&count%3==0;
    }
    bool generalBatchMatches(uint64_t gen,uint32_t q,uint32_t count)const noexcept {
        return !hasCoverPacket&&guiUploadMatches(gen,q,count);
    }
    bool mixedDeploymentCornerMatches(uint64_t gen,uint32_t q,uint32_t count)const noexcept {
        if(allDeploymentCorner||mixedCornerInvalid||mixedCorner.count<2||
           !guiUploadMatches(gen,q,count)||!mixedCorner.valid(count))return false;
        bool hasCorner=false,hasNative=false;
        for(unsigned i=0;i<mixedCorner.count;++i){
            if(mixedCorner.runs[i].corrected)hasCorner=true;
            else hasNative=true;
        }
        return hasCorner&&hasNative;
    }
    bool weaponGuiBatchMatches(uint64_t gen,uint32_t q,uint32_t count)const noexcept {
        return valid&&allWeaponGui&&weaponGuiPositionsValid&&weaponGuiUploaded&&!mapScopes&&
            generation==gen&&quad==q&&covered==count&&count>=3;
    }
    // Preliminary permission for a deployment draw. The ordinary upload and
    // provenance checks still apply, and each candidate must prove coverage
    // and the same final matrix before a whole batch can be rewritten.
    bool deploymentCoverBatchMatches(uint64_t gen,uint32_t q,uint32_t count)const noexcept {
        return matches(gen,q,count)&&((deploymentCoverFirst&&(count==6||count==12))||
            (allDeploymentCovers&&weaponGuiBatchMatches(gen,q,count)));
    }
};
} // namespace hudgui
