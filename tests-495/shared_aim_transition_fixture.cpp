// The production selectors run unchanged. Engine resources and the identity binding are synthetic.
#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include "WeaponProfileParser.h"

using u8 = unsigned char;
using u32 = unsigned int;
enum { WeaponProfileIdMcx, WeaponProfileIdMk47 };
static int boundWeapon = WeaponProfileIdMcx;
static u32 optics;
static int checks;
static u32 profileMode[WeaponProfile::SlotCount];
static struct {WeaponProfile::Profile profile;} WeaponProfiles[2];
static u8 contextBytes[128], rootTrigger, modeTrigger, unknownTrigger;
static struct {void* root;void* context;void* enterNormal;} aim_mode_switch_state = {&rootTrigger,contextBytes,nullptr};
static struct {u32 stage;} mcx_m3;

template<class T> static T field(void* value, u32 offset) {
    T result;
    std::memcpy(&result, static_cast<u8*>(value) + offset, sizeof result);
    return result;
}
template<class T> static void store(void* value, u32 offset, T fieldValue) {
    std::memcpy(static_cast<u8*>(value) + offset, &fieldValue, sizeof fieldValue);
}
template<class T> static T engine(u32 address) {return reinterpret_cast<T>(address);}

// Offsets below are the bundle fields consumed by the production selectors;
// the animation pointer is deliberately a distinct fixture slot.
struct Bundle {u8 bytes[64];};
static Bundle nativeSide, nativeMain, nativeSwitch;
static Bundle enhancedSide[2], enhancedMain[2];
static Bundle forwardSwitch[2], reverseSwitch[2], customSwitch, customMkAim[3];
static u8 clipIdentity[2];
static bool enhancedAvailable = true;

static void initialize(Bundle& bundle, float length, bool backward = false, unsigned animation = 0) {
    store(&bundle, 8, 1u);
    store(&bundle, 0x1c, length);
    store(&bundle, 0x2c, static_cast<u8>(backward));
    store(&bundle, 0x30, static_cast<void*>(&clipIdentity[animation]));
}

static void check(bool result, const char* message) {
    ++checks;
    if (!result) throw std::runtime_error(message);
}

static void* mcx_named(void* context, const char* name, bool trigger = false) {
    if (context != contextBytes || !name) return nullptr;
    if (trigger) {
        if (!std::strcmp(name, "root")) return &rootTrigger;
        if (!std::strcmp(name, "ac_aim_mode")) return &modeTrigger;
        return nullptr;
    }
    if (!std::strcmp(name, "ac_aim_enter_side")) return &nativeSide;
    if (!std::strcmp(name, "ac_aim_enter_normal")) return &nativeMain;
    if (!std::strcmp(name, "ac_aim_transition")) return &nativeSwitch;
    if (!std::strcmp(name, "zoomTransition")) return &enhancedMain[0];
    if (!std::strcmp(name, "ac_MCXSE_tozoom_alt")) return &enhancedMain[1];
    int variant = std::strstr(name, "_alt") ? 1 : 0;
    if (std::strstr(name, "ac_MCX_balanced_enter_side_")) return &enhancedSide[variant];
    if (std::strstr(name, "ac_normal_to_side_")) return &forwardSwitch[variant];
    if (std::strstr(name, "ac_side_to_normal_")) return &reverseSwitch[variant];
    return nullptr;
}

static int WeaponProfileContextIndex(void* context) {return context == contextBytes ? boundWeapon : -1;}
static WeaponProfile::ActionPlayback WeaponProfilePlayback(void*,u32 slot) {
    return WeaponProfile::PlaybackSettings(WeaponProfiles[boundWeapon].profile,slot);
}
static bool mcx_live(void* context) {return WeaponProfileContextIndex(context) == WeaponProfileIdMcx;}
static u32 mcx_variant(void*) {return optics;}
static void* RootSingleAnimation(void* bundle) {
    return bundle && field<u32>(bundle, 8) == 1 ? field<void*>(bundle, 0x30) : nullptr;
}
static void* WeaponProfileBundle(void* context, u32 which, u32 variant, const char* baseline) {
    if (profileMode[which] == WeaponProfile::Off || !enhancedAvailable || !mcx_named(context, baseline)) return nullptr;
    if (boundWeapon == WeaponProfileIdMk47) {
        if (which == WeaponProfile::MainIn) return &customMkAim[0];
        if (which == WeaponProfile::SideIn) return &customMkAim[1];
        if (which == WeaponProfile::MainToSide) return &customMkAim[2];
        return nullptr;
    }
    if (which == WeaponProfile::SideIn) return &enhancedSide[variant];
    if (which == WeaponProfile::MainIn) return &enhancedMain[variant];
    return mcx_named(context, baseline);
}
static void* McxProfileBundle(void* context, u32 which, u32 variant, const char* baseline) {
    return mcx_live(context) ? WeaponProfileBundle(context, which, variant, baseline) : nullptr;
}
static void* WeaponProfileAlternateBundle(void*, u32, u32, const char*) {return nullptr;}
static u32 WeaponVariantIndex(u32) {return 0;}

#include "McxSideExit.h"
#include "WeaponProfileMk47.h"
#include "WeaponActionFades.h"

struct Dispatch {void* bundle; float start, rate; bool accepted;};
static void contextMask(u32 now, u32 previous) {
    store(contextBytes, 8, now);
    store(contextBytes, 12, previous);
}
static Dispatch dispatchSide(float rate, float start = 1.0f, u32 priority = 10000, void* trigger = &rootTrigger) {
    Dispatch result{&nativeSide, start, rate, false};
    WeaponProfile::ActionPlayback playback{};
    result.accepted = McxSideExitSelect(contextBytes, trigger, result.bundle, priority, result.start, result.rate,playback);
    WeaponActionSetRateForLength(result.bundle,playback.seconds,result.rate);
    return result;
}
static void checkSideFallback(Dispatch result, float originalRate, float originalStart, const char* message) {
    check(!result.accepted && result.bundle == &nativeSide && result.rate == originalRate && result.start == originalStart, message);
}
static void checkNativeSide(Dispatch result,float rate,const char* message) {
    check(result.accepted&&result.bundle==&nativeSide&&result.rate==rate&&result.start==1.0f,message);
}

static void verify() {
    initialize(nativeSide, .15f);
    initialize(nativeMain, .15f);
    aim_mode_switch_state.enterNormal=&nativeMain;
    initialize(nativeSwitch, .3f);
    for (int v = 0; v < 2; ++v) {
        initialize(enhancedSide[v], .3f);
        initialize(enhancedMain[v], .15f);
        initialize(forwardSwitch[v], .3f);
        initialize(reverseSwitch[v], .3f, true);
    }
    initialize(customMkAim[0],.2f);
    initialize(customMkAim[1],.3f);
    initialize(customMkAim[2],.15f);

    for (optics = 0; optics < 2; ++optics) {
        contextMask(20, 16);
        auto entry = dispatchSide(1.0f);
        check(entry.accepted && entry.bundle == &enhancedSide[optics] && entry.start == 1.0f && entry.rate == 2.0f,
              "MCX plays the configured .30-second side clip in the native .15-second main-entry window");
        contextMask(16, 20);
        auto exit = dispatchSide(-1.0f);
        check(exit.accepted && exit.bundle == entry.bundle && exit.start == 1.0f && exit.rate == -2.0f,
              "MCX side exit reverses the same clip with the same inherited duration");
        auto repeated = dispatchSide(-1.0f);
        check(repeated.accepted && repeated.bundle == exit.bundle && repeated.rate == exit.rate,
              "repeating the isolated native dispatch chooses the same asset and direction");
        for (u32 flag : {0x28u, 0x29u, 0x2bu, 0x2cu, 0x2du}) {
            store(entry.bundle, flag, static_cast<u8>(1));
            checkNativeSide(dispatchSide(-1.0f), -1.0f, "unsupported flags leave the native reverse fallback intact");
            contextMask(20, 16);
            checkNativeSide(dispatchSide(1.0f), 1.0f, "entry validates that its resource can also play in reverse");
            contextMask(16, 20);
            store(entry.bundle, flag, static_cast<u8>(0));
        }
        store(entry.bundle, 0x1c, 0.f);
        checkNativeSide(dispatchSide(-1.0f), -1.0f, "wrong enhanced duration preserves the native reverse fallback");
        store(entry.bundle, 0x1c, .3f);

        for (bool entering : {false, true}) {
            contextMask(entering?4:0, entering?0:4);
            void* main = &nativeMain;
            WeaponProfile::ActionPlayback playback{};
            check(!McxSideExitSelect(contextBytes, &rootTrigger, main, 10000, 1.0f, entering?1.0f:-1.0f,playback) &&
                  main == &nativeMain && playback.seconds==0,
                  "MCX main entry and exit retain the engine's original Bundle in both attachment states");
        }

        check(McxSharedModeTransitionReady(&forwardSwitch[optics], &reverseSwitch[optics]),
              "MAIN→SIDE and SIDE→MAIN may share one asset via opposite bundle flags");
        auto play = McxModeSelectPlay(&forwardSwitch[optics], &reverseSwitch[optics], true);
        check(play.bundle == &forwardSwitch[optics] && play.start == -1.f && play.rate == 1.f,
              "the forward selection owns both the clip and clock");
        play = McxModeSelectPlay(&forwardSwitch[optics], &reverseSwitch[optics], false);
        check(play.bundle == &reverseSwitch[optics] && play.start == -1.f && play.rate == 1.f,
              "the native reverse wrapper keeps the original fade when source and clock are shared");
        check(!McxSharedModeTransitionReady(&forwardSwitch[optics], &forwardSwitch[optics]),
              "two forward bundles cannot satisfy the reversible mode transition");
        store(&reverseSwitch[optics], 0x30, static_cast<void*>(&clipIdentity[1]));
        check(!McxSharedModeTransitionReady(&forwardSwitch[optics], &reverseSwitch[optics]),
              "two different clips cannot satisfy the shared mode transition");
        store(&reverseSwitch[optics], 0x30, static_cast<void*>(&clipIdentity[0]));
        store(&reverseSwitch[optics], 8, 2u);
        check(!McxSharedModeTransitionReady(&forwardSwitch[optics], &reverseSwitch[optics]),
              "a multi-animation bundle cannot prove the shared mode transition");
        store(&reverseSwitch[optics], 8, 1u);
        store(&reverseSwitch[optics], 0x1c, .31f);
        check(!McxSharedModeTransitionReady(&forwardSwitch[optics], &reverseSwitch[optics]),
              "forward and reverse mode transition clocks must match");
    }

    initialize(customSwitch, .5f, false, 1);
    store(&customSwitch, 0x24, .125f);
    auto reverse = McxModeSelectPlay(&customSwitch, &reverseSwitch[0], false);
    check(reverse.bundle == &customSwitch && reverse.start == 1.f && reverse.rate == -1.f,
          "a custom forward source is reversed at the same speed rather than replaced with an unrelated wrapper");
    float progress = -1.f;
    check(McxModeProgress(reverse.bundle, .125f, reverse.rate, true, progress) && progress == .375f &&
          !McxModeEnded(reverse.bundle, progress, true), "the negative-rate receipt measures progress toward zero without forward fade completion");
    check(McxModeProgress(reverse.bundle, 0.f, reverse.rate, true, progress) && progress == .5f &&
          McxModeEnded(reverse.bundle, progress, true), "the true reverse endpoint completes the receipt");
    check(!McxModeProgress(reverse.bundle, .125f, 1.f, true, progress), "a positive-rate instance cannot satisfy the reverse receipt");
    check(McxModeProgress(reverse.bundle, .4f, 1.f, false, progress) && McxModeEnded(reverse.bundle, progress, false),
          "ordinary forward and wrapped reverse paths retain their native fade endpoint");

    optics = 0;
    contextMask(16, 20);
    checkSideFallback(dispatchSide(-1.0f, 1.0f, 9999), -1.0f, 1.0f, "non-root priority is untouched");
    checkSideFallback(dispatchSide(-1.0f, .5f), -1.0f, .5f, "non-native start is untouched");
    checkSideFallback(dispatchSide(-.5f), -.5f, 1.0f, "non-native rate is untouched");
    checkSideFallback(dispatchSide(-1.0f, 1.0f, 10000, &unknownTrigger), -1.0f, 1.0f, "foreign trigger is untouched");
    mcx_m3.stage = 1;
    checkSideFallback(dispatchSide(-1.0f), -1.0f, 1.0f, "active mode switch keeps dedicated side exit from taking ownership");
    mcx_m3.stage = 0;
    enhancedAvailable = false;
    initialize(nativeSide,.3f);
    checkNativeSide(dispatchSide(-1.0f), -2.0f, "unavailable enhanced resource leaves stock side art on the main-entry clock");
    initialize(nativeSide,.15f);
    enhancedAvailable = true;
    contextMask(16, 16);
    checkSideFallback(dispatchSide(-1.0f), -1.0f, 1.0f, "missing falling ADS edge cannot map an exit");

    boundWeapon = WeaponProfileIdMk47;
    contextMask(16, 20);
    checkSideFallback(dispatchSide(-1.0f), -1.0f, 1.0f, "MK47 cannot claim the MCX-only selector");
    contextMask(4, 0);
    check(WeaponProfileMk47Map(contextBytes, &nativeMain, 1.0f, &rootTrigger, 10000) == &customMkAim[0],
          "MK47 authored main entry is selected forward");
    contextMask(0, 4);
    check(WeaponProfileMk47Map(contextBytes, &nativeMain, -1.0f, &rootTrigger, 10000) == &customMkAim[0],
          "MK47 authored main entry is reused for the exact native reverse dispatch");
    check(WeaponProfileMk47Map(contextBytes, &nativeMain, -1.0f, &unknownTrigger, 10000) == &nativeMain,
          "MK47 reverse main dispatch requires its real trigger");
    store(&customMkAim[0], 0x2c, static_cast<u8>(1));
    check(WeaponProfileMk47Map(contextBytes, &nativeMain, -1.0f, &rootTrigger, 10000) == &nativeMain,
          "MK47 falls back if authored main is already flagged backwards");
    store(&customMkAim[0], 0x2c, static_cast<u8>(0));
    store(&customMkAim[0], 8, 2u);
    check(WeaponProfileMk47Map(contextBytes, &nativeMain, -1.0f, &rootTrigger, 10000) == &nativeMain,
          "MK47 falls back if a single authored animation cannot be proven");
    store(&customMkAim[0], 8, 1u);
    contextMask(16, 20);
    WeaponProfile::ActionPlayback playback{};
    void* side=WeaponProfileMk47Map(contextBytes, &nativeSide, -1.0f, &rootTrigger, 10000,nullptr,&playback);
    float rate=-1.f;
    check(side==&customMkAim[1]&&playback.seconds==.2f&&WeaponActionSetRateForLength(side,playback.seconds,rate)&&rate==-1.5f,
          "MK47 uses the resolved .20-second main resource for its .30-second side exit");
    contextMask(20, 4);
    check(WeaponProfileMk47Map(contextBytes, &nativeSwitch, 1.0f, &modeTrigger, 10000) == &customMkAim[2],
          "MK47 has one authored main-to-side source");
    contextMask(4, 20);
    check(WeaponProfileMk47Map(contextBytes, &nativeSwitch, -1.0f, &modeTrigger, 10000) == &customMkAim[2],
          "MK47 reuses that same source for side-to-main backwards playback");
    check(WeaponProfileMk47Map(contextBytes, &nativeSwitch, -1.0f, &rootTrigger, 10000) == &nativeSwitch,
          "MK47 reverse view switch does not capture other triggers");
}

extern "C" void WINAPI Run(HWND, HINSTANCE, LPSTR, int) {
    FILE* report = nullptr;
    if (fopen_s(&report, "fixture-result.txt", "w") || !report) ExitProcess(1);
    try {
        verify();
        std::fprintf(report, "Shared aim transition checks=%d\n", checks);
        std::fclose(report);
    } catch (const std::exception& error) {
        std::fprintf(report, "FAIL after check %d: %s\n", checks, error.what());
        std::fclose(report);
        ExitProcess(1);
    }
}
