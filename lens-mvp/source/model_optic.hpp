#pragma once
#include "sight_probe_core.hpp"
#include <algorithm>

// A compact local-space anchor, never a color mask or an ADS authorization.
// Use only referenced vertices. Materials can share a vertex allocation.
namespace bf2oe_model {
using namespace bf2oe_sight;
enum class Role : U { None, Flat, Ring, Curved, Tube, Dual };
struct Anchor {
    Role role=Role::None;
    U part=0,slot=0,base=0,vertices=0,faces=0;
    float x=0,y=0,z=0,rx=0,ry=0,rz=0;
    bool paired=false,matchedFaces=false,filled=false;
};
struct Point { float x,y,z; };
inline float cross(Point a,Point b,Point c){
    return (b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);
}
// Upload-side work limits, independent of the user screen-space cap.
constexpr U vertexLimit=512,faceLimit=768;
inline Anchor classify(const Borrowed& mesh,const Segment& s,U slot,const uint16_t* subset=nullptr){
    if(!mesh.vb||!mesh.ib||mesh.stride!=48||s.alpha!=1||s.n<4||s.n>vertexLimit||
       s.faces<2||s.faces>faceLimit||mesh.vcount>2000000||mesh.icount>10000000||
       s.first>mesh.vcount||s.n>mesh.vcount-s.first||s.index>mesh.icount||
       s.faces>(mesh.icount-s.index)/3)return {};
    uint16_t indices[faceLimit*3];
    if(subset)std::memcpy(indices,subset,s.faces*6);
    else std::memcpy(indices,mesh.ib+size_t(s.index)*2,s.faces*6);
    Point v[vertexLimit],lo{100,100,100},hi{-100,-100,-100};
    bool seen[vertexLimit]{};
    U part=MaxParts;
    for(U i=0;i<s.faces*3;++i){
        const U k=indices[i];
        if(k>=s.n)return {};
        if(seen[k])continue;
        seen[k]=true;
        const Byte* src=mesh.vb+size_t(s.first+k)*48;
        if(part==MaxParts)part=src[24];
        if(part>=MaxParts||part!=src[24])return {};
        Point p;std::memcpy(&p,src,sizeof p);
        if(!(std::fabs(p.x)<100&&std::fabs(p.y)<100&&std::fabs(p.z)<100))return {};
        v[k]=p;
        lo={(std::min)(lo.x,p.x),(std::min)(lo.y,p.y),(std::min)(lo.z,p.z)};
        hi={(std::max)(hi.x,p.x),(std::max)(hi.y,p.y),(std::max)(hi.z,p.z)};
    }
    Anchor a{Role::None,part,slot,s.first,s.n,s.faces,
        (hi.x+lo.x)*.5f,(hi.y+lo.y)*.5f,(hi.z+lo.z)*.5f,
        (hi.x-lo.x)*.5f,(hi.y-lo.y)*.5f,(hi.z-lo.z)*.5f};
    const float shortRadius=(std::min)(a.rx,a.ry),longRadius=(std::max)(a.rx,a.ry);
    if(shortRadius<.002f||longRadius>.095f||longRadius>shortRadius*2.4f||a.rz>shortRadius*.22f)return {};
    for(U i=0;i<s.n;++i)if(seen[i]){
        v[i].x=(v[i].x-a.x)/a.rx;
        v[i].y=(v[i].y-a.y)/a.ry;
    }
    // Interior, annulus and diagonal exterior checks distinguish curved
    // disks from thin rings and from the corners of a flat reticle quad.
    auto covers=[&](float x,float y){
        const Point p{x,y,0};
        for(U i=0;i<3*s.faces;i+=3){
            const auto& u=v[indices[i]];const auto& b=v[indices[i+1]];const auto& c=v[indices[i+2]];
            if(std::fabs(cross(u,b,c))<1.e-7f)continue;
            float x1=cross(u,b,p),x2=cross(b,c,p),x3=cross(c,u,p);
            if((x1>=-1.e-6f&&x2>=-1.e-6f&&x3>=-1.e-6f)||
               (x1<=1.e-6f&&x2<=1.e-6f&&x3<=1.e-6f))return true;
        }
        return false;
    };
    const bool middle=covers(0,0);
    bool round=true;
    for(float sign:{-1.f,1.f}){
        if(covers(.45f*sign,0)!=middle||covers(0,.45f*sign)!=middle)return {};
        if(!covers(.85f*sign,0)||!covers(0,.85f*sign))return {};
        for(float other:{-1.f,1.f}){
            if(!covers(.60f*sign,.60f*other))return {};
            if(covers(.94f*sign,.94f*other))round=false;
        }
    }
    if(!middle){if(!round)return {};a.role=Role::Ring;}
    else if(round&&s.n>=12&&a.rz>=shortRadius*.012f)a.role=Role::Curved;
    else if(a.rz<=shortRadius*.015f){
        a.role=Role::Flat;
        // A filled disk or rounded window, not an annulus, cross or a
        // tessellated rectangular decal. Work only on uploaded triangles.
        if(s.faces>=8){
            float area=0;U rim=0;
            for(U i=0;i<3*s.faces;i+=3)
                area+=.5f*std::fabs(cross(v[indices[i]],v[indices[i+1]],v[indices[i+2]]));
            for(U i=0;i<s.n;++i)if(seen[i]){
                const float x=std::fabs(v[i].x),y=std::fabs(v[i].y);
                if(x>.25f&&y>.25f&&x<.999f&&y<.999f&&x*x+y*y>.88f)
                    rim|=1u<<((v[i].x<0?2:0)|(v[i].y<0?1:0));
            }
            a.filled=rim==15&&area>=2.85f&&area<=4.01f;
            if(a.filled)for(float x:{-.99f,.99f})for(float y:{-.99f,.99f})
                if(covers(x,y))a.filled=false;
        }
    }
    else return {};
    return a;
}
constexpr U eyeLimit=128;
struct Selection {
    Anchor anchor{};
    U curved=0,rings=0,flat=0;
    // Only the eye-side triangles of a two-layer draw. Copied at upload,
    // independent of the runtime alpha sort order.
    U eyeFaces=0;
    uint16_t eyeIndices[3*eyeLimit]{};
    // Unpaired planes may only guide a depth search. Preserve draw
    // attribution even when there is no single authoritative surface.
    Anchor guides[4]{};
    U guideCount=0;
    bool guide_for(U base,U vertices,U faces){
        if(unique()||!guideCount)return false;
        const Anchor* found=nullptr;
        for(U i=0;i<guideCount;++i){
            const auto& a=guides[i];
            if(a.base!=base||a.vertices!=vertices||a.faces!=faces)continue;
            if(found)return false;
            found=&a;
        }
        if(found)anchor=*found;
        return found!=nullptr;
    }
    Anchor alternate{};
    Anchor overlay{}; // Native transparent draw after opaque tube assembly.
    bool sharedSegment=false;
    // Four independent color channels in the private D3D9 target.
    U lanes=0,extraFaces[2]{};
    uint16_t extraIndices[2][3*eyeLimit]{};
    U laneFaces(U lane)const{return lane==0?eyeFaces:lane==1?otherFaces:extraFaces[lane-2];}
    const uint16_t* laneIndices(U lane)const{return lane==0?eyeIndices:lane==1?otherIndices:extraIndices[lane-2];}
    U otherFaces=0;
    uint16_t otherIndices[3*eyeLimit]{};
    void use_alternate(){
        if(!otherFaces)return;
        anchor=alternate;eyeFaces=otherFaces;
        std::memcpy(eyeIndices,otherIndices,6*eyeFaces);
    }
    bool unique()const{return anchor.role!=Role::None;}
};
inline bool split_panes(const Borrowed& mesh,const Segment& s,U slot,Selection& out){
    if(!mesh.vb||!mesh.ib||mesh.stride!=48||s.alpha!=1||s.n<8||s.n>vertexLimit||s.faces<4||s.faces>faceLimit||
       mesh.vcount>2000000||mesh.icount>10000000||s.first>mesh.vcount||s.n>mesh.vcount-s.first||
       s.index>mesh.icount||s.faces>(mesh.icount-s.index)/3)return false;
    uint16_t ix[3*faceLimit];
    std::memcpy(ix,mesh.ib+2*s.index,6*s.faces);
    Point points[vertexLimit];U part=MaxParts;
    float low=100,high=-100;
    for(U i=0;i<3*s.faces;i++){
        if(ix[i]>=s.n)return false;
        const auto* src=mesh.vb+48*(s.first+ix[i]);
        if(part==MaxParts)part=src[24];
        if(part>=MaxParts||part!=src[24])return false;
        Point p;std::memcpy(&p,src,sizeof p);
        if(!(std::fabs(p.x)<100&&std::fabs(p.y)<100&&std::fabs(p.z)<100))return false;
        points[ix[i]]=p;
        low=(std::min)(low,p.z);high=(std::max)(high,p.z);
    }
    if(high-low<.0005f||high-low>.35f)return false;
    const float mid=(low+high)*.5f;
    // A transparent tube and its filled eye cap may be one material.
    // Never replay the sloping wall. Require a distinct coaxial far rim.
    if(s.faces>=16&&high-low>.003f){
        uint16_t cap[3*eyeLimit];U n=0,wall=0;
        Point lo{100,100,0},hi{-100,-100,0};
        for(U i=0;i<3*s.faces;i+=3){
            U farCount=0;
            for(U j=0;j<3;++j){
                const auto& p=points[ix[i+j]];
                if(p.z<=low+.00005f)continue;
                if(p.z<high-.00005f){wall=0;n=0;farCount=4;break;}
                ++farCount;
                lo.x=(std::min)(lo.x,p.x);lo.y=(std::min)(lo.y,p.y);
                hi.x=(std::max)(hi.x,p.x);hi.y=(std::max)(hi.y,p.y);
            }
            if(farCount==4)break;
            if(!farCount){
                if(n==eyeLimit){n=0;break;}
                std::memcpy(cap+3*n++,ix+i,6);
            }else if(farCount<3)++wall;
        }
        if(n>=8&&wall>=8){
            auto slice=s;slice.faces=n;
            auto a=classify(mesh,slice,slot,cap);
            if(a.filled&&std::fabs(lo.x+hi.x-2*a.x)<.4f*a.rx&&
               std::fabs(lo.y+hi.y-2*a.y)<.4f*a.ry&&
               hi.x-lo.x>a.rx&&hi.y-lo.y>a.ry){
                a.role=Role::Dual;a.faces=s.faces;a.paired=true;
                out.anchor=a;out.eyeFaces=n;
                std::memcpy(out.eyeIndices,cap,6*n);
                return true;
            }
        }
    }
    struct Layer {
        Point lo{100,100,100},hi{-100,-100,-100};
        U faces=0;
        float area=0;
    } layers[2];
    uint16_t eye[3*eyeLimit];
    for(U i=0;i<3*s.faces;i+=3){
        const unsigned side=points[ix[i]].z>mid;
        auto& l=layers[side];
        if(l.faces>=(side?faceLimit:eyeLimit))return false;
        for(U j=0;j<3;j++){
            const auto& p=points[ix[i+j]];
            if(unsigned(p.z>mid)!=side)return false;
            l.lo={(std::min)(l.lo.x,p.x),(std::min)(l.lo.y,p.y),(std::min)(l.lo.z,p.z)};
            l.hi={(std::max)(l.hi.x,p.x),(std::max)(l.hi.y,p.y),(std::max)(l.hi.z,p.z)};
            if(!side)eye[3*l.faces+j]=ix[i+j];
        }
        l.area+=.5f*std::fabs(cross(points[ix[i]],points[ix[i+1]],points[ix[i+2]]));
        ++l.faces;
    }
    Anchor pair[2]{};
    for(unsigned i=0;i<2;++i){
        const auto& l=layers[i];if(l.faces<2)return false;
        const float w=l.hi.x-l.lo.x,h=l.hi.y-l.lo.y;
        if((std::min)(w,h)<.004f||(std::max)(w,h)>.20f||(std::max)(w,h)>3*(std::min)(w,h)||
           l.area<.55f*w*h||l.area>2.1f*w*h)return false;
        pair[i]={Role::Dual,part,slot,s.first,s.n,s.faces,(l.lo.x+l.hi.x)*.5f,
            (l.lo.y+l.hi.y)*.5f,(l.lo.z+l.hi.z)*.5f,w*.5f,h*.5f,(l.hi.z-l.lo.z)*.5f,true};
    }
    const auto& a=pair[0];const auto& b=pair[1];
    if(layers[0].hi.z>=layers[1].lo.z||std::fabs(a.x-b.x)>.4f*a.rx||std::fabs(a.y-b.y)>.4f*a.ry||
       std::fabs(a.rx-b.rx)>.5f*a.rx||std::fabs(a.ry-b.ry)>.5f*a.ry)return false;
    out.anchor=a;out.eyeFaces=layers[0].faces;
    std::memcpy(out.eyeIndices,eye,6*out.eyeFaces);
    return true;
}
// Upload only. Recover independent axes sharing one alpha material.
// Each axis must have two independently connected, opposing filled surfaces.
inline bool split_axes(const Borrowed& mesh,const Segment& s,U slot,Selection& out){
    if(!mesh.vb||!mesh.ib||mesh.stride!=48||s.alpha!=1||s.n<12||s.n>vertexLimit||s.faces<8||
       s.faces>faceLimit||mesh.vcount>2000000||mesh.icount>10000000||
       s.first>mesh.vcount||s.n>mesh.vcount-s.first||s.index>mesh.icount||
       s.faces>(mesh.icount-s.index)/3)return false;
    uint16_t ix[3*faceLimit],parent[vertexLimit];
    std::memcpy(ix,mesh.ib+2*s.index,6*s.faces);
    for(U k=0;k<s.n;++k)parent[k]=uint16_t(k);
    auto root=[&](uint16_t k){
        while(parent[k]!=k){parent[k]=parent[parent[k]];k=parent[k];}
        return k;
    };
    for(U k=0;k<3*s.faces;++k){
        if(ix[k]>=s.n)return false;
        if(k%3)parent[root(ix[k])]=root(ix[k-1]);
    }
    struct Sheet {
        uint16_t id=0;
        Point lo{100,100,100},hi{-100,-100,-100};
        float area=0;
        U faces=0,part=MaxParts;
        Anchor a{};
        bool candidate=false;
    } sheets[32];
    U count=0;
    for(U k=0;k<3*s.faces;k+=3){
        const auto id=root(ix[k]);
        U j=0;while(j<count&&sheets[j].id!=id)++j;
        if(j==count){if(count==32)return false;sheets[count++].id=id;}
        auto& q=sheets[j];Point p[3];
        for(U n=0;n<3;++n){
            auto src=mesh.vb+48*(s.first+ix[k+n]);
            if(q.part==MaxParts)q.part=src[24];
            if(q.part>=MaxParts||src[24]!=q.part)return false;
            auto& v=p[n];std::memcpy(&v,src,sizeof v);
            if(!(std::fabs(v.x)<100&&std::fabs(v.y)<100&&std::fabs(v.z)<100))return false;
            q.lo={(std::min)(v.x,q.lo.x),(std::min)(v.y,q.lo.y),(std::min)(v.z,q.lo.z)};
            q.hi={(std::max)(v.x,q.hi.x),(std::max)(v.y,q.hi.y),(std::max)(v.z,q.hi.z)};
        }
        ++q.faces;q.area+=cross(p[0],p[1],p[2])*.5f;
    }
    if(count<4)return false;
    for(U i=0;i<count;++i){
        auto& q=sheets[i];
        float w=q.hi.x-q.lo.x,h=q.hi.y-q.lo.y,d=q.hi.z-q.lo.z;
        if(q.faces<2||(std::min)(w,h)<.004f||(std::max)(w,h)>.20f||
           (std::max)(w,h)>3*(std::min)(w,h)||d>.35f*(std::min)(w,h)||
           std::fabs(q.area)<.55f*w*h||std::fabs(q.area)>1.05f*w*h)continue;
        q.candidate=true;
        q.a={Role::Dual,q.part,slot,s.first,s.n,s.faces,(q.lo.x+q.hi.x)*.5f,
             (q.lo.y+q.hi.y)*.5f,(q.lo.z+q.hi.z)*.5f,w*.5f,h*.5f,d*.5f,true};
    }
    U used=0,chosen[4]{},lanes=0;
    for(U i=0;i<count;++i)for(U j=i+1;j<count;++j){
        const auto& a=sheets[i].a;const auto& b=sheets[j].a;
        if(!sheets[i].candidate||!sheets[j].candidate||a.part!=b.part)continue;
        if(sheets[i].area*sheets[j].area>=0||std::fabs(a.x-b.x)>.25f*a.rx||
           std::fabs(a.y-b.y)>.25f*a.ry||std::fabs(a.rx-b.rx)>.3f*a.rx||
           std::fabs(a.ry-b.ry)>.3f*a.ry||std::fabs(a.z-b.z)<=a.rz+b.rz+.0005f||
           std::fabs(a.z-b.z)>.35f)continue;
        const U bits=(1u<<i)|(1u<<j);
        if(used&bits)return false;
        if(lanes==4)return false;
        chosen[lanes++]=a.z<b.z?i:j;
        used|=bits;
    }
    if(lanes<2)return false;
    std::sort(chosen,chosen+lanes,[&](U i,U j){
        const auto& a=sheets[i].a;const auto& b=sheets[j].a;
        if(a.part!=b.part)return a.part<b.part;
        if(a.x!=b.x)return a.x<b.x;
        if(a.y!=b.y)return a.y<b.y;
        return a.z<b.z;
    });
    for(U i=0;i<lanes;++i){
        const auto& q=sheets[chosen[i]];
        if(q.faces>eyeLimit)return false;
        for(U j=0;j<i;++j){
            const auto& a=q.a;const auto& b=sheets[chosen[j]].a;
            if(a.part==b.part&&std::fabs(a.x-b.x)<a.rx+b.rx&&std::fabs(a.y-b.y)<a.ry+b.ry)return false;
        }
    }
    for(U i=0;i<lanes;++i){
        const auto& q=sheets[chosen[i]];
        auto* dst=i==0?out.eyeIndices:i==1?out.otherIndices:out.extraIndices[i-2];
        if(i==0){out.anchor=q.a;out.eyeFaces=q.faces;}
        else if(i==1){out.alternate=q.a;out.otherFaces=q.faces;}
        else out.extraFaces[i-2]=q.faces;
        for(U k=0;k<3*s.faces;k+=3)if(root(ix[k])==q.id){
            std::memcpy(dst,ix+k,6);dst+=3;
        }
    }
    out.lanes=lanes;out.curved=1;out.sharedSegment=true;return true;
}
inline Selection select(const Borrowed& mesh,U lod){
    Selection result{};
    if(mesh.count>MaxLods||lod>=mesh.count)return result;
    const auto& l=mesh.lod[lod];
    if(!l.n||l.n>MaxSegments)return result;
    Anchor hints[16];U count=0,work=0;
    for(U i=0;i<l.n;++i){
        const auto& s=l.segments[i];
        // Alpha-test-only geometry is often a separate shroud, not glass.
        if(!s.alpha||s.alpha==2)continue;
        if(s.n>mesh.vcount||s.faces>mesh.icount/3)return {};
        if(s.alpha!=1||s.n>vertexLimit||s.faces>faceLimit)continue;
        work+=s.n+s.faces;
        if(work>2048)return {};
        auto a=classify(mesh,s,i);
        Selection dual;
        if(a.role==Role::None&&split_panes(mesh,s,i,dual)){
            if(result.otherFaces)return {};
            if(result.eyeFaces){
                result.alternate=dual.anchor;result.otherFaces=dual.eyeFaces;
                std::memcpy(result.otherIndices,dual.eyeIndices,6*dual.eyeFaces);
            }else{
                result.anchor=dual.anchor;result.eyeFaces=dual.eyeFaces;
                std::memcpy(result.eyeIndices,dual.eyeIndices,6*dual.eyeFaces);
            }
            a=dual.anchor;
        }
        if(a.role==Role::None){
            if(!split_axes(mesh,s,i,dual))continue;
            if(result.curved||result.rings||result.sharedSegment)return {};
            result=dual;
            continue;
        }
        if(result.sharedSegment){
            if(a.role==Role::Flat)continue; // Separate reticle decals are not competing glass.
            return {};
        }
        if(count==16)return {};
        hints[count++]=a;
        if(a.role==Role::Curved||a.role==Role::Dual)++result.curved;
        if(a.role==Role::Ring)++result.rings;
        if(a.role==Role::Flat)++result.flat;
    }
    if(result.sharedSegment)return result;
    // Coaxial two-stage optics. Order by eye-side Z, independent of slot,
    // triangle count or asset name. The current sight state chooses the stage.
    if(result.otherFaces){
        auto& a=result.anchor;auto& b=result.alternate;
        if(result.curved!=2||std::fabs(a.z-b.z)<.003f||
           std::fabs(a.x-b.x)>.4f*(std::min)(a.rx,b.rx)||
           std::fabs(a.y-b.y)>.4f*(std::min)(a.ry,b.ry))return {};
        if(b.z<a.z){
            std::swap(a,b);std::swap(result.eyeFaces,result.otherFaces);
            std::swap(result.eyeIndices,result.otherIndices);
        }
        result.curved=1;return result;
    }
    // Two separate material draws may form the two faces of one optic.
    // Select the eye side by local depth, never by draw order. Coincident
    // copies, separate sights and different moving parts stay ambiguous.
    if(count==2&&(result.flat==2||result.curved==2)&&!result.eyeFaces){
        const auto& front=hints[hints[0].z<hints[1].z?0:1];
        const auto& rear=hints[hints[0].z<hints[1].z?1:0];
        const float gap=rear.z-rear.rz-front.z-front.rz;
        if(front.part==rear.part&&gap>.0005f&&gap<.35f&&
           std::fabs(front.x-rear.x)<.15f*front.rx&&std::fabs(front.y-rear.y)<.15f*front.ry&&
           std::fabs(front.rx-rear.rx)<.25f*front.rx&&std::fabs(front.ry-rear.ry)<.25f*front.ry){
            result.anchor=front;result.anchor.paired=true;result.anchor.matchedFaces=true;
            result.flat=front.role==Role::Flat;result.curved=front.role==Role::Curved;
            return result;
        }
    }
    if(!result.curved&&!result.rings&&result.flat>=2&&result.flat<=4){
        result.guideCount=result.flat;
        for(U i=0;i<result.flat;++i)result.guides[i]=hints[i];
    }
    if(!count||result.curved>1||(!result.curved&&result.rings>1)||
       (!result.curved&&!result.rings&&result.flat!=1))return result;
    const bool pane=result.flat==1&&std::any_of(hints,hints+count,[](const Anchor& a){return a.filled;});
    const auto best=result.eyeFaces?Role::Dual:result.curved?Role::Curved:pane?Role::Flat:result.rings?Role::Ring:Role::Flat;
    for(U i=0;i<count;++i)if(hints[i].role==best)result.anchor=hints[i];
    auto& a=result.anchor;
    for(U i=0;i<count;++i){
        const auto& b=hints[i];if(b.slot==a.slot)continue;
        if(b.part!=a.part||std::fabs(a.x-b.x)>.25f*a.rx||std::fabs(a.y-b.y)>.25f*a.ry||
           std::fabs(a.z-b.z)>.35f){
            if(result.curved==1||result.eyeFaces)continue; // Unrelated flat details do not cancel a unique glass.
            a={};break;
        }
        a.paired=true;
    }
    return result;
}
struct Screen {
    float x=0,y=0,left=0,top=0,right=0,bottom=0;
    bool valid=false;
};
// Current camera-space transform, NOT the idle classification's .87 slopes.
inline Screen project(const Anchor& a,const Matrix& matrix,float sx,float sy,float nearZ,U w,U h){
    if(a.role==Role::None||!w||!h||w>16384||h>16384||!(sx>0&&sy>0&&nearZ>0))return {};
    Screen out{};
    const bool hole=a.role==Role::Tube||a.role==Role::Ring;
    out.left=float(w);out.top=float(h);
    for(unsigned i=0;i<=8;++i){
        const bool center=i==8;
        const auto p=bf2oe_sight::detail::project({a.x+(center?0:(i&1?a.rx:-a.rx)),
            a.y+(center?0:(i&2?a.ry:-a.ry)),a.z+(center?0:(i&4?a.rz:-a.rz)),a.part},matrix);
        if(!(p.z>nearZ&&p.z<10000))return {};
        const float x=w*.5f*(1+sx*p.x/p.z),y=h*.5f*(1-sy*p.y/p.z);
        // A projected tube corner can leave the viewport while the actual
        // aperture remains completely visible. Only the seed must be on screen.
        if(!std::isfinite(x)||!std::isfinite(y))return {};
        if((center||!hole)&&!(x>=1&&x<w-1&&y>=1&&y<h-1))return {};
        if(center){out.x=x;out.y=y;}
        out.left=(std::min)(out.left,x);out.right=(std::max)(out.right,x);
        out.top=(std::min)(out.top,y);out.bottom=(std::max)(out.bottom,y);
    }
    out.valid=hole||(out.right-out.left>=4&&out.bottom-out.top>=4);
    return out;
}
}
