#include "../lens-mvp/source/candidate_schedule.hpp"
#include "../lens-mvp/source/seed_run_model.hpp"
#include "../lens-mvp/source/shader_sampler_binding.hpp"
#include "../work/native/action_core/LensFovEpisode.h"

#define CHECK(expr) do {if(!(expr))return __LINE__;} while(false)
int main(){
    using namespace LensFovEpisode;
    State s{};
    Identity id{1,2,3,4,5,6,7,1};
    Policy p{11,12,13,14,15,16};
    s.setMode(1);
    CHECK(!s.observe(id,true,15,p,false,true,true));
    CHECK(!s.waitingGlassTarget(id,p));
    CHECK(s.waitingGlassTarget(id,p,21)==21);
    auto deferred=s;
    deferred.entries[0]={Deferred,id,p,21};
    CHECK(!deferred.waitingGlassTarget(id,p,21));
    CHECK(s.observe(id,true,21,p,true,true,false));
    CHECK(!s.waitingGlassTarget(id,p,21));
    CHECK(s.learn(id,21,p));
    CHECK(!s.waitingGlassTarget(id,p));
    s.input(id,false);
    CHECK(!s.observe(id,true,15,p,false,true,true));
    const auto status=s.status();
    CHECK(s.waitingGlassTarget(id,p)==21&&status==s.status());
    CHECK(!s.waitingGlassTarget(id,p,22));
    auto changed=id;
    ++changed.weaponSerial;
    CHECK(!s.waitingGlassTarget(changed,p));
    changed=id;++changed.level;
    CHECK(!s.waitingGlassTarget(changed,p));
    auto policy=p;++policy.threshold;
    CHECK(!s.waitingGlassTarget(id,policy));
    CHECK(s.observe(id,true,21,p,true,true,false));
    CHECK(!s.waitingGlassTarget(id,p));
    s.setMode(2);
    CHECK(!s.waitingGlassTarget(id,p));
    using namespace bf2oe_candidate_schedule;
    // No K1 history, shader checksum or renderer name is part of this shortlist.
    {
        Key current{};for(unsigned i:{4u,5u,6u,7u,20u,21u,27u,35u})current[i]=1;
        current[8]=4;current[11]=18;current[13]=16;
        CHECK(standalone_draw(current));
        current[11]=217;current[13]=396;CHECK(standalone_draw(current));
        current[13]=395;CHECK(!standalone_draw(current));
        current[11]=4;current[13]=2;CHECK(!standalone_draw(current));
        current[11]=49;current[13]=48;CHECK(standalone_draw(current));
        for(unsigned i:{4u,5u,6u,7u,20u,21u,27u,35u}){
            auto missing=current;missing[i]=0;CHECK(!standalone_draw(missing));
        }
        // A stripped, single-sampler PS can support a GPU proof. It never
        // supplies a texture name or qualifies a manual marker.
        using namespace bf2oe_shader_sampler;
        unsigned code[]{0xffff0300,0x0200001f,0x90000000,0xa00f0800,
                        0x03000042,0x800f0000,0x80e40000,0xa0e40800,0xffff};
        auto single=resolve(code,9);
        CHECK(single.reason==Reason::Missing&&single.supports_aperture());
        code[7]++;CHECK(!resolve(code,9).supports_aperture());
        code[3]++;CHECK(!resolve(code,9).supports_aperture());
        CHECK(!resolve(code,8).supports_aperture());
    }
    {
        // CND Force capture. Both the geometry range and the color target
        // change. The new draw must still run its own aperture proof.
        Key a={1,2,3,4,5,6,7,8,4,48648,0,28,165198,42,0,0,1600,900,0,1065353216,
               11,12,1600,900,21,0,0,3,1,1,0,0,0,0,0,13,0};
        auto b=a;b[9]=31735;b[11]=44;b[12]=107316;b[13]=40;b[20]=14;
        CHECK(!bf2oe_ads_lock::color_target_reproof_matches(a,b));
        auto offer=[](const Key& oldKey,const Key& next){
            bf2oe_ads_lock::State state;
            state.acquire(oldKey);state.presented(1,.6f,.6f);state.end_frame();
            return state.may_reprove_lod(next,1,.6f);
        };
        CHECK(offer(a,b)&&offer(b,a));
        for(unsigned i:{0u,1u,2u,3u,4u,5u,6u,7u,8u,10u,16u,21u,24u,28u,35u,36u}){
            auto other=b;++other[i];CHECK(!offer(a,other));
        }
        auto overlap=b;overlap[12]=a[12]-3;CHECK(!offer(a,overlap));
        overlap=b;overlap[9]=a[9]-1;CHECK(!offer(a,overlap));
        b[20]=a[20];CHECK(!offer(a,b));
        bf2oe_ads_lock::State state;
        state.acquire(a);state.presented(1,.6f,.6f);
        CHECK(!state.may_reprove_lod(b,2,.9f)); // original still present
        state.end_frame();
        CHECK(state.may_reprove_lod(b,2,.6f));
        CHECK(!state.may_reprove_lod(b,1,.9f)); // wait one missing interval
        state.end_frame();
        CHECK(state.may_reprove_lod(b,1,.9f));
        CHECK(!state.may_reprove_lod(b,1,.6f));
        CHECK(!state.may_reprove_lod(b,1,.60001f));
        state.presented(1,.72f,.6f);
        CHECK(!state.may_reprove_lod(b,1,.9f));
        CHECK(state.match(a)); // a rejected proof never consumed the lock
        state.clear();CHECK(!state.may_reprove_lod(b,2,.9f));
    }
    Key glass{},zoom{};
    glass[0]=1;glass[4]=2;glass[5]=3;glass[20]=4;glass[21]=5;
    glass[9]=100;glass[11]=52;glass[13]=48;
    zoom=glass;zoom[9]=200;zoom[6]=6;zoom[7]=7;zoom[35]=8;
    CHECK(same_zoom_domain(glass,zoom)&&glass_topology(glass,zoom));
    zoom[11]=26;zoom[13]=24;
    CHECK(glass_topology(glass,zoom));
    {
        Key a=glass,b=zoom;a[8]=b[8]=4;b[27]=1;
        CHECK(paired_lod(a,b));
        b[35]=0;CHECK(!paired_lod(a,b));b[35]=8;
        b[4]++;CHECK(!paired_lod(a,b));b[4]--;
        b[20]++;CHECK(!paired_lod(a,b));b[20]--;
        a[11]=50;a[13]=48;b[11]=217;b[13]=396;
        CHECK(paired_lod(a,b));
        b[13]++;CHECK(!paired_lod(a,b));
        b[13]=396;b[9]=a[9];CHECK(!paired_lod(a,b));
    }
    for(unsigned i:{0u,1u,2u,3u,4u,5u,8u,16u,20u,21u,30u,36u}){
        auto other=zoom;++other[i];
        CHECK(!same_zoom_domain(glass,other));
    }
    Failures failures;
    failures.rejected(glass,9302,true);
    auto variant=glass;variant[12]+=36;
    CHECK(!failures.provisional(glass,9302)&&failures.provisional(glass,9303));
    CHECK(!failures.provisional(variant,9303)&&!failures.provisional(glass,9304));
    CHECK(!failures.cooling(variant,9304));
    failures.rejected(variant,9303,true);
    CHECK(failures.cooling(variant,9303)&&!failures.cooling(variant,9304));
    CHECK(!failures.provisional(variant,9304));
    auto foreign=variant;foreign[5]++;
    failures.rejected(foreign,9303,true);
    CHECK(failures.cooling(foreign,9304));
    failures.rejected(variant,9305,true);
    CHECK(failures.cooling(variant,9306));
    failures.competing=true;
    CHECK(!failures.provisional(glass,9303));
    failures.clear();
    CHECK(!failures.provisional(glass,9303));
    auto sortA=glass;
    sortA[8]=4;sortA[12]=182721;sortA[13]=138;
    auto sortB=sortA;sortB[12]+=414;
    CHECK(bf2oe_ads_lock::legacy_sort_candidate(sortA,sortB));
    CHECK(bf2oe_ads_lock::legacy_sort_candidate(sortB,sortA));
    ++sortB[12];CHECK(!bf2oe_ads_lock::legacy_sort_candidate(sortA,sortB));
    --sortB[12];++sortB[20];CHECK(!bf2oe_ads_lock::legacy_sort_candidate(sortA,sortB));
    std::vector<uint32_t> raw(99);std::vector<uint8_t> picked(99);
    for(int y=2;y<=6;y++){
        for(int x=2;x<=6;++x){raw[11*y+x]=0xff010000u;picked[11*y+x]=1;}
        raw[11*y+9]=0xff010000u;
    }
    auto exact=[&](){return seed_run_model::matches_selected_rows(raw,picked,11,9,2,2,10,7);};
    CHECK(exact());
    picked[25]=0;CHECK(!exact());
    picked[25]=1;
    for(int x=4;x<=6;++x){raw[22+x]=0;picked[22+x]=0;}
    raw[27]=0xff010000u;
    CHECK(!exact()); // the closer unselected run cannot replace the chosen row
    ZoomReturn handoff;
    CHECK(!handoff.allows(glass,zoom,1,.306f,.306f));
    handoff.observe(glass,1,.776f,.776f);
    CHECK(!handoff.allows(glass,zoom,1,.776f,.776f));
    CHECK(!handoff.allows(glass,zoom,1,.50f,.306f));
    handoff.observe(glass,1,.7563f,.306f);
    auto sorted=glass;sorted[12]+=96;
    handoff.observe(sorted,1,.308f,.306f);
    CHECK(handoff.allows(sorted,zoom,1,.306f,.306f));
    CHECK(!handoff.allows(glass,zoom,1,.306f,.306f));
    CHECK(!handoff.allows(sorted,zoom,2,.306f,.306f));
    CHECK(!handoff.allows(sorted,zoom,1,1.1f,1.1f));
    for(unsigned i:{0u,1u,2u,3u,4u,5u,8u,11u,13u,16u,20u,21u,30u,36u}){
        auto other=zoom;++other[i];
        CHECK(!handoff.allows(sorted,other,1,.306f,.306f));
    }
    handoff.clear();
    CHECK(!handoff.allows(sorted,zoom,1,.306f,.306f));
    ++zoom[13];CHECK(!glass_topology(glass,zoom));
    return 0;
}
