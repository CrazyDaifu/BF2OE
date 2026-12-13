#include "ai_product_event_json.hpp"
#include <cstdio>
#include <cassert>
using namespace bf2oe_ai_product;
int main(){Event e{};e.type=EventReady;e.snapshot.session={ModuleToken{Id{1,2}},Id{3,4}};char b[1024]{};
 Word n=serialize_event(e,88,Id{0xffffffff,0xffffffff},b,sizeof b);assert(n);std::fwrite(b,1,n,stdout);std::puts("");
 assert(serialize_event(e,88,Id{1,0},b,2)==0);e.type=EventStop;assert(serialize_event(e,88,Id{1,0},b,sizeof b)==0);
 e.snapshot.lease={9,0};e.snapshot.stopRequest={10,0};n=serialize_event(e,88,Id{1,0},b,sizeof b);assert(n);std::fwrite(b,1,n,stdout);std::puts("");}
