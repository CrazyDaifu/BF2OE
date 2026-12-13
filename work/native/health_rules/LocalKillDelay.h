#pragma once
// Included inside HealthRules after the existing armor and cap primitives.
// One local, already-damaged owner receipt; ordinary Soldier/BOT regen is unchanged.
struct LocalDelayGrant {
    NativeIdentityCell actor;
    void *player,*armor;
    RegenState* state;
    u32 damageSerial,skipSerial;
};
static LocalDelayGrant g_localDelay={};
static u32 g_delayBusy=0,g_delayEpoch=0,g_damageSerial=0;
static bool kill_delay_enabled(){return enabled()&&RuntimeConfig.healthRegenKillSkipDelayEnabled!=0;}
static u32 next_damage_serial(){if(!++g_damageSerial)++g_damageSerial;return g_damageSerial;}
static void clear_local_delay(){
    NativeIdentityCell old=g_localDelay.actor;
    g_localDelay.actor.object=g_localDelay.actor.proxy=0;g_localDelay.actor.id=0;
    g_localDelay.player=g_localDelay.armor=0;g_localDelay.state=0;
    g_localDelay.damageSerial=g_localDelay.skipSerial=0;
    NativeIdentityClear(old);
}
static void revoke_local_delay(void* armor=0){
    if(armor&&!g_delayBusy&&g_localDelay.armor!=armor)return;
    ++g_delayEpoch;g_localDelay.skipSerial=0;
    // A reentrant lifecycle call poisons the outer receipt but leaves its one
    // held proxy alive until the outer scope stops reading it.
    if(!g_delayBusy)clear_local_delay();
}
static void* decode_local_actor(void*& player){
    player=0;
    void* manager=*engine<void**>(0xa08f60);if(!manager)return 0;
    void* vt=field<void*>(manager,0);if(!vt||field<void*>(vt,0x30)!=engine<void*>(0x64e850))return 0;
    // EXE:X335: exact integer leaf; never execute Player44's cleanup branch.
    player=field<void*>(manager,0x60);if(!player)return 0;
    vt=field<void*>(player,0);
    if(!vt||field<void*>(vt,0x44)!=engine<void*>(0x4fdbf0)||!field<void*>(vt,0x68))return 0;
    void* proxy=field<void*>(player,0x80);if(!proxy)return 0;
    void* actor=field<void*>(proxy,4);
    return actor&&!(field<u8>(actor,4)&0x20)?actor:0;
}
static bool same_local_transaction(RegenState* s,void* armor,u32 serial,void* player,void* actor){
    // Check BSS state/lifetime before touching the engine armor again.
    if(!kill_delay_enabled()||!s||!serial||s->armor!=armor||s->damageSerial!=serial||!s->active)return false;
    void* current=0;void* liveActor=decode_local_actor(current);
    return current==player&&liveActor==actor&&field<void*>(armor,0x0c)==actor;
}
static bool validate_local_delay(RegenState* s,void* armor,void* expectedPlayer){
    if(g_delayBusy){revoke_local_delay();return false;}
    g_delayBusy=1;
    const u32 epoch=g_delayEpoch,serial=g_localDelay.damageSerial;
    void* player=g_localDelay.player;void* actor=g_localDelay.actor.object;
    bool okay=expectedPlayer==player&&g_localDelay.state==s&&g_localDelay.armor==armor&&
        same_local_transaction(s,armor,serial,player,actor)&&NativeIdentityLive(g_localDelay.actor,actor);
    if(okay)okay=method<BoolMethod>(player,0x68)(player);
    if(okay)okay=g_delayEpoch==epoch&&same_local_transaction(s,armor,serial,player,actor)&&
        NativeIdentityLive(g_localDelay.actor,actor);
    if(okay)okay=armor_state(armor)==0;
    if(okay)okay=g_delayEpoch==epoch&&same_local_transaction(s,armor,serial,player,actor)&&
        NativeIdentityLive(g_localDelay.actor,actor)&&current_hp(armor)>0.0f&&max_hp(armor)>0.0f&&
        s->cap>current_hp(armor)+kEpsilon;
    g_delayBusy=0;
    if(!okay)revoke_local_delay();
    return okay;
}
static void refresh_local_delay(RegenState* s,void* armor){
    if(!kill_delay_enabled())return;
    if(!s||!s->active||!s->damageSerial){revoke_local_delay(armor);return;}
    void* player=0;void* actor=decode_local_actor(player);
    if(!actor||field<void*>(armor,0x0c)!=actor){revoke_local_delay(armor);return;}
    if(g_localDelay.state==s&&g_localDelay.armor==armor&&g_localDelay.player==player&&
       g_localDelay.damageSerial==s->damageSerial&&NativeIdentityLive(g_localDelay.actor,actor))return;
    if(g_delayBusy){revoke_local_delay();return;}
    g_delayBusy=1;
    const u32 serial=s->damageSerial;
    ++g_delayEpoch;clear_local_delay();
    const u32 epoch=g_delayEpoch;
    NativeIdentityCell candidate={};
    bool okay=same_local_transaction(s,armor,serial,player,actor)&&NativeIdentityCapture(candidate,actor);
    if(okay)okay=g_delayEpoch==epoch&&same_local_transaction(s,armor,serial,player,actor)&&NativeIdentityLive(candidate,actor);
    if(okay)okay=method<BoolMethod>(player,0x68)(player);
    if(okay)okay=g_delayEpoch==epoch&&same_local_transaction(s,armor,serial,player,actor)&&NativeIdentityLive(candidate,actor);
    if(okay)okay=armor_state(armor)==0;
    if(okay)okay=g_delayEpoch==epoch&&same_local_transaction(s,armor,serial,player,actor)&&
        NativeIdentityLive(candidate,actor)&&current_hp(armor)>0.0f&&max_hp(armor)>0.0f;
    if(okay){
        g_localDelay.actor=candidate;candidate.object=candidate.proxy=0;candidate.id=0;
        g_localDelay.player=player;g_localDelay.armor=armor;g_localDelay.state=s;g_localDelay.damageSerial=serial;
    }
    NativeIdentityClear(candidate);
    g_delayBusy=0;
    if(!okay)revoke_local_delay();
}
static bool local_delay_active(RegenState* s,void* armor){
    return g_localDelay.skipSerial&&g_localDelay.skipSerial==s->damageSerial&&
        validate_local_delay(s,armor,g_localDelay.player);
}
