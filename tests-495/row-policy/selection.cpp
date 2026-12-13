#include <cstdio>
#include "lens_effect_policy.hpp"
#include "SwimVerticalPolicy.h"
#include "VaultMotionPolicy.h"

constexpr unsigned RuntimeConfigVersion=141;
struct {
    unsigned magic,version,LensRegionRecognitionEnabled,LensMagnificationPrototypeEnabled,
        LensAdsReticleClipEnabled,AiEnhancementEnabled,AiAsyncEnabled;
} RuntimeConfig;
unsigned long BF2OELensComponentFlags(){@BF2OELensComponentFlags@}
unsigned long BF2OELensMagnificationPrototypeEnabled(){@BF2OELensMagnificationPrototypeEnabled@}
unsigned long BF2OEAIAsyncBridgeRequested(){@BF2OEAIAsyncBridgeRequested@}

#define CHECK(x) if(!(x))return #x
static const char* check(){
    using namespace bf2oe_lens_effect;
    for(unsigned i=0;i<32;i++){
        RuntimeConfig={0x32434642u,141,i&1,(i>>1)&1,(i>>2)&1,(i>>3)&1,(i>>4)&1};
        unsigned expected=(i&1)?PostProcessing|((i&2)?Magnification:0)|((i&4)?AdsReticleClip:0):0;
        CHECK(BF2OELensComponentFlags()==expected);
        CHECK(BF2OELensMagnificationPrototypeEnabled()==((i&3)==3));
        CHECK(BF2OEAIAsyncBridgeRequested()==((i&24)==24));
        RuntimeConfig.version++;
        CHECK(!BF2OELensComponentFlags()&&!BF2OELensMagnificationPrototypeEnabled()&&!BF2OEAIAsyncBridgeRequested());
    }
    using namespace SwimVerticalPolicy;
    unsigned held=0;
    CHECK(suppress(held,Controls,Rise,true)==(Owns|Controls));
    CHECK(suppress(held,Controls,Rise,false)==Rise);
    CHECK(!suppress(held,Controls,0,false));
    CHECK(intent(Crouch)==-1&&intent(Rise|Crouch)==1);
    using namespace VaultMotion;
    JumpEdge edge={};
    CHECK(!edge.sample(1,1,false,false)&&edge.sample(1,1,true,false));
    CHECK(!edge.sample(1,1,true,false)&&!edge.sample(2,1,true,false));
    CHECK(!edge.sample(2,1,false,true)&&!edge.sample(2,1,true,false));
    CHECK(!edge.sample(2,1,false,false)&&edge.sample(2,1,true,false));
    CHECK(afterAds(false,true,1,0)==Discard&&afterAds(true,false,1,0)==Discard);
    CHECK(afterAds(true,true,1,0)==UsePlan&&afterAds(true,true,0,adsTimeoutMs)==UseNativeJump);
    VaultPresentationClock::Clock clock={};
    clock.commit(.5f,10,20);
    clock.land(20);
    CHECK(clock.cameraProgress(20)==clock.progress(20));
    CHECK(clock.cameraProgress(190)==1.f&&clock.progress(190)<1.f&&clock.live(190));
    CHECK(!clock.live(350)&&clock.progress(350)==1.f);
    return "PASS";
}
extern "C" void __stdcall Run(void*,void*,char*,int){
    FILE* out=nullptr;
    if(!fopen_s(&out,"result.txt","w")){fputs(check(),out);fclose(out);}
}
