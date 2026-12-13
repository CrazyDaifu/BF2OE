#include "../src/first_block_diagnostic.hpp"
#include "../src/tree_layout_bounds.hpp"
#include <cassert>
#include <cstring>
#include <map>

static void freshTraversal() {
 constexpr uint32_t exe=0x400000,split=0x9377d0,transform=0x935ec8,text=0x9360c0;
 std::map<uint32_t,uint32_t> words;
 words[split+0x54]=0x8358f0;words[split+0x68]=0x4d2ab0;words[transform+0x54]=0x82d340;words[transform+0x68]=0x4d2ab0;
 words[text+0x54]=0x82bc60;words[text+0x68]=0x7d39b0;
 words[0x1000]=split;words[0x1004]=0;words[0x1008]=0x2000;
 words[0x2000]=transform;words[0x2004]=0;words[0x2008]=0x2100;
 const float rect[]={350,400,100,20};for(unsigned i=0;i<4;++i)std::memcpy(&words[0x200c+4*i],&rect[i],4);
 words[0x2100]=text;words[0x2104]=0;
 auto read=[&](uint32_t a,uint32_t& v){auto i=words.find(a);if(i==words.end())return false;v=i->second;return true;};
 const float parent[5]={-400,-300,800,600,1};
 auto plain=hudanchor::inspectLayout(0x1000,exe,parent,read);
 hudfirstblock::SideProof proof;
 auto observed=hudanchor::inspectLayout(0x1000,exe,parent,read,nullptr,false,0,&proof);
 assert(plain.valid&&observed.valid&&plain.leaves==observed.leaves&&plain.independentSides==observed.independentSides);
 assert(proof.firstFailure==hudfirstblock::SideFailure::Crossing&&proof.node==0x2100&&proof.splitNode==0x1000);
 assert(proof.splitVptr==split&&proof.leafRect[0]==-50);
}

int main() {
 freshTraversal();
 using namespace hudfirstblock;
 Recorder r; Event e; e.inGame=true; e.node=0x1234; e.source=Source::ManualOrOverscan;
 e.choice=4; e.independentSides=true; e.ancestorCount=1; e.ancestorTotal=9;
 e.ancestors[0].node=0x5678; e.ancestors[0].blocked=true;
 unsigned calls=0; Event captured;
 auto emit=[&](const Event& value){++calls;captured=value;};
 assert(!r.observe(true,e,emit));
 e.inGame=false; assert(!r.observe(false,e,emit)); e.inGame=true;
 assert(r.observe(false,e,emit)); assert(calls==1 && captured.ancestorTotal==9);
 char text[2048]; assert(format(text,sizeof(text),captured));
 assert(std::strstr(text,"source=3 node=0x00001234"));
 assert(std::strstr(text,"choice=4"));
 assert(std::strstr(text,"independentSides=1"));
 assert(std::strstr(text,"ancestors=1/9 proofObserved=0"));
 assert(std::strstr(text,"a0=0x00005678"));
 char shortText[8]; assert(!format(shortText,sizeof(shortText),captured));
 assert(!r.observe(false,e,emit));
 e.node++;e.ancestorCount=99; assert(r.observe(false,e,emit));
 assert(captured.ancestorCount==kMaxAncestors);
 while(r.emitted<kMaxRecords){e.node++;assert(r.observe(false,e,emit));}
 assert(!r.observe(false,e,emit)); assert(calls==kMaxRecords);
 SideProof p; float rect[4]={-399,255,59,49};
 p.leaf(1,2,4,5,6,false,false,0,rect);
 p.leaf(10,11,0,0,0,false,false,0,rect);
 p.finish(true,false,false,0);
 assert(p.firstFailure==SideFailure::Crossing && p.node==1 && p.nearestSplit==4);
 assert(p.leafRect[0]==-399 && p.haveLeft && !p.haveRight);
 SideProof conflict; conflict.conflict(4,2,1,2,5,6);
 assert(conflict.firstFailure==SideFailure::SplitConflict && conflict.direct==1 && conflict.subtree==2);
 SideProof absent; absent.splitCallbackFailure(0x111,0x94df58,false,0);
 assert(absent.firstFailure==SideFailure::SplitCallbackUnreadable&&!absent.splitCallbackReadable&&absent.splitVptr==0x94df58);
 SideProof custom; custom.splitCallbackFailure(0x111,0x94df58,true,0x401234);
 assert(custom.firstFailure==SideFailure::SplitCallbackNotEmpty&&custom.splitCallbackReadable&&custom.splitCallback==0x401234);
 Event callbackEvent;callbackEvent.side=custom;
 assert(format(text,sizeof(text),callbackEvent));
 assert(std::strstr(text,"splitVptr=0x0094df58 splitCallbackReadable=1 splitCallback=0x00401234"));
}
