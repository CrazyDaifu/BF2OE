#pragma once
#include "motion_palette_history.hpp"
#include <d3d9.h>
#include <cmath>
#include <cstring>

// Numeric evidence only. A matching table cannot certify which write built it,
// or which subset of vertices survived clipping. No frame or object is retained.
namespace bf2oe_motion_palette {
struct Evidence {
    const char* status;
    unsigned latestUpdate;
    uint64_t updateQpc;
    unsigned tested, matches, tableMatches, sameSlots, serial, update, stamp;
    uint64_t qpc;
    uintptr_t lod, shader;
};
struct Part { uint32_t id; float bind[16]; };
struct Table {
    float packed[26][12];
    Part parts[26];
    uint32_t stamp;
    uintptr_t lod;
};
static_assert(sizeof(Part)==0x44,"part transform");

// Only the existing verified R6/A8 hand draw path calls this. Copy input
// while the token is live, never follow a saved pointer from an earlier draw.
inline bool readTable(uintptr_t mesh,unsigned subset,unsigned slots,Table& t){
    if(!mesh||subset>=4||!slots||slots>26)return false;
    __try {
        const auto* words=reinterpret_cast<const volatile uint32_t*>(mesh);
        t.lod=words[0x34/4];t.stamp=words[0x34c/4];
        if(!t.lod||words[0x320/4+subset]!=slots)return false;
        const auto* span=reinterpret_cast<const volatile uint32_t*>(t.lod+0x44+16*subset);
        const uintptr_t begin=span[0];
        if(!begin||span[1]<=begin||span[1]-begin!=slots*sizeof(Part))return false;
        const auto* parts=reinterpret_cast<const Part*>(begin);
        for(unsigned k=0;k<slots;++k){
            t.parts[k]=parts[k];
            if(t.parts[k].id>=70||t.parts[k].id==words[0x17c/4])return false;
            const auto* m=reinterpret_cast<const float*>(words[0x180/4+26*subset+k]);
            if(!m)return false;
            for(unsigned col=0;col<3;++col)
                for(unsigned row=0;row<4;++row)t.packed[k][4*col+row]=m[4*row+col];
        }
        return words[0x34/4]==t.lod&&words[0x34c/4]==t.stamp&&span[0]==begin&&
               span[1]==begin+slots*sizeof(Part)&&words[0x320/4+subset]==slots;
    } __except ((GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION||GetExceptionCode()==EXCEPTION_IN_PAGE_ERROR)?
                 EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH){return false;}
}

// Recognize the measured VS3 column layout. Ignore programs without CTAB,
// literal overrides in c0..77 and programs without all three relative bases.
inline bool layout(const DWORD* code,unsigned count){
    if(count<12||code[0]!=0xfffe0300u)return false;
    bool bones=false;unsigned bases=0;
    for(unsigned i=1;i<count;){
        const DWORD token=code[i++],op=token&65535u;
        if(op==0xffff)return bones&&bases==7&&i==count;
        const unsigned n=op==0xfffe?(token>>16)&32767u:(token>>24)&15u;
        if(n>count-i)return false;
        if(op==0xfffe&&n>=8&&code[i]==0x42415443u){
            const auto* tab=code+i+1;
            const unsigned size=(n-1)*4,entries=tab[3],offset=tab[4];
            if(tab[0]!=28||tab[2]!=code[0]||offset%4||offset>size||entries>(size-offset)/20)return false;
            for(unsigned k=0;k<entries;++k){
                const auto* item=tab+offset/4+k*5;
                if(item[0]>size-9||std::memcmp((const char*)tab+item[0],"MatBones",9))continue;
                if(bones||item[1]!=2||(item[2]&65535)!=78||item[3]%4||item[3]>size-16)return false;
                const auto* type=tab+item[3]/4;
                if(type[0]!=0x30003||type[1]!=0x30004||(type[2]&65535)!=26)return false;
                bones=true;
            }
        }else if(op!=0xfffe){
            if(op==81){if(!n||(code[i]&2047)<78)return false;}
            else for(unsigned j=0;j<n;++j){
                DWORD arg=code[i+j];
                if((arg&0x70003800u)==0x20002000u&&(arg&2047)<3)bases|=1u<<(arg&2047);
            }
        }
        i+=n;
    }
    return false;
}
inline bool shaderLayout(IDirect3DVertexShader9* vs){
    DWORD code[4096];UINT size=sizeof(code);
    return vs&&vs->GetFunction(code,&size)==S_OK&&size<=sizeof(code)&&size%4==0&&layout(code,size/4);
}

inline bool matches(const Part& part,const Entry& e,const float* columns){
    float h[16];std::memcpy(h,e.words[part.id],sizeof(h));
    if(h[15]!=1.f||part.bind[15]!=1.f)return false;
    for(unsigned row=0;row<4;++row)for(unsigned col=0;col<3;++col){
        double sum=0;
        for(unsigned i=0;i<4;++i)sum+=double(part.bind[row*4+i])*h[i*4+col];
        if(!(std::abs(sum-columns[col*4+row])<=0.00002))return false;
    }
    return true;
}
inline void compare(const History& history,const bf2oe_motion_schedule::Snapshot& n,
                    const Table& t,const float* device,unsigned slots,Evidence& result){
    const auto& h=n.hierarchy;
    result.status="history_gap";
    if(history.newest!=h.serial||!history.count||history.count>Capacity||!h.serial||!slots||slots>26)return;
    const auto& latest=history.entries[(h.serial-1)%Capacity];
    if(latest.pose.serial!=h.serial||latest.pose.qpcLow!=h.qpcLow||latest.pose.qpcHigh!=h.qpcHigh)return;
    for(unsigned k=0;k<slots;++k)
        if(!std::memcmp(t.packed[k],device+12*k,48))result.sameSlots|=1u<<k;
    unsigned combined=0;
    for(unsigned age=0;age<history.count&&age<h.serial;++age){
        const auto& e=history.entries[(h.serial-1-age)%Capacity];
        const auto& p=e.pose;
        if(p.serial!=h.serial-age||p.epoch!=h.epoch||p.actor!=h.actor||p.weapon!=h.weapon||
           p.context!=h.context||p.skeleton!=h.skeleton||p.palette!=h.palette||p.thread!=h.thread||
           e.mesh!=n.mesh||e.drops!=n.dropped)break;
        ++result.tested;
        const unsigned all=(1u<<slots)-1;
        unsigned hit=0,tableHit=0;
        for(unsigned k=0;k<slots;++k){
            const auto& part=t.parts[k];
            if(part.id>=70){result.status="invalid_part";return;}
            if(matches(part,e,device+12*k))hit|=1u<<k;
            if(result.sameSlots&(1u<<k))tableHit|=hit&(1u<<k);
            else if(matches(part,e,t.packed[k]))tableHit|=1u<<k;
        }
        combined|=hit;
        if(tableHit==all)result.tableMatches|=1u<<age;
        if(hit==all)result.matches|=1u<<age;
    }
    if(!result.tested)return;
    if(!result.matches){result.status=combined==((1u<<slots)-1)?"split_candidates":"unmatched";return;}
    if(result.matches&(result.matches-1)){result.status="ambiguous";return;}
    unsigned age=0;while(!(result.matches&(1u<<age)))++age;
    const auto& e=history.entries[(h.serial-1-age)%Capacity];
    result.serial=e.pose.serial;result.update=e.update;
    result.qpc=(uint64_t(e.pose.qpcHigh)<<32)|e.pose.qpcLow;
    result.status=age?"older_match":"current_match";
}
}
