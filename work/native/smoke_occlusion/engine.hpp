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
inline bool file(const char* relative,void* buffer,Id limit,Id& size) {
    OwnedResourcePath::Wide path[OwnedResourcePath::WideCapacity];
    if(!OwnedResourcePath::gameFile(path,relative))return false;
    void* file=OwnedResourcePath::openRead(path);
    if(!file)return false;
    using Size=Id(__stdcall*)(void*,Id*);
    using Close=int(__stdcall*)(void*);
    size=(*(Size*)0x87f198)(file,0);
    bool ok=size && size<=limit && StartupReadFile(file,0,buffer,size);
    (*(Close*)0x87f15c)(file);
    return ok;
}
struct Api : Calls {
    Id renderer,collision,world,thread;
    Id previous[gridCount],registered[gridCount];
    Id notices,reported;
    Id buffered;
    char lines[4096];
    unsigned char raw[maxBytes];
    static void appendInt(Path& p,Id v) {
        char digits[12];Id pos=11;digits[pos]=0;
        do{digits[--pos]=char('0'+v%10);v/=10;}while(v);
        p.append(digits+pos);
    }
    static void appendSize(Path& row,Vec v) {
        appendInt(row,Id(int(v.x*1000.f+.5f)));row.append("x");
        appendInt(row,Id(int(v.y*1000.f+.5f)));row.append("x");
        appendInt(row,Id(int(v.z*1000.f+.5f)));
    }
    void report(const char* name,Reject why,const Profile* p) {
        // Bound retries from repeated rejected effects, not the initial name list.
        if(reported>=maxNames+16)return;
        ++reported;
        Path row;row.used=0;row.append("template ");row.append(name);row.append(": ");
        if(!p) {
            static const char* const reasons[]={"unavailable","not found / no main layer","invalid layer or nested cycle",
                "looping or unlimited emission","lifetime below minimum","empty window","size below minimum",
                "size outside safe bounds","no fitting grid","grid not ready","renderer incompatible, set size and life"};
            row.append(reasons[why]);
        } else {
            row.append(p->primary==ExplicitEffect?"manual ":"bound ");
            appendInt(row,p->ms);row.append(" ms, mm ");
            appendSize(row,p->size);row.append(", grid ");
            Id i=chooseGrid(p->size,minimumAxis);
            if(i<gridCount){
                row.append(grids[i].name);row.append(", grid mm ");appendSize(row,grids[i].size);
                row.append(", active ");appendInt(row,p->activeMs);row.append(" ms");
            }
        }
        row.append("\r\n");
        if(buffered+row.used>=sizeof lines)flush();
        for(Id j=0;j<row.used;++j)lines[buffered++]=row.text[j];
    }
    void flush(){
        if(!buffered)return;
        lines[buffered]=0;
        buffered=0;note(0,lines);
    }
    Id minimumAxis;
    // First occurrence per world only. Do not write from the effect callback.
    void note(Id bit,const char* message) {
        if(notices&bit)return;
        notices|=bit;
        OwnedResourcePath::Wide path[OwnedResourcePath::WideCapacity];
        if(!OwnedResourcePath::gameFile(path,"BF2OE\\logs\\BF2OE.Smoke.log"))return;
        using Open=void*(__stdcall*)(const unsigned short*,Id,Id,void*,Id,Id,void*);
        using Write=int(__stdcall*)(void*,const void*,Id,Id*,void*);
        using Close=int(__stdcall*)(void*);
        void* f=(*(Open*)0x87f110)(path,4,3,nullptr,4,0x80,nullptr);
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
        reported=0;
        if(!renderer || word(renderer+0x21f300+0x168)!=renderer+0x176310 ||
           word(renderer+0x21f300+0x78)!=renderer+0x1774a0)renderer=0;
        note(0,renderer?"renderer: Type0 layout matched\r\n":"renderer: manual size and life required\r\n");
        if(word(manager)!=0x9202e0 || word(templates)!=0x920708 || word(collision)!=0x919160 ||
           word(word(0x978f14))!=0x911320){note(0,"manager: incompatible layout\r\n");return false;}
        bool mounted=SmokeVfs::current();
        note(0,SmokeVfs::status());
        if(!mounted)return false;
        char mod[512]={},path[512];
        SmokeStartupOps ops;
        if(ops.writePath(SmokeVfs::mounted,path,sizeof path)){
            const char* start=path;
            for(const char* q=path;*q;++q) {
                if((*q=='/'||*q=='\\') && q-path>=4){
                    char tag[5]={q[-4],q[-3],q[-2],q[-1],0};
                    if((q-path==4 || q[-5]=='/' || q[-5]=='\\') && equalName(tag,"mods"))start=q+1;
                }
            }
            if(start!=path){Id n=0;while(start[n]&&start[n]!='/'&&start[n]!='\\'&&n<511){mod[n]=start[n];++n;}}
        }
        Path line;line.used=0;line.append("mod: ");line.append(mod[0]?mod:"unknown");line.append("\r\n");note(0,line.text);
        Id bytes;
        if(!file("BF2OE\\resources\\smoke-v1\\settings.bin",raw,sizeof raw,bytes) ||
           !config.decode(raw,bytes,mod,settings)){note(0,"settings: missing or invalid\r\n");return false;}
        minimumAxis=config.axis;
        return true;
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
