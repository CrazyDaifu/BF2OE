#include <windows.h>
#include <stdio.h>
#include "ai_route.hpp"
#include "ai-product/core/ai_product_coordinator.hpp"
using bf2oe_ai_session::Snapshot;
using bf2oe_ai_session::AbiMagic;
using bf2oe_ai_session::AbiVersion;
using bf2oe_ai_session::SessionReferencePolicy;
using bf2oe_ai_session::Unbound;
using bf2oe_ai_session::ModuleBound;
using bf2oe_ai_session::Idle;
using bf2oe_ai_route::RejectReason;
using bf2oe_ai_route::pre_load_reject;
using bf2oe_ai_route::reject;
using bf2oe_ai_route::allow_v022_fallback;
using bf2oe_ai_route::claim_v022_fallback;
using bf2oe_ai_route::ProductRouteChoice;
using bf2oe_ai_route::select_product_route;
using bf2oe_ai_route::uses_async_bridge;
static Snapshot empty_unbound(){
    Snapshot s={};s.magic=AbiMagic;s.version=AbiVersion;s.bytes=sizeof(Snapshot);
    s.policy=SessionReferencePolicy;s.phase=Unbound;s.operation=Idle;return s;
}
int main(){
    const auto missing=pre_load_reject(RejectReason::FileOpen,2);
    const auto mismatch=pre_load_reject(RejectReason::HashMismatch,23);
    const auto postLoad=reject(RejectReason::LoadFailure,126);
    Snapshot s=empty_unbound();
    if(!allow_v022_fallback(true,missing,false,false,s))return 1;
    bool attempted=false;
    if(!claim_v022_fallback(true,missing,false,false,s,attempted)||!attempted)return 14;
    if(claim_v022_fallback(true,missing,false,false,s,attempted))return 15;
    if(select_product_route(true,false,false)!=ProductRouteChoice::AsyncBridge||
       !uses_async_bridge(ProductRouteChoice::AsyncBridge)||uses_async_bridge(ProductRouteChoice::TrustedV022))return 16;
    // Successful fallback latches V022. An engine unload consumes only its
    // ordinary reference; it must not clear this per-process route decision.
    bool fallbackActive=true;unsigned v022Loads=0,v022Unloads=0,refs=0,asyncWatchers=0;
    for(unsigned map=0;map<2;++map) {
        const auto route=select_product_route(true,attempted,fallbackActive);
        if(route!=ProductRouteChoice::TrustedV022)return 17;
        if(uses_async_bridge(route))++asyncWatchers;
        ++refs;++v022Loads;--refs;++v022Unloads;
    }
    if(refs||v022Loads!=2||v022Unloads!=2||asyncWatchers)return 18;
    if(select_product_route(true,true,false)!=ProductRouteChoice::Reject)return 19;
    if(select_product_route(true,false,true)!=ProductRouteChoice::Reject)return 20;
    if(select_product_route(false,false,false)!=ProductRouteChoice::TrustedV022)return 21;

    struct TestPlatform {
        void lock() noexcept {}
        void unlock() noexcept {}
        void engine_lock() noexcept {}
        void engine_unlock() noexcept {}
        bf2oe_ai_session::ReleaseResult release_module(bf2oe_ai_session::Word) noexcept {
            return {ERROR_INVALID_STATE,false};
        }
    } platform;
    bf2oe_ai_product::Product<TestPlatform> product(platform);
    product.load_succeeded(0x1000,0x2000); // V022 load with no verified async bind.
    const Snapshot nativeOnly=product.snapshot();
    if(nativeOnly.phase!=Unbound||nativeOnly.moduleBase||nativeOnly.ownedModule||
       !bf2oe_ai_session::zero(nativeOnly.lease)||nativeOnly.stopRequested)return 22;
    bf2oe_ai_product::Event event{};
    if(product.peek_event(event))return 23;
    if(product.safe_tick(0x1000,0x2000,true)!=bf2oe_ai_session::WrongPhase)return 24;
    if(product.peek_event(event))return 25;
    if(!allow_v022_fallback(true,mismatch,false,false,s))return 2;
    if(allow_v022_fallback(false,missing,false,false,s))return 3;
    if(allow_v022_fallback(true,postLoad,false,false,s))return 4;
    if(allow_v022_fallback(true,missing,true,false,s))return 5;
    if(allow_v022_fallback(true,missing,false,true,s))return 6;
    s.phase=ModuleBound;if(allow_v022_fallback(true,missing,false,false,s))return 7;
    s=empty_unbound();s.lease.low=1;if(allow_v022_fallback(true,missing,false,false,s))return 8;
    s=empty_unbound();s.ownedModule=0x1234;if(allow_v022_fallback(true,missing,false,false,s))return 9;
    s=empty_unbound();s.operation=1;if(allow_v022_fallback(true,missing,false,false,s))return 10;
    s=empty_unbound();s.executions[0]=1;if(allow_v022_fallback(true,missing,false,false,s))return 11;
    s=empty_unbound();s.stopRequested=1;if(allow_v022_fallback(true,missing,false,false,s))return 12;
    s=empty_unbound();s.magic=0;if(allow_v022_fallback(true,missing,false,false,s))return 13;
    puts("PASS fallback route: one initial async request, then trusted V022 on two load/unload cycles without async watcher; unbound V022 route emits no MapReady/lease event");
    return 0;
}
