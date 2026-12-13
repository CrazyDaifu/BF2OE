// Diagnostic observations must not change the production reader sequence or
// positioning policy. The modeled tree is an owned synthetic fixture.
#define main hud_existing_suite_main
#include "group_edge_runtime_test.cpp"
#undef main
#include "../src/wide_picture_diagnostic.hpp"
#include <vector>

struct TraceRead {
 Memory& memory;std::vector<uint32_t> addresses;
 bool operator()(uint32_t address,uint32_t& value){addresses.push_back(address);return memory(address,value);}
};
struct ChangeAtSecond {
 Memory& memory;uint32_t target=0,replacement=0;unsigned hits=0;
 bool operator()(uint32_t address,uint32_t& value){if(address==target&&++hits==2)memory.words[target]=replacement;return memory(address,value);}
};
int main(){
 const uint32_t root=0x100000,split=0x101000,wrapper=0x102000,bg=0x103000,picture=0x104000,text=0x105000,textLeaf=0x106000;
 Memory m;m.transform(root,split,401,563,400,64);m.split(split,wrapper);
 m.context(wrapper,Memory::contextV,bg);m.words[wrapper+8]=0x12345678;
 m.transform(bg,picture,400,-42,105,66,text);m.leaf(picture);m.words[picture+8]=1;m.words[picture+0x3c]=0;
 m.transform(text,textLeaf,371,-42,120,33);m.leaf(textLeaf,Memory::textV);
 TraceRead on{m},off{m};
 auto a=inspectLayout(root,Memory::exe,authoredParent,on,nullptr,false,0,nullptr,nullptr,1600,900,true);
 auto b=inspectLayout(root,Memory::exe,authoredParent,off,nullptr,false,0,nullptr,nullptr,1600,900,false);
 assert(a.valid&&b.valid&&a.widePictureCandidateSide==1&&!a.widePictureGeometryNode&&!a.widePictureWitnessNode);
 assert(!a.widePictureGuardSide&&!b.widePictureGuardSide&&on.addresses==off.addresses);
 assert(a.widePictureEvidence.reason==widepicture::Reject::ColorProof&&a.widePictureEvidence.stage==widepicture::Stage::Traversal);
 assert(a.widePictureEvidence.node==wrapper&&a.widePictureEvidence.address==wrapper+8&&a.widePictureEvidence.readable&&a.widePictureEvidence.observed==0x12345678);
 assert(b.widePictureEvidence.reason==widepicture::Reject::None);
 // A candidate whose native angle input is unreadable is not a witness.
 m.words[wrapper+8]=0;m.words.erase(picture+0x24);
 auto missing=inspectLayout(root,Memory::exe,authoredParent,m,nullptr,false,0,nullptr,nullptr,1600,900);
 assert(missing.valid&&!missing.widePictureGuardSide&&missing.widePictureGeometryNode==picture&&!missing.widePictureWitnessNode);
 assert(missing.widePictureEvidence.reason==widepicture::Reject::PictureRead&&missing.widePictureEvidence.address==picture+0x24&&!missing.widePictureEvidence.readable);
 m.value(picture+0x24,0);
 ChangeAtSecond changed{m,root+0xc,0x43c90000};
 auto stale=inspectLayout(root,Memory::exe,authoredParent,changed,nullptr,false,0,nullptr,nullptr,1600,900);
 assert(stale.valid&&!stale.widePictureGuardSide&&stale.widePictureEvidence.reason==widepicture::Reject::ClosureChanged&&stale.widePictureEvidence.address==root+0xc);
 m.value(root+0xc,401);
 // A failure before any witness must retain only the proven candidate side;
 // a diagnostic must not invent a geometry node for it.
 m.words.erase(Memory::splitV+0x68);TraceRead earlyOn{m},earlyOff{m};
 auto callbackMissing=inspectLayout(root,Memory::exe,authoredParent,earlyOn,nullptr,false,0,nullptr,nullptr,1600,900,true);
 auto callbackOff=inspectLayout(root,Memory::exe,authoredParent,earlyOff,nullptr,false,0,nullptr,nullptr,1600,900,false);
 assert(callbackMissing.valid&&!callbackMissing.widePictureGuardSide&&callbackMissing.widePictureCandidateSide==1&&!callbackMissing.widePictureGeometryNode);
 assert(callbackMissing.widePictureEvidence.reason==widepicture::Reject::SplitCallbackRead&&!callbackMissing.widePictureEvidence.readable&&callbackMissing.widePictureEvidence.node==split);
 assert(callbackOff.widePictureEvidence.reason==widepicture::Reject::None&&earlyOn.addresses==earlyOff.addresses);
 m.words[Memory::splitV+0x68]=Memory::exe+0xd2ab0;
 m.words[Memory::contextV+0x54]=0xdeadbeef;
 auto unknown=inspectLayout(root,Memory::exe,authoredParent,m,nullptr,false,0,nullptr,nullptr,1600,900);
 assert(!unknown.valid&&unknown.evidence.reason==TopologyFailure::UnknownDraw&&unknown.widePictureCandidateSide==1&&!unknown.widePictureGeometryNode);
 assert(unknown.widePictureEvidence.reason==widepicture::Reject::Topology&&unknown.widePictureEvidence.node==wrapper&&unknown.widePictureEvidence.observed==uint32_t(TopologyFailure::UnknownDraw)&&!unknown.widePictureEvidence.readable);
 m.words[Memory::contextV+0x54]=Memory::exe+0x42c240;
 // Diagnostic deduplication reports a changed reason and remains bounded.
 widepicturediag::Gate gate;widepicturediag::Event event;event.root=1;event.geometryNode=2;event.side=1;event.reject=uint32_t(widepicture::Reject::ActiveEffect);event.rejectNode=3;event.rejectAddress=11;
 assert(gate.take(event,true,true,true)&&!gate.pending(event,true,true,true));event.reject=uint32_t(widepicture::Reject::ClosureRead);assert(gate.pending(event,true,true,true));
 widepicturediag::Gate earlyGate;widepicturediag::Event early;early.root=1;early.side=1;
 assert(!earlyGate.pending(early,true,true,true));early.reject=uint32_t(widepicture::Reject::Topology);
 assert(earlyGate.take(early,true,true,true)&&!earlyGate.pending(early,true,true,true));early.rejectNode=42;assert(earlyGate.pending(early,true,true,true));
 std::puts("PASS wide failure evidence: no additional reads, first refusal, closure changes and bounded gate");
}
