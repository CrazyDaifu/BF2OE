#include "../src/deployment_draw_diagnostic.hpp"
#include <cassert>
#include <cstdint>
#include <unordered_map>

struct Reader {std::unordered_map<uint32_t,uint32_t> words;bool operator()(uint32_t a,uint32_t& v){auto it=words.find(a);if(it==words.end())return false;v=it->second;return true;}};
int main(){
 using namespace huddeployment;const uint32_t exe=0x400000,mgr=0x10000,vptr=exe+0x526130;
 Reader r;r.words[exe+0x610890]=mgr;r.words[mgr]=vptr;r.words[vptr+0x1e0]=exe+0x351a00;r.words[mgr+0x250]=0;
 auto first=inputSnapshot(exe,r);assert(first.valid&&first.branch==InputBranch::Default&&stable(first,inputSnapshot(exe,r)));
 r.words[mgr+0x250]=6;assert(inputSnapshot(exe,r).branch==InputBranch::Special6&&!stable(first,inputSnapshot(exe,r)));
 r.words[mgr+0x250]=31;assert(inputSnapshot(exe,r).branch==InputBranch::SpecialOther);
 r.words[vptr+0x1e0]=0;assert(!inputSnapshot(exe,r).valid);r.words.erase(vptr+0x1e0);assert(!inputSnapshot(exe,r).valid);
 Event e;e.width=e.targetWidth=1600;e.height=e.targetHeight=900;e.nativeX=.0025f;e.selectedX=.001875f;e.inputValid=true;e.branch=InputBranch::Default;
 Gate g;assert(g.due(1)&&g.pending(e));g.recorded(e);assert(!g.pending(e)&&!g.due(400)&&g.due(501));
 e.branch=InputBranch::Special6;assert(g.pending(e));g.recorded(e);e.targetWidth=1599;assert(!g.pending(e));
 Gate failed;for(int i=0;i<4;++i)failed.failed();assert(!failed.due(1000));
}
