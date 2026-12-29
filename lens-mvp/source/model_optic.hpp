#pragma once
#include "sight_probe_core.hpp"
#include "model_optic_limits.hpp"
#include <algorithm>
#include <memory>
#include <new>
#include <type_traits>

// A compact local-space anchor, never a color mask or an ADS authorization.
// Use only referenced vertices. Materials can share a vertex allocation.
namespace bf2oe_model {
using namespace bf2oe_sight;
enum class Role : U { None, Flat, Ring, Curved, Tube, Dual };
struct Anchor {
    Role role=Role::None;
    U part=0,slot=0,base=0,vertices=0,faces=0;
    float x=0,y=0,z=0,rx=0,ry=0,rz=0;
    bool paired=false,matchedFaces=false,filled=false,rectangular=false;
    float quality=0,axisX=0,axisY=0,tiltX=0,tiltY=0; // local optical center relative to the bounds
};
struct Point { float x,y,z; };
inline float cross(Point a,Point b,Point c){
    return (b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);
}
// Upload only. Count coverage of an entire normalized window, not a
// prescribed outline. Multiple triangles hitting a cell cast a single vote.
// This footprint never becomes a render mask.
struct Footprint {
    U rows[9]{};
    float area=0,mx=0,my=0;
    float z[5]{}; // center, opposing pairs for removing planar tilt
    U samples=0;
    void triangle(Point a,Point b,Point c){
        const float det=cross(a,b,c);
        if(std::fabs(det)<1.e-7f)return;
        const float mass=.5f*std::fabs(det);
        area+=mass;mx+=mass*(a.x+b.x+c.x);my+=mass*(a.y+b.y+c.y);
        constexpr float step=.24f;
        const auto first=[](float v){return (std::max)(0,int(4.9999f+v/.24f));};
        const auto last=[](float v){return (std::min)(8,int(4.0001f+v/.24f));};
        int l=first((std::min)({a.x,b.x,c.x})),r=last((std::max)({a.x,b.x,c.x}));
        if(l>r)return;
        int top=first((std::min)({a.y,b.y,c.y})),bottom=last((std::max)({a.y,b.y,c.y}));
        const float sign=det<0?-1.f:1.f;
        for(int y=top;y<=bottom;++y)for(int x=l;x<=r;++x){
            const U bit=1u<<x;
            if(rows[y]&bit)continue;
            Point p{(x-4)*step,(y-4)*step,0};
            const float u=cross(b,c,p),v=cross(c,a,p),w=det-u-v;
            if(sign*u< -1.e-6f||sign*v< -1.e-6f||sign*w< -1.e-6f)continue;
            rows[y]|=bit;
            int k=y==4?(x==4?0:x==2?1:x==6?2:-1):x==4?(y==2?3:y==6?4:-1):-1;
            if(k>=0){
                samples|=1u<<k;
                z[k]=a.z+((b.z-a.z)*v+(c.z-a.z)*w)/det;
            }
        }
    }
    static U bits(U x){
        x-=((x>>1)&0x55555555u);
        x=(x&0x33333333u)+((x>>2)&0x33333333u);
        return (((x+(x>>4))&0x0f0f0f0fu)*0x01010101u)>>24;
    }
    float bow()const{
        float bend=0;
        if((samples&7)==7)bend=std::fabs(z[0]-.5f*(z[1]+z[2]));
        if((samples&25)==25)bend=(std::max)(bend,std::fabs(z[0]-.5f*(z[3]+z[4])));
        return bend;
    }
};

// Reject partial duplicate sets instead of letting overlapping shrouds
// artificially increase the fill score. Only small double-sided sheets
// need the additional canonicalization, never the common single layer.
inline bool paired_triangles(const Segment& s,const Point* v,const bool* seen,const uint16_t* indices){
    if(s.faces>128||s.faces%2||s.n>vertexLimit)return false;
    // Hard normals or UV seams may give the back face separate
    // indices. Compare actual XYZ, including local depth.
    uint16_t canonical[vertexLimit];
    for(U i=0;i<s.n;++i)if(seen[i]){
        canonical[i]=uint16_t(i);
        for(U j=0;j<i;++j)if(seen[j]&&v[i].x==v[j].x&&v[i].y==v[j].y&&v[i].z==v[j].z){
            canonical[i]=uint16_t(j);break;
        }
    }
    uint64_t keys[128];
    for(U i=0;i<s.faces;++i){
        U x=canonical[indices[3*i]],y=canonical[indices[3*i+1]],z=canonical[indices[3*i+2]];
        if(y<x)std::swap(x,y);
        if(z<y)std::swap(y,z);
        if(y<x)std::swap(x,y);
        keys[i]=x|(uint64_t(y)<<16)|(uint64_t(z)<<32);
    }
    std::sort(keys,keys+s.faces);
    for(U i=0;i<s.faces;i+=2)if(keys[i]!=keys[i+1]||(i&&keys[i]==keys[i-1])){
        return false;
    }
    return true;
}
template<U MaxV=vertexLimit,U MaxF=faceLimit>
inline Anchor classify(const Borrowed& mesh,const Segment& s,U slot,const uint16_t* subset=nullptr){
    if(!mesh.vb||!mesh.ib||mesh.stride!=48||s.alpha!=1||s.n<4||s.n>MaxV||
       s.faces<2||s.faces>MaxF||mesh.vcount>2000000||mesh.icount>10000000||
       s.first>mesh.vcount||s.n>mesh.vcount-s.first||s.index>mesh.icount||
       s.faces>(mesh.icount-s.index)/3)return {};
    // Upload is called from the game thread. Never place the dense
    // workspace on its stack. Allocation failure skips only this candidate.
    constexpr bool dense=MaxV>vertexLimit||MaxF>faceLimit;
    struct Scratch {uint16_t ix[MaxF*3];Point points[MaxV];bool used[MaxV];};
    std::unique_ptr<Scratch> large;
    typename std::conditional<dense,Byte,Scratch>::type local;
    Scratch* storage;
    if constexpr(dense){
        large.reset(new(std::nothrow) Scratch);
        if(!large)return {};
        storage=large.get();
    }else storage=&local;
    auto* indices=storage->ix;
    auto* v=storage->points;
    auto* seen=storage->used;
    std::fill_n(seen,s.n,false);
    if(subset)std::memcpy(indices,subset,s.faces*6);
    else std::memcpy(indices,mesh.ib+size_t(s.index)*2,s.faces*6);
    Point lo{100,100,100},hi{-100,-100,-100};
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
    if(shortRadius<.002f||longRadius>.095f||a.rz>shortRadius*.22f)return {};
    Point tip{};float farthest=0;
    for(U i=0;i<s.n;++i)if(seen[i]){
        v[i].x=(v[i].x-a.x)/a.rx;
        v[i].y=(v[i].y-a.y)/a.ry;
        const float r=v[i].x*v[i].x+v[i].y*v[i].y;
        if(r>farthest){tip=v[i];farthest=r;}
    }
    Footprint grid;
    for(U i=0;i<s.faces*3;i+=3)
        grid.triangle(v[indices[i]],v[indices[i+1]],v[indices[i+2]]);
    if(!(grid.area>0&&grid.area<=8.02f))return {};
    const float aspect=longRadius/shortRadius;
    U core=0,total=0;
    for(U y=0;y<9;++y){
        total+=Footprint::bits(grid.rows[y]);
        if(y>=2&&y<=6)core+=Footprint::bits(grid.rows[y]&0x7cu);
    }
    const U corners=Footprint::bits(grid.rows[0]&257)+Footprint::bits(grid.rows[8]&257);
    // An open center is never a filled surface. An annulus may guide a
    // depth search, but always needs independent closure at render time.
    if(!(grid.samples&1)){
        if(!dense&&!corners&&core<=12&&total-core>=12&&aspect<=3.f){
            a.role=Role::Ring;return a;
        }
        return {};
    }
    const bool doubled=grid.area>4.01f;
    const bool layered=a.rz>=shortRadius*.012f;
    // Distinct front/back surfaces project onto the same pixels. A
    // coplanar overlap still has to prove exact paired triangles.
    if(doubled&&!layered&&!paired_triangles(s,v,seen,indices))return {};
    const float fill=grid.area*(doubled?.125f:.25f);
    // Missing a rim sector reduces confidence rather than vetoing the
    // entire sight. Slender bands need independent optical corroboration.
    const float interior=core/25.f;
    const float perimeter=(std::min)(1.f,(total-core)/30.f);
    const float density=(std::min)(1.f,fill/.78f);
    const U diagonals=Footprint::bits((grid.rows[1]|grid.rows[2])&0x82u)+
        Footprint::bits((grid.rows[6]|grid.rows[7])&0x82u);
    const float stretch=(std::max)(0.f,aspect-1.6f);
    a.quality=.44f*interior+.26f*perimeter+.30f*density-.09f*stretch-.12f*(1-diagonals*.25f);
    if(a.quality<.74f||fill<.50f)return {};
    a.axisX=grid.mx*a.rx/(3*grid.area);
    a.axisY=grid.my*a.ry/(3*grid.area);
    if(!doubled&&(grid.samples&31)==31){
        a.tiltX=(grid.z[2]-grid.z[1])/(.96f*a.rx);
        a.tiltY=(grid.z[4]-grid.z[3])/(.96f*a.ry);
    }
    const float bend=doubled?0:grid.bow()/shortRadius;
    // The four extreme points of a rotated decal enclose its entire
    // projected area regardless of tessellation. Test both half diagonals
    // in normalized space so a rotated rectangle cannot mimic a round rim.
    bool rectangle=corners==4;
    if(!rectangle&&corners<=1){
        float halfArea=0;
        for(U i=0;i<s.n;++i)if(seen[i])
            halfArea=(std::max)(halfArea,std::fabs(tip.x*v[i].y-tip.y*v[i].x));
        rectangle=std::fabs(.5f*halfArea-fill)<.002f*fill;
    }
    // A rounded brow above two square lower corners is also a contour
    // when two separated glass layers independently cover the interior.
    const bool contoured=(!rectangle&&corners<=1)||(corners==2&&doubled&&layered&&fill<.96f);
    // An exactly flat, rectangular cover can be a HUD or a glass plane.
    // It only supplies a guide unless a second optical surface proves it.
    if(contoured&&layered)a.role=Role::Curved;
    else{
        a.role=Role::Flat;
        a.filled=contoured;
        a.rectangular=rectangle&&bend>.0005f;
    }
    if(dense&&!contoured)return {};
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
    // Ambiguous surfaces retain their own geometry confidence and draw
    // attribution. Weak overlays can only guide the depth search.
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
// Upload only. Curved glass can overlap the next layer in Z even when
// their optical centers are distinct. Require a compact stack of complete
// sheets on one part. Never grow the mask by unioning projected outlines.
inline const Anchor* coaxial_eye(const Anchor* layers,U count){
    if(count<2||count>4)return nullptr;
    const Anchor* eye=layers;
    for(U i=0;i<count;++i){
        const auto& a=layers[i];
        if(a.role!=Role::Curved&&!(a.role==Role::Flat&&a.filled))return nullptr;
        if(a.z<eye->z)eye=&a;
        for(U j=0;j<i;++j){
            const auto& b=layers[j];
            const float rx=(std::min)(a.rx,b.rx),ry=(std::min)(a.ry,b.ry);
            const float gap=std::fabs(a.z-b.z);
            if(a.part!=b.part||gap<=.0005f||gap>(std::min)(rx,ry)||
               std::fabs(a.rx-b.rx)>.15f*rx||std::fabs(a.ry-b.ry)>.15f*ry||
               std::fabs((a.x+a.axisX)-(b.x+b.axisX))>.10f*rx||
               std::fabs((a.y+a.axisY)-(b.y+b.axisY))>.10f*ry||
               std::fabs(a.tiltX-b.tiltX)>.10f||std::fabs(a.tiltY-b.tiltY)>.10f)return nullptr;
        }
    }
    return eye;
}
inline Selection select(const Borrowed& mesh,U lod){
    Selection result{};
    if(mesh.count>MaxLods||lod>=mesh.count)return result;
    const auto& l=mesh.lod[lod];
    if(!l.n||l.n>MaxSegments)return result;
    Anchor hints[16];U count=0,work=0,denseWork=0;
    for(U i=0;i<l.n;++i){
        const auto& s=l.segments[i];
        // Alpha-test-only geometry is often a separate shroud, not glass.
        if(!s.alpha||s.alpha==2)continue;
        if(s.n>mesh.vcount||s.faces>mesh.icount/3)return {};
        if(s.alpha!=1)continue;
        if(s.n>vertexLimit||s.faces>faceLimit){
            if(s.n>denseVertices||s.faces>denseFaces||s.n+s.faces>denseBudget-denseWork)continue;
            denseWork+=s.n+s.faces;
            const auto dense=classify<denseVertices,denseFaces>(mesh,s,i);
            if(dense.role!=Role::Curved&&!dense.filled)continue;
            if(count==16||result.sharedSegment)return {};
            hints[count++]=dense;
            if(dense.role==Role::Curved)++result.curved;else ++result.flat;
            continue;
        }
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
    // A single contoured sheet sharing its plane with a coaxial reticle
    // quad wins regardless of which transparent draw was scheduled first.
    if(count==2&&result.flat==2&&hints[0].filled!=hints[1].filled){
        const auto& a=hints[hints[0].filled?0:1];
        const auto& b=hints[hints[0].filled?1:0];
        if(b.faces==2&&a.part==b.part&&std::fabs(a.z-b.z)<.0005f&&
           std::fabs(a.x-b.x)<.15f*a.rx&&std::fabs(a.y-b.y)<.15f*a.ry){
            result.anchor=a;result.flat=1;return result;
        }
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
    if(!result.eyeFaces&&!result.rings&&(result.curved>1||(!result.curved&&count>2))){
        if(const auto* eye=coaxial_eye(hints,count)){
            result.anchor=*eye;result.anchor.paired=result.anchor.matchedFaces=true;
            result.curved=eye->role==Role::Curved;result.flat=eye->role==Role::Flat;
            return result;
        }
    }
    // Distinct glass materials can belong to different axes. Keep their
    // proven slots instead of guessing the sight from alpha draw order.
    if(!result.eyeFaces&&count>=2&&count<=4&&!result.rings){
        const auto sheet=[](const Anchor& a){return a.filled||a.role==Role::Curved;};
        const auto confirmed=std::count_if(hints,hints+count,sheet);
        bool overlap=false;
        for(U i=0;i<count;++i)for(U j=0;j<i;++j){
            const auto& a=hints[i];const auto& b=hints[j];
            if(sheet(a)&&sheet(b)&&a.part==b.part&&std::fabs(a.x-b.x)<a.rx+b.rx&&
               std::fabs(a.y-b.y)<a.ry+b.ry)overlap=true;
        }
        if(!result.curved||(confirmed>=2&&!overlap)){
            for(U i=0;i<count;++i){
                auto pane=hints[i];
                pane.filled=sheet(pane)&&!overlap;
                pane.role=Role::Flat;
                result.guides[result.guideCount++]=pane;
            }
            result.curved=0;result.flat=count;
        }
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
    float facing=1;
};
// Current camera-space transform, NOT the idle classification's .87 slopes.
inline Screen project(const Anchor& a,const Matrix& matrix,float sx,float sy,float nearZ,U w,U h){
    if(a.role==Role::None||!w||!h||w>16384||h>16384||!(sx>0&&sy>0&&nearZ>0))return {};
    Screen out{};
    const bool hole=a.role==Role::Tube||a.role==Role::Ring;
    // Only optical sheets have a measured centroid and surface normal.
    // Project the centroid for guidance, retaining the true eight corners.
    // Only guides use a fitted center. Direct sheets are rasterized by the
    // original vertex program, and retain their authored anchor for depth.
    const bool measured=a.role==Role::Flat&&a.quality>0;
    if(measured){
        const float x=matrix.a[0][2],y=matrix.a[1][2],z=matrix.a[2][2];
        const float dot=z-a.tiltX*x-a.tiltY*y;
        const float norm=(1+a.tiltX*a.tiltX+a.tiltY*a.tiltY)*(x*x+y*y+z*z);
        if(norm>1.e-8f)out.facing=(std::min)(1.f,dot*dot/norm);
    }
    out.left=float(w);out.top=float(h);
    for(unsigned i=0;i<=8;++i){
        const bool center=i==8;
        const auto p=bf2oe_sight::detail::project({a.x+(center?(measured?a.axisX:0):(i&1?a.rx:-a.rx)),
            a.y+(center?(measured?a.axisY:0):(i&2?a.ry:-a.ry)),a.z+(center?0:(i&4?a.rz:-a.rz)),a.part},matrix);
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
