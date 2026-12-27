#pragma once
#include "model_optic.hpp"

// Upload only. Locate two coaxial, inward-facing cross sections of a real
// opaque tube. The GPU must still prove every pixel of the current opening.
namespace bf2oe_model {
namespace tube {
struct Section {
    int key;
    float x0,x1,y0,y1;
    unsigned count,mask;
};
struct Vertex {float x,y,z,nx,ny,nz;};
inline bool valid(const Vertex& p){
    return std::fabs(p.x)<.07f&&p.y>.025f&&p.y<.30f&&std::fabs(p.z)<1.f&&
        std::fabs(p.nz)<.55f&&std::fabs(p.nx)<=1.01f&&std::fabs(p.ny)<=1.01f;
}
inline bool sameAxis(const Anchor& a,const Anchor& b){
    const float r=(std::min)(a.rx,b.rx);
    return a.part==b.part&&std::fabs(a.x-b.x)<.12f*r&&std::fabs(a.y-b.y)<.12f*r;
}
// A stepped bore can share a cross section with the housing. Its inner
// lip is then invisible to extrema-based section matching. Follow only
// actual inward-facing side triangles back from a complete outer section.
inline bool lip(const Borrowed& mesh,const Segment& seg,const Anchor& axis,Selection& out,bool section=false){
    struct Edge{Point a,b;uint16_t index;};
    Edge edges[eyeLimit];U count=0;
    const auto* base=mesh.vb+48*seg.first;
    const auto* index=mesh.ib+2*seg.index;
    // inspect() has already validated every index of this segment.
    for(U k=0;k<seg.faces;++k){
        uint16_t tri[3];std::memcpy(tri,index+6*k,6);
        Vertex v[3];U at=3,found=0;
        for(U j=0;j<3;++j){
            const auto* src=base+48*tri[j];
            std::memcpy(v+j,src,sizeof(Vertex));
            auto& q=v[j];
            if(src[24]!=axis.part||!valid(q))break;
            q.x-=axis.x;q.y-=axis.y;q.z-=axis.z;
            const float rr=q.x*q.x+q.y*q.y;
            if(section){
                // The two ring vertices must be an actual inner wall edge.
                // Accept the rear-facing strip only, not the coincident bevel.
                if(q.z>.000055f){at=j;++found;continue;}
                if(std::fabs(q.z)>.000055f||rr<.87f*axis.rx*axis.rx||rr>1.14f*axis.rx*axis.rx||
                   q.x*q.nx+q.y*q.ny>-.8f*axis.rx)break;
            }else{
                if(!(rr>.000016f&&rr<axis.rx*axis.rx&&q.x*q.nx+q.y*q.ny<-.86f*std::sqrt(rr)))break;
                if(std::fabs(q.z)<.000055f)at=j;
                else if(q.z>-.0005f||q.z<-.35f)break;
            }
            ++found;
        }
        if(found!=3||at==3)continue;
        U a=(at+1)%3,b=(at+2)%3;
        if(section?(std::fabs(v[a].z)>.000055f||std::fabs(v[b].z)>.000055f):
           (v[a].z>-.0005f||v[b].z>-.0005f||std::fabs(v[a].z-v[b].z)>.0001f))continue;
        Point p{v[a].x,v[a].y,v[a].z},q{v[b].x,v[b].y,v[b].z};
        if(p.x*q.y-p.y*q.x<0){std::swap(a,b);std::swap(p,q);}
        if(count==eyeLimit||p.x*q.x+p.y*q.y<=0)return false;
        edges[count++]={p,q,tri[a]};
    }
    if(count<12)return false;
    const auto same=[](Point a,Point b){
        return std::fabs(a.x-b.x)<.00001f&&std::fabs(a.y-b.y)<.00001f&&std::fabs(a.z-b.z)<.00001f;
    };
    const auto first=edges[0].a;
    const float rr=first.x*first.x+first.y*first.y;
    U crossings=0;
    for(U i=0;i<count;++i){
        const auto& edge=edges[i];
        const auto& p=edge.a;
        if(std::fabs(p.x*p.x+p.y*p.y-rr)>.12f*rr||std::fabs(p.z-first.z)>.0001f)return false;
        if(i+1<count){
            U next=i+1;
            while(next<count&&!same(edge.b,edges[next].a))++next;
            if(next==count||same(edge.b,first))return false;
            std::swap(edges[i+1],edges[next]);
        }else if(!same(edge.b,first))return false;
        if(p.y<=0&&edge.b.y>0)++crossings;
        if(cross(p,edge.b,edges[(i+1)%count].b)<=0)return false;
    }
    if(crossings!=1)return false;
    out.anchor=axis;out.anchor.rx=out.anchor.ry=std::sqrt(rr);out.anchor.z+=first.z;
    out.eyeFaces=count-2;
    for(U i=0;i<out.eyeFaces;++i){
        out.eyeIndices[3*i]=edges[0].index;
        out.eyeIndices[3*i+1]=edges[i+1].index;
        out.eyeIndices[3*i+2]=edges[i+2].index;
    }
    return true;
}
inline bool inspect(const Borrowed& source,const Segment& seg,U slot,Anchor& best,Selection* stepped=nullptr){
    constexpr unsigned Size=512;
    if(seg.n<24||seg.faces<16)return true;
    if(seg.n>32768||seg.first>source.vcount||seg.n>source.vcount-seg.first||
       seg.index>source.icount||seg.faces>(source.icount-seg.index)/3)return false;
    Section sections[Size]{};
    uint32_t used[1024]{};
    const auto* start=source.vb+size_t(seg.first)*48;
    const auto* indices=source.ib+size_t(seg.index)*2;
    for(U i=0;i<seg.faces*3;++i){
        uint16_t k;std::memcpy(&k,indices+i*2,2);
        if(k>=seg.n)return false;
        used[k/32]|=1u<<(k%32);
    }
    for(unsigned pass=0;pass<2;++pass){
        for(U j=0;j<seg.n;++j){
            if(!(used[j/32]&(1u<<(j%32))))continue;
            const auto* ptr=start+48*j;
            Vertex v;std::memcpy(&v,ptr,sizeof v);
            if(ptr[24]>=MaxParts||!valid(v))continue;
            const int key=(int(std::floor(v.z*10000.f+.5f))+10001)*16+ptr[24];
            const U hash=(U(key)*2654435761u)>>23;
            for(unsigned i=0;i<4;++i){
                auto& s=sections[(hash+i)%Size];
                if(!s.key){
                    if(!pass)s={key,v.x,v.x,v.y,v.y,1,0};
                    break;
                }
                if(s.key!=key)continue;
                if(!pass){
                    s.x0=(std::min)(s.x0,v.x);s.x1=(std::max)(s.x1,v.x);
                    s.y0=(std::min)(s.y0,v.y);s.y1=(std::max)(s.y1,v.y);
                    ++s.count;break;
                }
                if(s.count<12||s.mask==255)break;
                const float rx=(s.x1-s.x0)*.5f,ry=(s.y1-s.y0)*.5f;
                if(rx<.009f||rx>.05f||std::fabs(rx-ry)>.08f*rx)break;
                const float x=v.x-.5f*(s.x0+s.x1),y=v.y-.5f*(s.y0+s.y1);
                const float r2=x*x+y*y;
                if(r2<.87f*rx*rx||r2>1.14f*rx*rx||x*v.nx+y*v.ny>-.80f*rx)break;
                s.mask|=1u<<((x<0?4:0)|(y<0?2:0)|(std::fabs(y)>std::fabs(x)?1:0));
                break;
            }
        }
    }
    // Limit work on complex unrelated geometry. Never choose the first of
    // multiple qualifying tubes pointing through different sight centers.
    Anchor rings[32];unsigned count=0;
    for(const auto& s:sections)if(s.mask==255){
        if(count==32)return false;
        const float r=.25f*(s.x1-s.x0+s.y1-s.y0);
        Anchor a{Role::Tube,U(s.key%16),slot,seg.first,seg.n,seg.faces,
                 (s.x0+s.x1)*.5f,(s.y0+s.y1)*.5f,float(s.key/16-10001)*.0001f,r,r,0,true};
        for(unsigned i=0;i<count;++i){
            const auto& b=rings[i];
            float distance=std::fabs(a.z-b.z),radius=(std::min)(a.rx,b.rx);
            if(!sameAxis(a,b)||distance<radius*.15f||distance>radius*12.f||
               (std::max)(a.rx,b.rx)>radius*2.8f)continue;
            if(best.role!=Role::None&&!sameAxis(best,a))return false;
            const auto& eye=a.z<b.z?a:b;
            if(best.role==Role::None||eye.z<best.z)best=eye;
        }
        rings[count++]=a;
    }
    if(stepped&&count==1&&!best.paired)lip(source,seg,rings[0],*stepped);
    return true;
}
inline Selection select(const Borrowed& source,U lod,const Anchor* overlay=nullptr){
    if(!source.vb||!source.ib||source.stride!=48||source.count>MaxLods||lod>=source.count||
       source.vcount>2000000||source.icount>10000000)return {};
    const auto& layer=source.lod[lod];
    if(!layer.n||layer.n>MaxSegments)return {};
    unsigned budget=100000;
    for(U i=0;i<layer.n;++i){
        const auto& s=layer.segments[i];
        if(s.alpha){
            if(!overlay||overlay->role!=Role::Flat||overlay->slot!=i||s.alpha!=1)return {};
            continue;
        }
        if(s.n>budget||s.faces>budget-s.n)return {};
        budget-=s.n+s.faces;
    }
    Selection out{};
    for(U i=0;i<layer.n;++i)
        if(!layer.segments[i].alpha&&!inspect(source,layer.segments[i],i,out.anchor,layer.n==1?&out:nullptr))return {};
    if(overlay){
        // The flat layer is a separate draw. It can veto the association,
        // never supply a missing tube, and never enters the generated mask.
        if(!out.unique()||!sameAxis(out.anchor,*overlay)||std::fabs(out.anchor.z-overlay->z)>.35f)return {};
        // A broad HUD grid alone is not a lens. Only a certified convex
        // bore may supply its own independent cap before the reticle.
        if(overlay->vertices>=8&&overlay->faces>=8)
            lip(source,layer.segments[out.anchor.slot],out.anchor,out,true);
        out.flat=1;out.overlay=*overlay;
    }
    if(out.unique())out.rings=1;
    return out;
}
inline Selection for_lod(const Borrowed& source,U lod,bool opaque,bool normals){
    if(opaque)return normals?select(source,lod,nullptr):Selection{};
    const auto original=bf2oe_model::select(source,lod);
    if(normals&&!original.anchor.filled&&!original.anchor.paired&&original.anchor.role==Role::Flat&&original.flat==1&&!original.rings&&!original.curved){
        auto combined=select(source,lod,&original.anchor);
        if(combined.unique())return combined;
    }
    return original;
}
}
}
