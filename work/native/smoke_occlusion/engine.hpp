#pragma once
// Included by the crawl payload after startup_mount.hpp. Uses its checked I/O and
// BF2 string ABI. This adapter is restricted to the non-rebased B420 game.
#include "registration.hpp"
namespace SmokeOcclusion {
static volatile long generation=0,ready=0;
inline Id threadId() { Id value;
    __asm { mov eax,fs:[24h] }
    __asm { mov value,eax }
    return value;
}
struct Path {
    char text[512]; Id used;
    bool append(const char* p) {
        while(*p){if(used>=511)return false;text[used++]=*p++;}
        text[used]=0;return true;
    }
};
inline bool file(const char* path,void* buffer,Id limit,Id& size) {
    SmokeStartupOps s;
    if(!s.archiveExists(path))return false;
    using Size=Id(__stdcall*)(void*,Id*);
    using Close=int(__stdcall*)(void*);
    size=(*(Size*)0x87f198)(s.archive,0);
    bool ok=size && size<=limit && StartupReadFile(s.archive,0,buffer,size);
    (*(Close*)0x87f15c)(s.archive);
    return ok;
}
struct Api : Calls {
    Id renderer,collision,world,thread;
    Id previous[gridCount],registered[gridCount];
    char root[512];
    Id notices;
    // First occurrence per world only. Do not write from the effect callback.
    void note(Id bit,const char* message) {
        if(notices&bit)return;
        notices|=bit;
        SmokeStartupOps ops;
        Path path;path.used=0;
        if(!ops.exeDirectory(ops.root,sizeof ops.root) || !path.append(ops.root) ||
           !path.append("BF2OE/logs/BF2OE.Smoke.log"))return;
        unsigned short wide[512];
        for(Id j=0;j<=path.used;++j)wide[j]=(unsigned char)path.text[j];
        using Open=void*(__stdcall*)(const unsigned short*,Id,Id,void*,Id,Id,void*);
        using Write=int(__stdcall*)(void*,const void*,Id,Id*,void*);
        using Close=int(__stdcall*)(void*);
        void* f=(*(Open*)0x87f110)(wide,4,3,nullptr,4,0x80,nullptr);
        if(!f || f==(void*)-1)return;
        Id n=0,done=0;
        while(message[n])++n;
        (*(Write*)0x87f0f8)(f,message,n,&done,nullptr);
        (*(Close*)0x87f15c)(f);
    }

    template<class T> bool read(Id address,T& value) const {
        return address>=65536 && address<=0xffffffffu-sizeof(T) &&
               SmokeSafeRead((void*)address,&value,sizeof(T));
    }
    Id word(Id address) const {Id v;return read(address,v)?v:0;}
    bool owner(Id e) const {
        return ready && e && e==Id(generation) && e==world && threadId()==thread && base==0x400000 &&
          *(Id*)0xa08f58==manager && *(Id*)0xa08f5c==templates && *(Id*)0xa05f90==collision;
    }
    bool open(Id e,Config& config,Settings& settings) {
        base=0x400000;thread=threadId();world=e;
        manager=word(0xa08f58);templates=word(0xa08f5c);collision=word(0xa05f90);
        using Module=Id(__stdcall*)(const char*);
        renderer=(*(Module*)0x87f148)("RendDX9.dll");
        if(!renderer || word(renderer+0x21f300+0x168)!=renderer+0x176310 ||
           word(renderer+0x21f300+0x78)!=renderer+0x1774a0 ||
           word(manager)!=0x9202e0 || word(templates)!=0x920708 || word(collision)!=0x919160 ||
           word(word(0x978f14))!=0x911320)return false;
        SmokeStartupOps s;
        if(!SmokeVfs::current()||!s.exeDirectory(root,sizeof root))return false;
        Path path;path.used=0;Id bytes;
        return path.append(root) && path.append("BF2OE/resources/smoke-v1/settings.bin") &&
            file(path.text,&config,sizeof config,bytes) && config.decode(bytes,settings);
    }
    bool stringAt(Id addr,char* dest,Id cap) const {
        EngineString str;
        if(!read(addr,str)||!str.length||str.length>=cap||str.capacity<str.length)return false;
        if(str.capacity<16){
            for(Id i=0;i<str.length;++i)dest[i]=str.text[i];
        }else if(!SmokeSafeRead(str.data,dest,str.length))return false;
        for(Id i=0;i<str.length;++i)if(!dest[i])return false;
        dest[str.length]=0;return true;
    }
    bool matches(Id addr,const char* name) const {
        char n[129];return stringAt(addr,n,sizeof n) && equalName(n,name);
    }
    bool prefix(Id addr) const {
        char actual[512];
        if(!stringAt(addr,actual,sizeof actual))return false;
        for(Id i=0;actual[i];++i)if(actual[i]==92)actual[i]='/';
        const char* p=actual[0]=='/'?actual+1:actual;
        return equalName(p,"bf2oe_fog_v1/Meshes/");
    }
    Id find(const char* name) const {
        EngineString s;(*(Ctor*)0x87f46c)(&s,name);
        using Find=Id(__thiscall*)(Id,EngineString*);
        Id result=((Find)0x72f750)(templates,&s);
        (*(Dtor*)0x87f228)(&s);return result;
    }
    Id node(const char* name) const {
        EngineString s;(*(Ctor*)0x87f46c)(&s,name);
        using Find=Id(__thiscall*)(Id,Id*,EngineString*);
        Id result=0;((Find)0x6c99a0)(collision+12,&result,&s);
        (*(Dtor*)0x87f228)(&s);return result==word(collision+16)?0:result;
    }
    bool validSelection(Id object,Id type) const {
        Id id,check;
        if(object && (!read(object+16,id)||!lookup(id,check)||check!=object))return false;
        if(!type)return true;
        char name[256];
        return stringAt(type+12,name,sizeof name) && find(name)==type;
    }
    bool files(Id i) {
        if(!SmokeVfs::current())return false;
        const Grid& g=grids[i];
        for(Id k=0;k<3;++k) {
            Path p;p.used=0;
            if(!p.append("bf2oe_fog_v1/") || (k==2&&!p.append("Meshes/")) ||
               !p.append(g.name) || !p.append(k==2?".collisionMesh":k?"_bind.con":".con") ||
               SmokeVfs::check(SmokeVfs::mounted,p.text,g.bytes[k],g.hash[k],k==2?0:2)!=SmokeVfs::Match)
                return false;
        }
        return true;
    }
    bool dispatch(Id i,bool bind) {
        Path path;path.used=0;
        if(!path.append("/bf2oe_fog_v1/") || !path.append(grids[i].name) ||
           !path.append(bind?"_bind.con":".con"))return false;
        EngineString s[10];Id console=word(0x978f14);
        if(word(console)!=0x911320)return false;
        for(Id j=0;j<10;++j)(*(Ctor*)0x87f46c)(&s[j],j?"":path.text);
        using Run=unsigned char(__thiscall*)(Id,EngineString*,EngineString*,EngineString*,EngineString*,
                  EngineString*,EngineString*,EngineString*,EngineString*,EngineString*,EngineString*);
        bool ok=((Run)0x6a11f0)(console,s,s+1,s+2,s+3,s+4,s+5,s+6,s+7,s+8,s+9)!=0;
        for(Id j=10;j;--j)(*(Dtor*)0x87f228)(&s[j-1]);
        return ok;
    }
    void load(Id vector) const {((void(__thiscall*)(Id,Id))0x6fc730)(collision,vector);}
    bool wrapper(const char* name,Id part) const {
        EngineString s;(*(Ctor*)0x87f46c)(&s,name);
        using Get=Id(__thiscall*)(Id,EngineString*,int);
        Id handle=((Get)0x6fc190)(collision,&s,0);
        (*(Dtor*)0x87f228)(&s);
        if(word(handle)!=0x9174d8)return false;
        using Has=unsigned char(__thiscall*)(Id,Id);
        bool ok=word(handle+12)==part;
        for(Id i=0;i<5;++i)if((((Has)0x6e9bb0)(handle,i)!=0)!=(i==0))ok=false;
        ((void(__thiscall*)(Id))word(0x9174d8+8))(handle);
        return ok;
    }
    bool known(Id i,Id model) const {return previous[i]==model;}
    Id registerGrid(Id e,Id i) {
        if(e==world && registered[i])return registered[i];
        Id result=prepareGrid(*this,e,i);
        if(result) previous[i]=registered[i]=result;
        else note(2,"grid: registration or validation failed\r\n");
        return result;
    }
    bool privateMesh(Id model) {
        for(Id i=0;i<gridCount;++i)if(model && registered[i]==model)
            return find(grids[i].name)==model && readyPart(*this,world,i,model,false);
        return false;
    }
    bool player(Vec& v) const {
        Id pm=word(0xa08f60);
        if(!pm || !word(word(pm)+0x30))return false;
        using Get=Id(__thiscall*)(Id);
        Id p=((Get)word(word(pm)+0x30))(pm);
        if(word(p)!=0x8ac530)return false;
        Id actor=word(word(p+0x80)+4),flags;
        if(!actor || !read(actor+4,flags) || (flags&0x20) || (flags&0x88000)==0x80000)return false;
        return read(actor+0xb8,v)&&valid(v);
    }
};
} // namespace SmokeOcclusion
