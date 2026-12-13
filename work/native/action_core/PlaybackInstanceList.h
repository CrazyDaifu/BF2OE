#pragma once

namespace PlaybackInstanceList {
struct Header {
    void* head;
    u32 count;
};

static Header Read(void* context) {
    Header list;
    list.head=field<void*>(context,0x60);
    list.count=field<u32>(context,0x64);
    return list;
}

// Exact reload receipts require a closed list with exactly one occurrence.
// Validate membership before dereferencing the retained instance. Searches
// allowed to return the first usable member keep their own traversal rules.
static bool ContainsUnique(const Header& list,void* instance) {
    if(!list.head||list.count>128)return false;
    void* node=field<void*>(list.head,0);
    bool found=false;
    for(u32 i=0;i<list.count;i++){
        if(!node||node==list.head)return false;
        if(field<void*>(node,8)==instance){
            if(found)return false;
            found=true;
        }
        node=field<void*>(node,0);
    }
    return node==list.head&&found;
}
}
