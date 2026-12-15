#pragma once
// Inputs are copies from a single world, never borrowed engine pointers.
namespace SmokeOcclusion {
using Id = unsigned;
struct Vec { float x,y,z; };
struct Settings {
    bool enabled=false;
    Id radius=200, delayMs=1000, leadMs=1000, minMs=4000, minAxisMm=3000,maxMs=90000;
};
constexpr int AutoOffset=(-2147483647-1);
constexpr Id ExplicitEffect=1;
struct Options {
    Id x,y,z,life;
    int offset;
    bool manual() const {return x || life || offset!=AutoOffset;}
    bool valid() const {
        return ((!x && !y && !z) || (x && y && z && x<=200000 && y<=200000 && z<=200000)) &&
            life<=600000 && (offset==AutoOffset || (offset>=-100000 && offset<=100000));
    }
};
struct Profile { Id ms; Vec size,offset; Id primary; int vertical; Id activeMs; };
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
enum Reject { Ok,NoLayer,InvalidLayer,Looping,ShortLife,EmptyWindow,TooSmall,TooLarge,NoGrid,BadGrid,NoRenderer };
inline Reject estimate(const Layer* layers,Id count,const Settings& cfg,Options opt,Profile& out) {
    if(!opt.valid() || count>64)return InvalidLayer;
    const bool manual=opt.x && opt.life;
    if(!manual && (!layers || !count))return NoLayer;
    float longest=0,namedLongest=0;
    for(Id i=0;i<count;++i) {
        const Layer& l=layers[i];
        if(l.ttl>0 && l.ttl<=600) {
            longest=larger(longest,l.ttl);
            if(l.namedSmoke) namedLongest=larger(namedLongest,l.ttl);
        }
    }
    float end=0;
    const float threshold=larger(.5f,.25f*(namedLongest?namedLongest:longest));
    Vec lo={100001,100001,100001},hi={-100001,-100001,-100001};
    const Layer* primary=nullptr;
    for(Id i=0;i<count && !manual;++i) {
        const Layer& l=layers[i];
        if(namedLongest && !l.namedSmoke)continue;
        if(!(l.ttl>0 && l.ttl<=600))return InvalidLayer;
        if(!opt.life) {
            if(l.looping || (l.emit==0 && l.frequency>0))return Looping;
            if(!(l.emit>=0 && l.delay>=0 && l.variation>=0 && l.frequency>=0 && l.frequency<=1e9f))return InvalidLayer;
            end=larger(end,l.emit+l.delay+l.ttl+l.variation);
        }
        if(l.ttl<threshold)continue;
        if(!primary || l.ttl>primary->ttl || (l.ttl==primary->ttl && l.size>primary->size))primary=&l;
        if(opt.x)continue;
        if(!(l.size>0 && l.size<=100 && l.radius.x>=0 && l.radius.y>=0 && l.radius.z>=0)
           || !valid(l.radius) || !valid(l.position))return InvalidLayer;
        Vec p=l.position;
        Vec e={extent(6.5f,l.size,l.radius.x),extent(6.75f,l.size,l.radius.y),
               extent(6.5f,l.size,l.radius.z)};
        lo={smaller(lo.x,p.x-e.x),smaller(lo.y,p.y-e.y),smaller(lo.z,p.z-e.z)};
        hi={larger(hi.x,p.x+e.x),larger(hi.y,p.y+e.y),larger(hi.z,p.z+e.z)};
    }
    if(!manual && !primary)return NoLayer;
    // Keep the original lifetime for the minimum and end-lead checks.
    // The maximum limits active occlusion, including any time spent out of range.
    Id ms=opt.life?opt.life:Id(int(smaller(end,1000.f)*1000.f+.5f));
    if(ms<=cfg.minMs)return ShortLife;
    if(cfg.delayMs>=ms || cfg.leadMs>=ms-cfg.delayMs)return EmptyWindow;
    Vec size={hi.x-lo.x,hi.y-lo.y,hi.z-lo.z};
    Vec offset={(hi.x+lo.x)*.5f,(hi.y+lo.y)*.5f,(hi.z+lo.z)*.5f};
    if(opt.x) {
        size={float(opt.x)/1000.f,float(opt.y)/1000.f,float(opt.z)/1000.f};
        offset={0,0,0};
    }
    if(!fits(size,cfg.minAxisMm))return size.x>200||size.y>200||size.z>200?TooLarge:TooSmall;
    const Id available=ms-cfg.delayMs-cfg.leadMs;
    out={ms,size,offset,manual?ExplicitEffect:primary->particleTemplate,opt.offset,
         available<cfg.maxMs?available:cfg.maxMs};
    return Ok;
}
} // namespace SmokeOcclusion
