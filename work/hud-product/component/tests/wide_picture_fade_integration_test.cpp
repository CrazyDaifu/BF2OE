// The production layout reader and the optional diagnostic reader are kept
// separate: observations cannot poison an existing placement/Map reader.
#define main hud_existing_suite_main
#include "group_edge_runtime_test.cpp"
#undef main
#include <vector>

struct TracedRead {
 Memory& memory;std::vector<uint32_t> addresses;
 bool operator()(uint32_t address,uint32_t& value){addresses.push_back(address);return memory(address,value);}
};

int main(){
 constexpr uint32_t root=0x100000,split=0x101000,show=0x102000,wrapper=0x103000;
 constexpr uint32_t bg=0x104000,picture=0x105000,text=0x106000,textLeaf=0x107000;
 constexpr uint32_t predicate=0x108000,predicateV=0x109000,effect=0x10a000,effectV=0x10b000;
 const uint32_t showV=Memory::exe+0x5386c8;
 Memory m;m.transform(root,split,401,563,400,64);m.split(split,show);
 m.words[showV+0x54]=Memory::exe+0x435df0;m.words[show]=showV;
 m.words[show+4]=wrapper;m.words[show+8]=predicate;m.value(show+0x14,.5f);
 m.words[predicate]=predicateV;m.words[predicateV+0x5c]=Memory::exe+0x1234;
 m.context(wrapper,Memory::effectContextV,bg);m.words[wrapper+8]=effect;
 m.words[effect]=effectV;const uint32_t effectSlots[4]={0x40,0x44,0x4c,0x50};
 for(unsigned i=0;i<4;++i)m.words[effectV+effectSlots[i]]=Memory::exe+0x2000+i*16;
 m.transform(bg,picture,400,-42,105,66,text);m.leaf(picture);
 m.words[picture+8]=1;m.words[picture+0x3c]=0;
 m.transform(text,textLeaf,371,-42,120,33);m.leaf(textLeaf,Memory::textV);

 TracedRead baseline{m},production{m},diagnostic{m};widefade::Evidence evidence;unsigned budget=9;
 const auto a=inspectLayout(root,Memory::exe,authoredParent,baseline,nullptr,false,0,nullptr,nullptr,1600,900,true);
 const auto b=inspectLayout(root,Memory::exe,authoredParent,production,nullptr,false,0,nullptr,nullptr,1600,900,true,
                            &evidence,&budget,&diagnostic);
 assert(a.valid&&b.valid&&a.widePictureEvidence.reason==widepicture::Reject::ShowFade);
 assert(a.widePictureGuardSide==b.widePictureGuardSide&&a.signature==b.signature&&a.leaves==b.leaves);
 assert(!std::memcmp(&a.group.bounds,&b.group.bounds,sizeof(Bounds))&&baseline.addresses==production.addresses);
 assert(evidence.status==widefade::Status::Complete&&evidence.show==show&&evidence.predicate==predicate);
 assert(evidence.effectsSeen==1&&evidence.effectsStored==1&&evidence.effects[0].object==effect);
 assert(evidence.effects[0].slots[0]==Memory::exe+0x2000&&evidence.effects[0].slots[1]==Memory::exe+0x2010&&
        evidence.effects[0].slots[2]==Memory::exe+0x2020&&evidence.effects[0].slots[3]==Memory::exe+0x2030);
 assert(budget==3&&!diagnostic.addresses.empty()&&diagnostic.addresses.size()<=312);

 // Only a real ShowFade witness asks for a live diagnostic scene.
 static unsigned queried=0;
 auto reject=[](){++queried;return false;};
 TracedRead guarded{m},isolated{m};unsigned available=1;
 auto blocked=inspectLayout(root,Memory::exe,authoredParent,guarded,nullptr,false,0,nullptr,nullptr,1600,900,true,
                            &evidence,&available,&isolated,false,reject);
 assert(queried==1&&available==1&&isolated.addresses.empty()&&guarded.addresses==baseline.addresses);
 assert(blocked.signature==a.signature&&evidence.status==widefade::Status::NotCaptured);
 inspectLayout(text,Memory::exe,authoredParent,guarded,nullptr,false,0,nullptr,nullptr,1600,900,true,
               &evidence,&available,&isolated,false,reject);
 assert(queried==1&&isolated.addresses.empty());
 // Missing diagnostic data is unknown and cannot poison the placement read.
 TracedRead prodMissing{m},badDiagnostic{m};m.words.erase(predicateV+0x5c);unsigned remaining=1;
 const auto c=inspectLayout(root,Memory::exe,authoredParent,prodMissing,nullptr,false,0,nullptr,nullptr,1600,900,true,
                            &evidence,&remaining,&badDiagnostic);
 assert(c.valid&&c.widePictureGuardSide==a.widePictureGuardSide&&c.signature==a.signature);
 assert(evidence.status==widefade::Status::ReadFailure&&remaining==0);
 m.words[predicateV+0x5c]=Memory::exe+0x1234;

 // An alias of the production reader is never accepted as diagnostic input.
 TracedRead alias{m};remaining=1;
 const auto d=inspectLayout(root,Memory::exe,authoredParent,alias,nullptr,false,0,nullptr,nullptr,1600,900,true,
                            &evidence,&remaining,&alias);
 assert(d.valid&&alias.addresses==baseline.addresses&&remaining==1&&evidence.status==widefade::Status::NotCaptured);

 // Domain-only callers must not run the optional proof even with non-null
 // arguments; sticky CompanionRead must retain precisely the old behavior.
 TracedRead oldSource{m},newSource{m},unusedSource{m};
 CompanionRead<TracedRead> oldCompanion{oldSource},newCompanion{newSource},unusedCompanion{unusedSource};remaining=1;
 const auto oldDomain=inspectLayout(root,Memory::exe,authoredParent,oldCompanion,nullptr,true,0,nullptr,nullptr,1600,900,true);
 const auto newDomain=inspectLayout(root,Memory::exe,authoredParent,newCompanion,nullptr,true,0,nullptr,nullptr,1600,900,true,
                                    &evidence,&remaining,&unusedCompanion);
 assert(oldDomain.valid==newDomain.valid&&oldDomain.signature==newDomain.signature&&oldCompanion.failed==newCompanion.failed);
 assert(oldSource.addresses==newSource.addresses&&unusedSource.addresses.empty()&&remaining==1&&evidence.status==widefade::Status::NotCaptured);

 // Domain-only traversal predates the partial-fade proof. Its sticky reader
 // must not touch the Show predicate or code bytes merely for that proof;
 // either read can fail even though the layout and existing Map path are valid.
 Memory domainMemory=m;domainMemory.words.erase(show+8);
 TracedRead domainSource{domainMemory};CompanionRead<TracedRead> domainReader{domainSource};
 const auto domain=inspectLayout(root,Memory::exe,authoredParent,domainReader,nullptr,true,0,nullptr,nullptr,1600,900,true);
 assert(domain.valid&&!domainReader.failed);
 for(const auto address:domainSource.addresses){
  assert(address!=show+8);
  assert(address<Memory::exe+0x435df0u||address>=Memory::exe+0x435df0u+sizeof(fadepredicate_native::ShowDrawBytes));
 }
 std::puts("PASS optional fade observation: separate reader, bounded budget, alias/domain-only isolation");
}
