#pragma once
// POD-only, no CRT/imports. Loader residence is NOT engine initialization.
namespace bf2oe_ai_lifetime {
typedef unsigned int Word;
struct Record { Word magic,bytes,module,policy; };
static_assert(sizeof(Word)==4&&sizeof(Record)==16,"AIL1 DWORD layout");
static const Word Magic=0x314c4941u, ProcessLifetime=1;
// Called while the just-verified engine LoadLibrary reference still owns image.
// PIN is irreversible: there is deliberately no destructor/release operation.
template<class API> bool pin(API& api,Word module,volatile Record& record) {
    if(!module)return false;
    if(record.policy)return record.magic==Magic&&record.bytes==16&&record.module==module&&record.policy==ProcessLifetime;
    if(!api.pin(module))return false;
    record.magic=Magic;record.bytes=16;record.module=module;
    api.publish(record.policy,ProcessLifetime);return true;
}
}
