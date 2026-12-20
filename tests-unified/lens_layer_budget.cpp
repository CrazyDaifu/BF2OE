#include "../lens-mvp/source/probe_budget.hpp"
using namespace bf2oe_probe_budget;

// Scheduling only. Simulate proof outcomes, never assume that a probe draws.
#define CHECK(condition) do { if(!(condition)) return __LINE__; } while(false)
int main(){
    {
        Budget b;
        DrawKey key{};key[0]=1;
        b.start_ads(0);
        b.cold.observe(key,1);
        b.cold.miss(true);b.cold.miss(true);
        CHECK(!b.cold.ready());
        b.cold.miss(true);
        CHECK(b.cold.ready());
        b.cold.observe(key,2);
        CHECK(!b.cold.ready());
        b.start_ads(5);
        CHECK(!b.cold.level);
        b.last.failure=Failure::SeedEmpty;b.last.seedRemaining=1;
        CHECK(!b.gpuGap(Decision::RetryCooldown,8));
        CHECK(b.gpuGap(Decision::RetryCooldown,8,true));
        CHECK(!b.gpuGap(Decision::RetryCooldown,1005,true));
        b.frameUsed=true;
        CHECK(!b.gpuGap(Decision::RetryCooldown,8,true));
    }
    {
        Budget b;Key key{};key[4]=1;
        b.start_ads(0);
        auto hud=[&](unsigned t){return b.begin(key,t,false,false,false,false,false,false,true);};
        CHECK(b.begin(key,400)==Decision::Probe);
        b.accepted(key);
        CHECK(hud(401)==Decision::FrameBudget);
        b.next_frame();
        CHECK(b.begin(key,417)==Decision::GlobalCooldown);
        CHECK(hud(417)==Decision::Probe);
        b.rejected(key,Failure::Permanent);
        b.next_frame();
        CHECK(hud(434)==Decision::RetryCooldown);
    }
    {
        Budget b;Key k{};k[4]=1;b.start_ads(0);
        auto attempt=[&](unsigned t,bool early){
            return b.begin(k,t,false,false,false,false,true,false,false,true,early);
        };
        CHECK(attempt(500,true)==Decision::Probe);
        b.rejected(k,Failure::SeedEmpty);
        CHECK(attempt(501,true)==Decision::FrameBudget);
        b.next_frame();CHECK(attempt(510,true)==Decision::Probe);
        b.rejected(k,Failure::Permanent);
        b.next_frame();CHECK(attempt(520,true)==Decision::RetryCooldown);
    }
    for(unsigned delay:{0u,299u,399u,750u}){
        for(unsigned phase=0;phase<4;++phase){
            Budget b;
            const unsigned start=0xffffff00u;
            b.start_ads(start);
            for(unsigned i=0;i<phase;++i)b.next_frame();
            Key a{},z{};
            a[4]=1;a[8]=120;a[10]=26;a[11]=800;a[12]=24;
            z=a;z[8]+=26;z[11]+=576;z[2]=7;z[3]=8;
            DrawKey first{},later{};
            first[0]=1;first[8]=4;first[9]=120;first[11]=26;first[12]=800;first[13]=24;
            later=first;later[9]+=26;later[12]+=576;later[6]=7;later[7]=8;later[35]=11;
            auto probe=[&](const Key& k,unsigned t,bool retry=false){
                return b.begin(k,start+delay+t,false,false,false,false,true,retry);
            };
            CHECK(probe(a,0)==Decision::Probe);
            b.rejected(a,Failure::SeedEmpty);
            b.layers.missed(first,start+delay);
            CHECK(probe(z,0)==Decision::FrameBudget);
            b.next_frame();
            CHECK(probe(a,4)!=Decision::Probe);
            CHECK(probe(z,4)==Decision::Probe);
            b.accepted(z);
            auto due=[&](const DrawKey& other,unsigned t){return b.layers.due(first,other,start+delay+t);};
            CHECK(!due(later,15));
            for(unsigned i:{0u,1u,2u,3u,4u,5u,8u,9u,10u,11u,13u,16u,20u,21u,27u,30u,36u}){
                auto changed=later;changed[i]++;
                CHECK(!due(changed,16));
            }
            auto overlap=later;overlap[12]=first[12]+1;
            CHECK(!due(overlap,16));
            for(unsigned t:{16u,48u,112u,224u}){
                b.next_frame();
                CHECK(due(later,t));
                CHECK(probe(a,t,true)==Decision::Probe);
                CHECK(probe(a,t,true)==Decision::FrameBudget);
                b.rejected(a,Failure::SeedEmpty);
            }
            CHECK(!due(later,240));
            CHECK(!b.entry(start+delay+300));
            for(unsigned t:{448u,896u}){
                b.next_frame();
                CHECK(due(later,t));
                CHECK(probe(a,t,true)==Decision::RetryCooldown);
                CHECK(b.begin(a,start+delay+t,false,true,false,false,true,true)==Decision::Probe);
                b.rejected(a,Failure::LayerPose);
            }
            CHECK(b.recoveryAttempts==2);
            CHECK(!due(later,950));
            CHECK(!b.layerWindow(start+delay+1000,true));
            b.start_ads(1000);
            CHECK(!due(later,240));
        }
    }
    // Both layers fail before a lock exists. A known second layer gets
    // the first recovery slot even on a discovery frame, across tick wrap.
    for(unsigned phase=0;phase<4;++phase){
        Budget b;
        const unsigned start=0xfffffff0u;
        b.start_ads(start-410);
        for(unsigned i=0;i<phase;++i)b.next_frame();
        Key a{},z{};a[4]=1;z=a;z[8]=42;
        auto draw=[&](const Key& k,unsigned t){
            return b.begin(k,start+t,false,k==z,false,false,true);
        };
        CHECK(draw(a,0)==Decision::Probe);
        b.rejected(a,Failure::LayerPose);
        CHECK(draw(z,0)==Decision::FrameBudget);
        b.next_frame();
        CHECK(draw(a,13)==Decision::RetryCooldown);
        CHECK(draw(z,13)==Decision::Probe);
        b.rejected(z,Failure::LayerPose);
        for(unsigned t:{19u,28u,29u,61u,109u,173u,263u}){
            b.next_frame();
            CHECK(draw(a,t)!=Decision::Probe);
            if(t<29){CHECK(draw(z,t)==Decision::RetryCooldown);continue;}
            CHECK(draw(z,t)==Decision::Probe&&b.last.poseRetry);
            CHECK(draw(z,t)==Decision::FrameBudget);
            b.rejected(z,Failure::LayerPose);
        }
        CHECK(b.entryAttempts==7);
        b.next_frame();
        CHECK(draw(z,275)==Decision::RetryCooldown);
        b.start_ads(0);
        CHECK(b.begin(z,410,false,true,false,false,true)==Decision::Probe);
        b.rejected(z,Failure::Permanent);
        b.next_frame();
        CHECK(b.begin(z,442,false,true,false,false,true)==Decision::RetryCooldown);
    }
    Budget b;
    Key a{};a[4]=1;
    b.start_ads(0);
    CHECK(b.begin(a,400)==Decision::Probe);
    b.rejected(a,Failure::Permanent);
    b.next_frame();
    CHECK(b.begin(a,416)==Decision::RetryCooldown);
    Key other=a;other[8]=2;
    CHECK(b.begin(other,416)==Decision::GlobalCooldown);
    b.start_ads(0);
    for(unsigned i=0;i<Budget::EntryLimit;++i){
        b.next_frame();a[8]=i;
        CHECK(b.begin(a,400+i,false,false,false,false,true)==Decision::Probe);
        b.rejected(a,Failure::Permanent);
    }
    b.next_frame();a[8]=90;
    CHECK(b.begin(a,420,false,false,false,false,true)==Decision::GlobalCooldown);
    b.restart_view(420);
    CHECK(b.begin(a,420,false,false,false,false,true)==Decision::Probe);
    b.restart_view(421);
    CHECK(b.begin(other,421,false,false,false,false,true)==Decision::FrameBudget);
    b.next_frame();
    CHECK(b.begin(other,433,false,false,false,false,true)==Decision::Probe);
    // Active glass after two empty retries: the GPU decision never moves
    // the scheduled CPU deadline or spends another entry credit.
    b.start_ads(0);
    for(unsigned now:{0u,34u,66u}){
        CHECK(b.begin(a,now,false,true)==Decision::Probe);
        b.rejected(a,Failure::SeedEmpty);b.next_frame();
    }
    auto cooling=b.begin(a,91,false,true);
    CHECK(b.gpuGap(cooling,91));
    b.frameUsed=true;
    CHECK(!b.gpuGap(cooling,91));
    CHECK(b.entryAttempts==3&&b.lastGlobal==66);
    b.next_frame();
    CHECK(b.begin(a,320,false,true)==Decision::Probe);
    // After leaving the scope for several frames the exact historical
    // candidate must be revalidated even on a discovery-reserve frame.
    b.accepted(a);
    for(int i=0;i<7;i++)b.next_frame();
    CHECK(b.frame%4==3);
    CHECK(b.begin(a,2000,false,false,false,false,true)==Decision::DiscoveryReserve);
    for(int i=0;i<4;i++)b.next_frame();
    CHECK(b.begin(a,2400,false,true,false,false,true)==Decision::Probe);
    CHECK(b.begin(other,2400,false,true,false,false,true)==Decision::FrameBudget);
    return 0;
}
