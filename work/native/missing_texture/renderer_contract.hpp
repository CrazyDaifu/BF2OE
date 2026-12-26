#pragma once
#include "native_guards.h"
#include "../action_core/RendererImageContract.hpp"

namespace bf2oe_missing_texture {
inline bool compatibleRenderer(BYTE* base,bf2oe_renderer_image::ReadRange reader){
    using namespace bf2oe_renderer_image;
    View image={};
    if(safeInspect(base,image,reader)!=Accepted)return false;
    const CheckRange check{image,base,reader};
    if(!check(0x1db0d8,4,bf2oe_renderer::Readable)||!check(0x23b974,4,bf2oe_renderer::Data)||
       !check(0x244ac8,4,bf2oe_renderer::Data))return false;
    const DWORD delta=reinterpret_cast<DWORD>(base)-texturePreferredBase;
    for(const auto& guard:textureGuards){
        if(!check(guard.rva,guard.size,guard.code?bf2oe_renderer::Code:bf2oe_renderer::Readable))return false;
        DWORD reloc=0;
        for(DWORD i=0;i<guard.size;){
            if(reloc<guard.relocCount&&guard.reloc[reloc]==i){
                if(guard.size-i<4||read32(base+guard.rva+i)!=read32(guard.data+i)+delta)return false;
                ++reloc;i+=4;
            }else{
                if(base[guard.rva+i]!=guard.data[i])return false;
                ++i;
            }
        }
        if(reloc!=guard.relocCount)return false;
    }
    return true;
}
}
