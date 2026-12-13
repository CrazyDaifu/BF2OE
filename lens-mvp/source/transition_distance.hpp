#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

// Portable source-space model. Does not admit regions or touch native rendering.
namespace bf2oe_transition {
struct Bounds { int x0=0,y0=0,x1=0,y1=0; };
struct Pixel { bool nominal=false,safe=false; };
struct Image { Bounds bounds; unsigned width=0,height=0;std::vector<uint32_t> rgba;const char* reason="distance_not_built";bool valid=false; };
// D2 uses a 3-4 chamfer approximation, not exact Euclidean EDT.
// On the unobstructed regular grid its distance/Euclidean ratio is bounded
// by 4/(3*sqrt(2)) .. sqrt(10)/3 for nonzero distances. Boundary seeds stay0.
// Caller supplies final output-coordinate support, after scale/divisor/clip.
// safe=false marks any float-floor ambiguity: weight stays zero, mask unchanged.
template<class Sample> Image build(Bounds candidate,unsigned percent,Sample sample){
    Image result;if(!percent){result.reason="distance_disabled";return result;}
    if(percent>100||candidate.x0<0||candidate.y0<0||candidate.x1<=candidate.x0||candidate.y1<=candidate.y0||
       uint64_t(candidate.x1-candidate.x0)*(candidate.y1-candidate.y0)>4194304u){result.reason="distance_invalid_bounds";return result;}
    const int cw=candidate.x1-candidate.x0,ch=candidate.y1-candidate.y0;
    std::vector<uint8_t> support(size_t(cw)*ch,0);Bounds actual{candidate.x1,candidate.y1,candidate.x0,candidate.y0};
    for(int y=0;y<ch;++y)for(int x=0;x<cw;++x){const Pixel p=sample(x+candidate.x0,y+candidate.y0);
        if(!p.nominal)continue;
        support[size_t(y)*cw+x]=p.safe?1:2;
        actual.x0=(std::min)(actual.x0,x+candidate.x0);actual.y0=(std::min)(actual.y0,y+candidate.y0);
        actual.x1=(std::max)(actual.x1,x+candidate.x0+1);actual.y1=(std::max)(actual.y1,y+candidate.y0+1);}
    if(actual.x0>=actual.x1||actual.y0>=actual.y1){result.reason="distance_empty_support";return result;}
    const int w=actual.x1-actual.x0,h=actual.y1-actual.y0;
    // One transparent texel guard on each side, addressed at original pixel centers.
    result.bounds={actual.x0-1,actual.y0-1,actual.x1+1,actual.y1+1};result.width=unsigned(w+2);result.height=unsigned(h+2);
    const auto at=[&](int x,int y)->uint8_t {if(x<actual.x0||x>=actual.x1||y<actual.y0||y>=actual.y1)return 0;return support[size_t(y-candidate.y0)*cw+x-candidate.x0];};
    const uint32_t inf=0x3fffffffu;std::vector<uint32_t> dist(size_t(w)*h,0);
    for(int y=0;y<h;++y)for(int x=0;x<w;++x){const int px=x+actual.x0,py=y+actual.y0;
        if(at(px,py)==1&&at(px-1,py)==1&&at(px+1,py)==1&&at(px,py-1)==1&&at(px,py+1)==1)dist[size_t(y)*w+x]=inf;}
    // Unobstructed 8-neighbour chamfer metric: axial cost3, diagonal cost4.
    // Every OFF/unsafe/boundary pixel is a seed; this is NOT geodesic distance.
    for(int y=0;y<h;++y)for(int x=0;x<w;++x){auto& q=dist[size_t(y)*w+x];
        if(x)q=(std::min)(q,dist[size_t(y)*w+x-1]+3);
        if(y){q=(std::min)(q,dist[size_t(y-1)*w+x]+3);if(x)q=(std::min)(q,dist[size_t(y-1)*w+x-1]+4);if(x+1<w)q=(std::min)(q,dist[size_t(y-1)*w+x+1]+4);}}
    for(int y=h-1;y>=0;--y)for(int x=w-1;x>=0;--x){auto& q=dist[size_t(y)*w+x];
        if(x+1<w)q=(std::min)(q,dist[size_t(y)*w+x+1]+3);
        if(y+1<h){q=(std::min)(q,dist[size_t(y+1)*w+x]+3);if(x)q=(std::min)(q,dist[size_t(y+1)*w+x-1]+4);if(x+1<w)q=(std::min)(q,dist[size_t(y+1)*w+x+1]+4);}}
    const double band=double((std::min)(w,h))*.5*percent/100.0;result.rgba.assign(size_t(result.width)*result.height,0);
    const uint32_t saturateAt=uint32_t(std::ceil(band*3));std::vector<uint32_t> curve(size_t(saturateAt)+1);
    for(uint32_t i=0;i<=saturateAt;++i){const double t=(std::min)(1.0,double(i)/(3*band));curve[i]=uint32_t(std::floor(255*t*t*(3-2*t)+.5));}
    for(int y=0;y<h;++y)for(int x=0;x<w;++x){if(!at(x+actual.x0,y+actual.y0))continue;
        result.rgba[size_t(y+1)*result.width+x+1]=0xff000000u;
        if(at(x+actual.x0,y+actual.y0)!=1)continue;
        const uint32_t q=curve[(std::min)(saturateAt,dist[size_t(y)*w+x])];
        result.rgba[size_t(y+1)*result.width+x+1]=0xff000000u|(q<<16);}
    result.valid=true;result.reason="distance_final_support_ready";return result;
}
inline double cross(double ax,double ay,double bx,double by){return ax*by-ay*bx;}
inline double first_root(double a,double b){
    if(std::fabs(a)<1e-14)return b<0?-1.0/b:1.0;
    const double disc=b*b-4*a;if(disc<0)return 1.0;
    const double q=-.5*(b+std::copysign(std::sqrt(disc),b));
    const double r0=q/a,r1=q!=0?1.0/q:1.0;
    double result=1.0;if(r0>0)result=(std::min)(result,r0);if(r1>0)result=(std::min)(result,r1);return result;
}
inline double mapping_limit(const Image& image,float cx,float cy){
    double limit=1.0;const unsigned w=image.width,h=image.height;
    auto triangle=[&](unsigned ax,unsigned ay,unsigned bx,unsigned by,unsigned dx,unsigned dy,bool second){
        const auto pa=image.rgba[size_t(ay)*w+ax],pb=image.rgba[size_t(by)*w+bx],pd=image.rgba[size_t(dy)*w+dx];
        if(!(pa>>24)||!(pb>>24)||!(pd>>24))return;
        const unsigned ia=(pa>>16)&255,ib=(pb>>16)&255,id=(pd>>16)&255;
        // Equal weights are a positive uniform scale, for every admitted ratio.
        if(ia==ib&&ia==id)return;
        const double wa=ia/255.0,wb=ib/255.0,wd=id/255.0,db=wb-wa,dd=wd-wa;
        const double rx=double(ax)+image.bounds.x0-cx,ry=double(ay)+image.bounds.y0-cy;
        const double rCrossV=second?rx+ry:rx,uCrossR=second?-rx:ry;
        const double a=wb*wd+wb*dd*uCrossR+db*wd*rCrossV;
        const double b=-(wb+wd)-db*rCrossV-dd*uCrossR;
        // Exact minimum of this quadratic on the relevant prefix; if strictly
        // positive no root can reduce the cached safe interval. No sqrt needed.
        const double end=(std::min)(.75,limit);
        double minimum=(std::min)(1.0,1.0+b*end+a*end*end);
        if(a>0){const double vertex=-b/(2*a);if(vertex>0&&vertex<end)minimum=(std::min)(minimum,1.0+b*vertex+a*vertex*vertex);}
        if(minimum>1e-7)return;
        limit=(std::min)(limit,first_root(a,b));
    };
    for(unsigned y=0;y+1<h;++y)for(unsigned x=0;x+1<w;++x){
        const size_t index=size_t(y)*w+x;const auto q=image.rgba[index];
        if(q==image.rgba[index+1]&&q==image.rgba[index+w]&&q==image.rgba[index+w+1])continue;
        triangle(x,y,x+1,y,x,y+1,false);triangle(x+1,y,x+1,y+1,x,y+1,true);}
    return (std::max)(0.0,limit-1e-6);
}
}
