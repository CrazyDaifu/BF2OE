#pragma once
#include "tree_layout_bounds.hpp"

namespace hudanchor {
// Only the value returned by the pure two-node inspection is reusable. No
// scene, parent ownership, clipping decision or device state lives here.
class LeafLayouts {
    struct Word { uint32_t address,value; };
    struct Entry {
        uint32_t root=0,exe=0,selector=0;
        float parent[5],width,height;
        unsigned count=0,retry=0;
        Word words[14];
        TreeLayout result;
    };
    Entry entries[256]{};

    // On a mismatch, the generic walk consumes the prefix already read in
    // this invocation, including a possible fault. Never retry a failed read.
    template<class Read> struct Reader {
        Read& live;
        Entry* entry=nullptr;
        unsigned index=0,prefix=0;
        bool failed=false;
        bool operator()(uint32_t address,uint32_t& value)noexcept {
            if(!entry)return live(address,value);
            if(index<prefix){
                const auto& w=entry->words[index++];
                if(w.address!=address||(failed&&index==prefix)){failed=true;return false;}
                value=w.value;return true;
            }
            const bool ok=live(address,value);
            if(!ok)failed=true;
            if(index<14)entry->words[index]={address,ok?value:0};
            ++index;return ok;
        }
    };
public:
    void clear()noexcept {
        for(auto& item:entries){item.root=0;item.retry=0;}
    }
    template<class Read>
    TreeLayout inspect(uint32_t root,uint32_t exe,const float* parent,Read& live,
                       uint32_t selector,hudtextedge::Evidence* edge,float width,float height,
                       widefade::Evidence* fade,unsigned* budget,Read& fadeRead,bool seats,bool (*fadeScene)()=nullptr)noexcept {
        auto& item=entries[((root>>2)*2654435761u)>>24];
        // Keep the first stable occupant. Dynamic or unsupported slots spend
        // most of their time in the ordinary reader, without tracing.
        if(!root||!parent||(item.root&&item.root!=root)||item.retry){
            if(item.retry)--item.retry;
            return inspectLayout(root,exe,parent,live,nullptr,false,selector,nullptr,edge,width,height,
                                 true,fade,budget,&fadeRead,seats,fadeScene);
        }
        Reader<Read> reader{live,&item},isolated{fadeRead};
        const bool occupied=item.root!=0;
        if(occupied&&item.exe==exe&&item.selector==selector&&item.width==width&&item.height==height&&
           !std::memcmp(item.parent,parent,sizeof item.parent)){
            for(unsigned i=0;i<item.count;++i){
                auto& word=item.words[i];uint32_t v=0;
                if(!live(word.address,v)){reader.failed=true;reader.prefix=i+1;break;}
                if(v!=word.value){word.value=v;reader.prefix=i+1;break;}
            }
            if(!reader.prefix){
                if(edge)*edge={};
                if(fade)fade->status=widefade::Status::NotCaptured;
                return item.result;
            }
        }
        item.root=0;item.retry=63;
        auto result=inspectLayout(root,exe,parent,reader,nullptr,false,selector,nullptr,edge,width,height,
                                  true,fade,budget,&isolated,seats,fadeScene);
        // Registration captures a Transform followed by exactly one standard
        // Text or Picture. Exclude optional proofs and all conditional nodes.
        if(!occupied&&!reader.failed&&result.valid&&result.leaves==1&&result.evidence.visited==2&&
           !result.fullCanvas&&!result.textEdgeCandidate&&!result.widePictureCandidateSide&&
           ((reader.index==13&&item.words[9].value==exe+0x5360c0)||
            (reader.index==14&&item.words[9].value==exe+0x535128))&&
           item.words[0].value==exe+0x535ec8&&item.words[9].address==item.words[3].value){
            item.exe=exe;item.selector=selector;item.width=width;item.height=height;
            std::memcpy(item.parent,parent,sizeof item.parent);
            item.count=reader.index;item.result=result;item.root=root;item.retry=0;
        }
        return result;
    }
};
}
