#include "../native/missing_texture_startup/ai_module_lifetime.hpp"
#include <cassert>
#include <cstdio>
using namespace bf2oe_ai_lifetime;
struct FakeAPI {
    unsigned calls=0,publishes=0;bool succeeds=true;
    bool pin(Word module){assert(module);++calls;return succeeds;}
    void publish(volatile Word& word,Word value){++publishes;word=value;}
};
int main(){
    volatile Record record={Magic,16,0,0};FakeAPI api;
    assert(!pin(api,0,record));assert(api.calls==0);
    api.succeeds=false;assert(!pin(api,0x10000000,record));
    assert(record.module==0&&record.policy==0&&api.publishes==0);
    api.succeeds=true;assert(pin(api,0x10000000,record));
    assert(record.magic==Magic&&record.bytes==16&&record.module==0x10000000&&record.policy==1);
    assert(api.calls==2&&api.publishes==1);
    assert(pin(api,0x10000000,record));assert(api.calls==2); // no repeated pins
    assert(!pin(api,0x20000000,record));assert(api.calls==2); // no replacement/ABA
    record.magic=0;assert(!pin(api,0x10000000,record));record.magic=Magic;
    record.bytes=20;assert(!pin(api,0x10000000,record));record.bytes=16;
    record.policy=2;assert(!pin(api,0x10000000,record));
    std::puts("actual module pin core: 8 FakeAPI cases passed (no Windows execution)");
}
