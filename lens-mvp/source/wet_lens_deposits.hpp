#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace bf2oe_underwater::deposits {
constexpr unsigned Size=256;

// Store the three optical responses in A8R8G8B8: absorption, veil and scatter.
struct Pixel {std::uint8_t scatter,veil,absorption,unused;};
static_assert(sizeof(Pixel)==4,"D3D9 deposit pixel layout");

enum class Shape {Smear,Mottle,Polygon};
struct Stamp {
    float x,y,radiusX,radiusY,angle,feather,absorption,veil,scatter;
    Shape shape;
};

class Random {
    std::uint32_t state=0x91e10da5u;
public:
    float between(float minimum,float maximum) {
        state^=state<<13;
        state^=state>>17;
        state^=state<<5;
        return minimum+(maximum-minimum)*float(state>>8)*(1.f/16777216.f);
    }
};

inline float ease(float value) {
    const float t=std::clamp(value,0.f,1.f);
    return t*t*(3.f-2.f*t);
}

inline void accumulate(std::uint8_t& channel,float amount) {
    channel+=static_cast<std::uint8_t>(float(255-channel)*amount+.5f);
}

inline void paint(std::uint8_t* pixels,unsigned pitch,const Stamp& stamp) {
    const float c=std::cos(stamp.angle),s=std::sin(stamp.angle);
    const float bound=1.24f*std::max(stamp.radiusX,stamp.radiusY);
    const int left=int(std::floor(stamp.x-bound)),right=int(std::ceil(stamp.x+bound));
    const int top=int(std::floor(stamp.y-bound)),bottom=int(std::ceil(stamp.y+bound));
    for(int y=top;y<=bottom;++y){
        auto* row=reinterpret_cast<Pixel*>(pixels+(unsigned(y)&(Size-1))*pitch);
        const float dy=float(y)+.5f-stamp.y;
        for(int x=left;x<=right;++x){
            const float dx=float(x)+.5f-stamp.x;
            const float u=(c*dx+s*dy)/stamp.radiusX;
            const float v=(c*dy-s*dx)/stamp.radiusY;
            float distance=u*u+v*v;
            if(distance>1.54f)continue;
            if(stamp.shape==Shape::Polygon){
                const float facet=std::max(std::abs(u),.50f*std::abs(u)+.866f*std::abs(v));
                distance=.35f*distance+.65f*facet*facet;
            }else if(stamp.shape==Shape::Mottle){
                distance+=.16f*u*(u-v)+.18f*v*(v*v-.50f);
            }else{
                distance+=.38f*u*v*v;
            }
            const float mask=1.f-ease((distance-stamp.feather)/(1.f-stamp.feather));
            if(mask<=0.f)continue;
            auto& pixel=row[unsigned(x)&(Size-1)];
            accumulate(pixel.absorption,stamp.absorption*mask*(.86f+.14f*mask));
            accumulate(pixel.veil,stamp.veil*mask);
            const float rim=4.f*mask*(1.f-mask)*std::clamp(.75f-.36f*v,0.f,1.f);
            accumulate(pixel.scatter,stamp.scatter*(.45f*mask+.55f*rim));
        }
    }
}

inline void fill(void* destination,unsigned pitch) {
    auto* pixels=static_cast<std::uint8_t*>(destination);
    for(unsigned y=0;y<Size;++y)std::memset(pixels+y*pitch,0,Size*sizeof(Pixel));
    Random random;
    constexpr float Tau=6.2831853072f;
    // Each plate has a few diffuse smears, mixed beads and irregular islands,
    // and fine specks. The islands leave negative space between clusters.
    constexpr float centers[][3]={{21.f,51.f,33.f},{177.f,43.f,23.f},
                                  {86.f,143.f,29.f},{210.f,179.f,35.f},
                                  {37.f,230.f,17.f}};
    for(const auto& cluster:centers){
        paint(pixels,pitch,{cluster[0],cluster[1],random.between(18.f,43.f),
            random.between(5.f,15.f),random.between(0.f,Tau),.12f,
            random.between(.10f,.22f),random.between(.18f,.40f),.11f,Shape::Smear});
        for(unsigned i=0;i<15;++i){
            const float bearing=random.between(0.f,Tau);
            const float spread=std::sqrt(random.between(0.f,1.f))*cluster[2];
            const float size=random.between(1.1f,i<4?12.f:5.6f);
            const bool bokeh=i%4==1;
            paint(pixels,pitch,{cluster[0]+spread*std::cos(bearing),cluster[1]+spread*std::sin(bearing),
                size,size*random.between(.55f,1.20f),random.between(0.f,Tau),
                random.between(.20f,bokeh?.73f:.51f),random.between(.13f,bokeh?.33f:.68f),
                random.between(.06f,.33f),random.between(.13f,bokeh?.77f:.36f),
                bokeh?Shape::Polygon:Shape::Mottle});
        }
    }
    for(unsigned i=0;i<25;++i){
        const float size=random.between(1.45f,i<5?12.5f:6.0f);
        paint(pixels,pitch,{random.between(0.f,Size),random.between(0.f,Size),size,
            size*random.between(.72f,1.21f),random.between(0.f,Tau),random.between(.14f,.63f),
            random.between(.07f,.50f),random.between(.06f,.31f),random.between(.14f,.68f),
            i%3==0?Shape::Polygon:Shape::Mottle});
    }
    for(unsigned i=0;i<144;++i){
        const float size=random.between(.47f,1.27f);
        paint(pixels,pitch,{random.between(0.f,Size),random.between(0.f,Size),size,
            size*random.between(.63f,1.23f),random.between(0.f,Tau),.26f,
            random.between(.02f,.21f),.05f,random.between(.16f,.53f),Shape::Mottle});
    }
}
} // namespace bf2oe_underwater::deposits
