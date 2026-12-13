#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../src/group_capture.hpp"
#include "../src/applied_position_log.hpp"
#include <cassert>
#include <string>
int main(){
 using C=hudcapture::GroupCapture;C g;assert(g.begin(11,22));g.production(6);g.production(12);
 assert(g.reserve(6,6));assert(!g.ready());g.exit(11,22);assert(!g.ready()); // buffered final draw
 assert(g.reserve(12,12));assert(g.ready()&&g.complete()&&g.draws==2);g.finish();assert(!g.begin(11,33));
 assert(g.begin(12,44));g.production(2048);assert(!g.reserve(2048,2048));g.exit(12,44);assert(g.ready()&&!g.complete()&&(g.faults&C::Limit));g.finish();assert(!g.begin(13,55));
 C missing;missing.begin(1,2);missing.production(6);missing.exit(1,2);assert(!missing.complete());missing.abandon();assert(missing.faults&C::Missing);
 C many;many.begin(1,2);for(unsigned i=0;i<C::MaxDraws;++i){many.production(3);assert(many.reserve(3,3));}many.production(3);assert(!many.reserve(3,3));many.exit(1,2);assert(!many.complete());
 // Reuse the production formatter. Declarations are per draw even when original
 // shader/constants are referenced from the previous snapshot.
 const wchar_t* path=L"group_capture_test.log";FILE* clear=_wfopen(path,L"w");assert(clear);fclose(clear);
 hudreport::Context c;c.compact=true;c.group=1;c.groupRoot=11;c.serial=1001;c.snapshotReceipt=1001;c.declaration.valid=true;c.declaration.stride=44;c.declaration.count=2;
 c.declaration.elements[0]={0,12,3,0,10,0};c.declaration.elements[1]={255,0,17,0,0,0};
 uint32_t words[11]={0,0,0,11,22,33,44,55,66,77,88},color[4]{};
 assert(c.declaration.color(words,color)&&color[0]==11&&color[3]==44);
 hudapply::PositionProbe p;p.originalCaptured=true;p.originalWords={0xfffe0300,0xffff};p.constants.resize(4);hudapply::Outcome o;
 assert(hudreport::write(path,c,p,o));c.serial=1002;c.snapshot=false;c.declaration.elements[0].offset=16;
 assert(c.declaration.color(words,color)&&color[0]==22&&color[3]==55);assert(hudreport::write(path,c,p,o));
 FILE* f=_wfopen(path,L"rb");assert(f);std::string text;char b[1024];size_t n;while((n=fread(b,1,sizeof b,f)))text.append(b,n);fclose(f);
 assert(text.find("receipt=1002 snapshotReceipt=1001 newSnapshot=0")!=std::string::npos);
 assert(text.find("receipt=1001 element=0 stream=0 offset=12")!=std::string::npos);
 assert(text.find("receipt=1002 element=0 stream=0 offset=16")!=std::string::npos);
 assert(text.find("hud_shader_words/v1 session=0_0 receipt=1002")==std::string::npos);
 puts("PASS whole multi-draw group, deferred final draw, vertex/draw truncation, missing data, bounded groups, per-draw declaration changes and shared snapshot log reference");
}
