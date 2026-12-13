#pragma once
// Offline prototype. Inputs are copies from a single world, never borrowed engine pointers.
namespace SmokeOcclusion {
using Id = unsigned;
struct Vec { float x,y,z; };
struct Settings {
    bool enabled=false;
    Id radius=200, delayMs=1000, leadMs=1000, minMs=4000, minAxisMm=3000;
};
struct Profile { Id ms; Vec size, offset; Id primary; };
struct Layer {
    float emit, delay, ttl, variation, frequency, size;
    Vec radius, position;
    bool looping, namedSmoke;
    Id particleTemplate;
};
inline bool equalName(const char* a, const char* b) {
    if(!a || !b || !*a) return false;
    while(*a && *b) {
        char x=*a++, y=*b++;
        if(x>='A' && x<='Z') x+=32;
        if(y>='A' && y<='Z') y+=32;
        if(x!=y) return false;
    }
    return *a==*b;
}
inline bool valid(Vec v) {
    return v.x>=-100000 && v.x<=100000 && v.y>=-100000 && v.y<=100000 &&
           v.z>=-100000 && v.z<=100000;
}
inline float smaller(float a,float b){return a<b?a:b;}
inline float larger(float a,float b){return a>b?a:b;}
inline float extent(float base,float size,float radius) {
    return base*(size/8.f)+larger(0.f,radius-.2f);
}
inline bool fits(Vec v,Id mm) {
    const float min=float(mm)/1000.f;
    return v.x>=min && v.y>=min && v.z>=min && v.x<=200 && v.y<=200 && v.z<=200;
}
// Layers must be unambiguous standard Sprite systems, excluding sound.
// Caller projects each emitter radius into effect axes and supplies its signed offset.
inline bool estimate(const Layer* layers,Id count,const Settings& cfg,bool calibrated,Profile& out) {
    if(!layers || !count || count>64) return false;
    float end=0,longest=0,namedLongest=0;
    for(Id i=0;i<count;++i) {
        const Layer& l=layers[i];
        if(l.looping || !(l.emit>=0 && l.delay>=0 && l.ttl>0 && l.variation>=0 &&
           l.frequency>=0 && l.frequency<=1e9f && (l.emit>0 || l.frequency==0) &&
           l.size>0 && l.size<=100 && l.radius.x>=0 && l.radius.y>=0 && l.radius.z>=0)
           || !valid(l.radius) || !valid(l.position)) return false;
        end=larger(end,l.emit+l.delay+l.ttl+l.variation);
        longest=larger(longest,l.ttl);
        if(l.namedSmoke) namedLongest=larger(namedLongest,l.ttl);
    }
    if(!(end<=30)) return false;
    const Id ms=Id(int(end*1000.f+.5f));
    if(ms<=cfg.minMs || cfg.delayMs>=ms || cfg.leadMs>=ms-cfg.delayMs) return false;
    const float threshold=larger(.5f,.25f*(namedLongest?namedLongest:longest));
    Vec lo={101,101,101},hi={-101,-101,-101};
    const Layer* primary=nullptr;
    for(Id i=0;i<count;++i) {
        const Layer& l=layers[i];
        if((namedLongest && !l.namedSmoke) || l.ttl<threshold) continue;
        if(!primary || l.ttl>primary->ttl || (l.ttl==primary->ttl && l.size>primary->size))
            primary=&l;
        Vec p=l.position;
        Vec e={extent(6.5f,l.size,l.radius.x),extent(6.75f,l.size,l.radius.y),
               extent(6.5f,l.size,l.radius.z)};
        lo={smaller(lo.x,p.x-e.x),smaller(lo.y,p.y-e.y),smaller(lo.z,p.z-e.z)};
        hi={larger(hi.x,p.x+e.x),larger(hi.y,p.y+e.y),larger(hi.z,p.z+e.z)};
    }
    Vec size={hi.x-lo.x,hi.y-lo.y,hi.z-lo.z};
    if(!primary || !fits(size,cfg.minAxisMm)) return false;
    Vec offset={(hi.x+lo.x)*.5f,(hi.y+lo.y)*.5f,(hi.z+lo.z)*.5f};
    if(calibrated) { // Verified stock resource profile only. A matching name is insufficient.
        size={13,13.5f,13};
        offset={0,0,0};
    }
    if(!fits(size,cfg.minAxisMm)) return false;
    out={ms,size,offset,primary->particleTemplate};
    return true;
}
} // namespace SmokeOcclusion
