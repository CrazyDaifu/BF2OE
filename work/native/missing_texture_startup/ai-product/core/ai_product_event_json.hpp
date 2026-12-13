#pragma once
#include "ai_product_protocol.hpp"
namespace bf2oe_ai_product {
// Fixed-capacity JSON writer. No CRT, heap, locale, printf or 64-bit divide helper.
class JsonWriter {
    char* out_; Word capacity_,used_=0; bool okay_=true;
public:
    JsonWriter(char* out,Word capacity):out_(out),capacity_(capacity){}
    void literal(const char* text) noexcept {while(*text)character(*text++);}
    void character(char c) noexcept {if(used_>=capacity_)okay_=false;else out_[used_++]=c;}
    void word(Word value) noexcept {char digits[10];Word n=0;do{digits[n++]=char('0'+value%10);value/=10;}while(value);while(n)character(digits[--n]);}
    void id_decimal(Id value) noexcept {
        char digits[20];Word count=0;
        do {Id quotient{};Word rem=0;
            for(int bit=63;bit>=0;--bit) {
                const Word source=bit>=32?((value.high>>(bit-32))&1u):((value.low>>bit)&1u);
                rem=(rem<<1)|source;
                if(rem>=10){rem-=10;if(bit>=32)quotient.high|=Word(1)<<(bit-32);else quotient.low|=Word(1)<<bit;}
            }
            digits[count++]=char('0'+rem);value=quotient;
        }while(!zero(value));
        while(count)character(digits[--count]);
    }
    void id_object(Id id) noexcept {literal("{\"low\":");word(id.low);literal(",\"high\":");word(id.high);character('}');}
    Word bytes() const noexcept{return okay_?used_:0;}
};
inline Word serialize_event(const Event& event,Word pid,Id creation,char* out,Word capacity) noexcept {
    if(event.type<EventReady||event.type>EventReleased)return 0;
    const Snapshot& s=event.snapshot;
    if(zero(s.session.module.incarnation)||zero(s.session.nonce))return 0;
    if(event.type!=EventReady&&(zero(s.lease)||zero(s.stopRequest)))return 0;
    JsonWriter j(out,capacity);j.literal("{\"schema\":\"BF2OE_AI_LIFECYCLE_PIPE_V2\",\"abi\":2,\"pid\":");j.word(pid);
    j.literal(",\"creation_ticks\":");j.id_decimal(creation);j.literal(",\"generation\":");j.id_decimal(s.session.nonce);
    j.literal(",\"module_token\":");j.id_object(s.session.module.incarnation);j.literal(",\"session_nonce\":");j.id_object(s.session.nonce);
    j.literal(",\"type\":\"");j.literal(event.type==EventReady?"map_ready":event.type==EventStop?"stop_requested":"module_lease_released");j.character('"');
    j.literal(",\"native_state\":{\"phase\":");j.word(s.phase);
    j.literal(",\"retired_lanes\":");j.word(s.retiredLanes);
    j.literal(",\"executions\":[");j.word(s.executions[0]);j.character(',');j.word(s.executions[1]);j.character(']');
    j.literal(",\"owned_module\":");j.word(s.ownedModule);j.literal(",\"operation\":");j.word(s.operation);
    j.literal(",\"status\":");j.word(s.lastStatus);j.literal(",\"platform_error\":");j.word(s.platformError);j.character('}');
    if(event.type==EventReady)j.literal(",\"native_receipt\":\"outer_40CFF9_same_generation_server_game_ready\"");
    else {j.literal(",\"lease_id\":");j.id_object(s.lease);j.literal(",\"stop_id\":");j.id_object(s.stopRequest);}
    j.character('}');return j.bytes();
}
}
