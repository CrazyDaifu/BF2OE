#pragma once
// B420 collectAll moving BSP query, one standing Bot vs one mesh.
// Only the root slab interval may be shared. No object or candidate survives a batch.
extern "C" volatile unsigned FarBotCollisionOwnerThread=0;
namespace root_sweep {
typedef unsigned Word;
struct Slab {
    Word originX,originZ,dx,dz,radius,lo[3],hi[3],enter,leave;
    unsigned short control;
};
static Slab cache;
static volatile Word frame;
static Word actorAtBegin,authorized,valid;
// These words are touched only by the WinMain owner during the native loop.
// Delay the identity checks until a horizontal root actually needs them.
static bool owner(Word fp,Word base){
    const Word actor=actorAtBegin;
    if(!actor||*reinterpret_cast<Word*>(actor)!=base+0x4e80f8||
       *reinterpret_cast<Word*>(actor+0x154)!=base+0x4e7f80||
       *reinterpret_cast<Word*>(actor+0x15c)!=base+0x4e7ea0||
       (*reinterpret_cast<Word*>(actor+4)&0x20u)||*reinterpret_cast<Word*>(actor+0x28))return false;
    const Word response=*reinterpret_cast<Word*>(fp-0x60);
    if(!response||*reinterpret_cast<Word*>(response+0x18)!=actor)return false;
    const Word proxy=*reinterpret_cast<Word*>(actor+0x168);
    if(!proxy)return false;
    const Word player=*reinterpret_cast<Word*>(proxy+4);
    if(!player||*reinterpret_cast<Word*>(player)!=base+0x4ac530||
       !*reinterpret_cast<unsigned char*>(player+0xd4)||!*reinterpret_cast<unsigned char*>(player+0xd5))return false;
    const Word team=*reinterpret_cast<Word*>(player+0xd8);
    if(team<1u||team>2u)return false;
    const Word holder=*reinterpret_cast<Word*>(player+0x80);
    return holder&&*reinterpret_cast<Word*>(holder+4)==actor;
}
// Verify the same four B420 return sites as the candidate collector.
// Each active frame is scoped by the existing probe loop begin/end hooks.
static bool inBatch(Word fp,Word base){
    const Word limit=__readfsdword(8),top=__readfsdword(4);
    const Word target=frame;
    if(target<limit+0x60||target>=top)return false;
    const Word offsets[]={0x30ae03u,0x304d24u,0x2e9adfu,0x2ee99bu};
    for(Word i=0;i<4;++i){
        if(fp<limit||fp>target-8||fp%4)return false;
        const Word* f=reinterpret_cast<const Word*>(fp);
        if(f[1]!=base+offsets[i]||f[0]<=fp)return false;
        fp=f[0];
    }
    if(fp!=target||*reinterpret_cast<Word*>(fp-4)!=5||*reinterpret_cast<Word*>(fp-12)>=5)return false;
    if(!authorized){
        if(!owner(fp,base)){actorAtBegin=0;frame=0;return false;}
        authorized=1;
    }
    return true;
}
static bool normalOrZero(Word word){
    const Word bits=word&0x7fffffff;
    return !bits||(bits>=0x00800000&&bits<=0x49742400);
}
static Word ascending(Word x){return (x&0x80000000)?~x:(x^0x80000000);}
typedef bool (__fastcall* Original)(const Word*,const Word*,Word,const Word*,const Word*,Word*,Word*);
// The call site supplies a private pair of output words. Only the root
// test writes them; the BSP routine will still consume them itself.
static __declspec(noinline) bool __fastcall rootInterval(
    const Word* p,const Word* v,Word radius,const Word* lo,const Word* hi,
    Word* t0,Word* t1,Word caller){
    const Word base=*reinterpret_cast<Word*>(__readfsdword(0x30)+8);
    Original original=reinterpret_cast<Original>(base+0x2de530);
    unsigned short cw,sw;
    __asm fnstcw cw
    __asm fnstsw sw
    // B420 RVA 2DE530: the root expands by radius, computes three
    // reciprocals, then intersects X, Y, Z intervals in that order.
    // With dy=0 and a strictly interior height, the Y slab contributes
    // (-infinity,+infinity). Disallow endpoints, signed zeros on the
    // boundary, exceptional numbers, or any change to the X/Z inputs.
    if((cw&63)!=63||(v[1]&0x7fffffffu)||
       ascending(p[1])<=ascending(lo[1])||ascending(p[1])>=ascending(hi[1])||
       !inBatch(caller,base)||radius>0x49742400||!normalOrZero(radius)||
       !normalOrZero(p[0])||!normalOrZero(p[1])||!normalOrZero(p[2])||
       !normalOrZero(v[0])||!normalOrZero(v[2])||!normalOrZero(lo[0])||
       !normalOrZero(lo[1])||!normalOrZero(lo[2])||!normalOrZero(hi[0])||
       !normalOrZero(hi[1])||!normalOrZero(hi[2])||
       (!(p[1]&0x7fffffff)&&(!(lo[1]&0x7fffffff)||!(hi[1]&0x7fffffff))))
        return original(p,v,radius,lo,hi,t0,t1);
    if(valid&&(sw&0x24)==0x24&&cw==cache.control&&p[0]==cache.originX&&p[2]==cache.originZ&&
       v[0]==cache.dx&&v[2]==cache.dz&&radius==cache.radius&&
       lo[0]==cache.lo[0]&&lo[1]==cache.lo[1]&&lo[2]==cache.lo[2]&&
       hi[0]==cache.hi[0]&&hi[1]==cache.hi[1]&&hi[2]==cache.hi[2]){
        noteRoot(true);
        *t0=cache.enter;*t1=cache.leave;
        // Match the successful native tail (2DE6DF), including C0/C2/C3.
        const Word zero=0;
        __asm {
            mov eax,t1
            fld dword ptr [eax]
            fcomp dword ptr zero
        }
        return true;
    }
    noteRoot(false);
    const bool hit=original(p,v,radius,lo,hi,t0,t1);
    __asm fnstsw sw
    // Only reuse a successful root hit when its possible sticky bits
    // (zero divide and precision) are already set on the next query.
    if(hit&&!(sw&0x1b)&&normalOrZero(*t0)&&normalOrZero(*t1)){
        cache.originX=p[0];cache.originZ=p[2];cache.dx=v[0];cache.dz=v[2];
        cache.radius=radius;cache.control=cw;
        for(Word i=0;i<3;++i){cache.lo[i]=lo[i];cache.hi[i]=hi[i];}
        cache.enter=*t0;cache.leave=*t1;valid=1;
    }
    return hit;
}
}
extern "C" __declspec(naked) void OrderedBotRoot(){
 using namespace root_sweep;
 __asm {
    test dword ptr [edx+4],7fffffffh
    jnz nativeRoot
    mov eax,fs:[24h]
    cmp eax,FarBotCollisionOwnerThread
    jne nativeRoot
    cmp frame,0
    je nativeRoot
    // Five original stack args plus the caller frame for the private fastcall.
    push ebp
    push dword ptr [esp+24]
    push dword ptr [esp+24]
    push dword ptr [esp+24]
    push dword ptr [esp+24]
    push dword ptr [esp+24]
    call root_sweep::rootInterval
    ret 20
 nativeRoot:
    mov eax,fs:[30h]
    mov eax,[eax+8]
    add eax,2de530h
    jmp eax
 }
}
