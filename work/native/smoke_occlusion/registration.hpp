#pragma once
#include "world.hpp"

namespace SmokeOcclusion {
// Register only the selected private part, never run CollisionManager's batch loader.
template<class Api>
bool readyPart(Api& a,Id mapToken,Id index,Id model,bool load) {
    const char* name=grids[index].name;
    for(Id pass=0;pass<2 && a.owner(mapToken);++pass) {
        Id node=a.node(name);
        if(!node || !a.matches(node+12,name)){a.note(4096,"grid: collision entry missing\r\n");return false;}
        Id first=a.word(node+0x2c), part=a.word(first);
        if(!first || a.word(node+0x30)!=first+4 || a.word(node+0x34)<first+4 ||
           !part || a.word(part)!=a.base+0x519758 || a.word(part+0x5c)!=model ||
           !a.matches(part+0x40,name)){a.note(8192,"grid: collision owner mismatch\r\n");return false;}
        if(!a.prefix(part+0x24)){a.note(16384,"grid: mesh directory mismatch\r\n");return false;}
        unsigned char loaded;
        if(!a.read(part+0x60,loaded)){a.note(8388608,"grid: unreadable load marker\r\n");return false;}
        if(!loaded && load && !pass) {a.load(node+0x28);continue;}
        Id g=a.word(part+8);
        if(loaded!=1 || !g || a.word(part+12)!=g+36 || a.word(part+16)<g+36){
            a.note(32768,"grid: mesh load or geometry failed\r\n");return false;
        }
        Id leaves=a.word(g+4);
        if(!leaves || a.word(g+8)!=leaves+4 || a.word(g+12)<leaves+4 || !a.word(leaves)){
            a.note(16777216,"grid: invalid collision leaf\r\n");return false;
        }
        for(Id i=0;i<5;++i) {
            Id value;
            if(!a.read(g+16+4*i,value) || value!=(i?~0u:0u)){
                a.note(33554432,"grid: invalid LOD remap\r\n");return false;
            }
        }
        if(!a.wrapper(name,part)){a.note(65536,"grid: wrapper LOD mismatch\r\n");return false;}
        return true;
    }
    return false;
}

template<class Api>
Id prepareGrid(Api& a,Id mapToken,Id index) {
    if(index>=gridCount || !a.owner(mapToken))return 0;
    if(!a.files(index)){a.note(131072,"grid: resource integrity failed\r\n");return 0;}
    const char* name=grids[index].name;
    Id model=a.find(name), existing=a.node(name);
    if((existing && !model) || (model && (a.word(model)!=a.base+0x4fbd18 || !a.known(index,model)))){
        a.note(262144,"grid: foreign or incomplete registration\r\n");return 0;
    }
    Id saved,selected;
    if(!a.read(a.manager+0x20,saved)||!a.read(a.templates+0x54,selected)){
        a.note(67108864,"grid: cursor capture failed\r\n");return 0;
    }
    bool ok=true;
    if(!model) {
        ok=a.dispatch(index,false);
        if(!a.owner(mapToken))return 0;
        model=a.find(name);
        ok=ok && model && a.word(model)==a.base+0x4fbd18;
        if(!ok)a.note(524288,"grid: SimpleObject script or lookup failed\r\n");
    } else if(!existing) {
        a.restoreChecked(saved,model);
    }
    if(ok && !existing) {
        ok=a.word(a.templates+0x54)==model && a.dispatch(index,true);
        if(!ok)a.note(1048576,"grid: binding script or selection failed\r\n");
    }
    if(!a.owner(mapToken))return 0;
    Id current,currentObject;
    if(!a.read(a.templates+0x54,current) || (current!=model && current!=selected) ||
       !a.read(a.manager+0x20,currentObject) || currentObject!=saved ||
       !a.validSelection(saved,selected)) {
        a.note(2097152,"grid: cursor restoration refused\r\n");return 0;
    }
    a.restoreChecked(saved,selected);
    if(!a.read(a.templates+0x54,current) || current!=selected ||
       !a.read(a.manager+0x20,currentObject) || currentObject!=saved){
        a.note(134217728,"grid: cursor restore readback failed\r\n");return 0;
    }
    Id part;
    if(!ok)return 0;
    if(!a.read(model+0x6c,part) || part || (a.word(model+0xdc)&6)!=4 ||
       !a.matches(model+0x1a8,name)){
        a.note(4194304,"grid: template physics or collision binding mismatch\r\n");return 0;
    }
    if(!readyPart(a,mapToken,index,model,true))return 0;
    return model;
}
} // namespace SmokeOcclusion
