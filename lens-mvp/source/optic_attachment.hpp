#pragma once
#include <stdint.h>
namespace bf2oe_model {
// Caller provides a live, consumed material scope or rechecks a saved HUD
// binding. Only walk the B420 object parent field inside the caller's SEH.
struct Attachment {
    uintptr_t path[4]{};
    unsigned depth=0;
    bool read(uintptr_t object,uintptr_t weapon){
        depth=0;
        while(object!=weapon){
            if(!object||object>UINTPTR_MAX-0x13du||depth>=4||
               *reinterpret_cast<const unsigned char*>(object+0x13d))return false;
            for(unsigned i=0;i<depth;++i)if(path[i]==object)return false;
            path[depth++]=object;
            object=*reinterpret_cast<const uintptr_t*>(object+0x28);
        }
        return weapon!=0;
    }
    bool same(const Attachment& b)const{
        if(depth!=b.depth)return false;
        for(unsigned i=0;i<depth;++i)if(path[i]!=b.path[i])return false;
        return true;
    }
};
}
