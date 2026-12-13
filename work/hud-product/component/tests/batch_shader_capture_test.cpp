#include "../src/batch_shader_capture.hpp"
#include <cassert>
#include <cstdio>
int main(){hud_shader_log::Log l;uint32_t w[3]={0xfffe0300,1,0xffff};
 assert(l.add(1,w,sizeof w));assert(l.add(2,w,sizeof w));assert(l.count==1&&l.duplicates==1);
 for(unsigned i=2;i<=4;++i){w[1]=i;assert(l.add(1,w,sizeof w));}assert(l.count==4);
 w[1]=5;assert(!l.add(1,w,sizeof w)&&l.overflow==1);
 assert(!l.add(1,w,1));assert(!l.add(1,w,0));assert(!l.add(1,w,4097*4));assert(l.oversize==1);
 assert(l.programs[0].words[1]==1);puts("bounded actual shader capture dedup/overflow/alignment/size PASS");}
