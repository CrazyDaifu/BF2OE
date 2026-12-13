#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include "../work/native/action_core/WeaponProfileState.h"
#include "../work/native/action_core/WeaponProfilePolicy.h"

using u32 = unsigned int;
using u8 = unsigned char;
template<class T> static T& field(void* pointer, u32 offset) {
    return *reinterpret_cast<T*>(static_cast<u8*>(pointer) + offset);
}
template<class T> static T method(void* pointer, u32 offset) {
    return field<T>(field<void*>(pointer, 0), offset);
}

struct Bundle {
    u32 words[16] = {};
    Bundle() {
        field<void*>(words, 0) = this;
        field<u32>(words, 8) = 1;
        field<float>(words, 0x1c) = 1.0f;
    }
};

static std::map<std::string, void*> bundles, triggers;
static u32 nameText[8], templateTable[12], weaponTemplate[4];
static u32 fixtureActor[4], weapon[128], component[4], factory[8], context[32];
static void* selectedWeapon = weapon;
static void* local_actor() { return fixtureActor; }
static void* inspect_weapon(void*) { return selectedWeapon; }
static void* __fastcall nativeName(void*, void*) { return nameText; }
static unsigned draws;
static int __cdecl draw() { ++draws; return 1; }
static auto randomDraw = draw;

template<class T> static T engine(u32 address) {
    return address == 0x87f5d8 ? reinterpret_cast<T>(&randomDraw) : reinterpret_cast<T>(address);
}
static void* aim_mode_named_object(void* table, const char* name) {
    auto& names = *static_cast<std::map<std::string, void*>*>(table);
    auto item = names.find(name);
    return item == names.end() ? nullptr : item->second;
}
static bool WeaponFireAsset(void* asset) { return asset && field<u32>(asset, 0) == 1; }
#include "../work/native/action_core/WeaponProfileBinding.h"
static bool McxSidePrepareReferences(void*, u32) { return true; }
static void* mcx_named(void* c, const char* name, bool trigger = false) {
    return aim_mode_named_object(field<void*>(field<void*>(c, 0x48), trigger ? 4 : 8), name);
}
static bool EquipmentAcceptedFirstInstance(void*, void*) { return false; }
#include "../work/native/action_core/WeaponProfileRuntime.h"
static void* RootSingleAnimation(void* bundle) { return bundle; }
#include "../work/native/action_core/WeaponProfileMk47.h"

static void setup(u32 index, const char* declarations) {
    const char* name = WeaponProfileRegistrations[index].weapon;
    std::strcpy(reinterpret_cast<char*>(nameText) + 4, name);
    field<u32>(nameText, 0x14) = static_cast<u32>(std::strlen(name));
    field<u32>(nameText, 0x18) = 15;
    field<void*>(templateTable, 0x28) = reinterpret_cast<void*>(nativeName);
    field<void*>(weaponTemplate, 0) = templateTable;
    field<void*>(weapon, 0x14) = weaponTemplate;
    field<void*>(weapon, 0x1a4) = component;
    field<void*>(component, 0) = engine<void*>(0x8f6ca0);
    field<void*>(component, 4) = context;
    field<void*>(context, 0x48) = factory;
    field<void*>(factory, 4) = &triggers;
    field<void*>(factory, 8) = &bundles;
    WeaponProfileInvalidate(index);
    auto& record = WeaponProfiles[index];
    const std::string text = std::string("rem implicit identity\n") + declarations;
    WeaponProfile::Parser parser;
    if (!parser.Read(text.data(), static_cast<u32>(text.size()), record.profile)) std::abort();
    record.status = record.issued = 1;
    record.factory = factory;
}

struct SharedBundle {
    Bundle bundle;
    u32 head[2] = {}, animation[4] = {};

    void init(void* type, void* asset, float length) {
        field<void*>(bundle.words, 0) = type;
        field<void*>(bundle.words, 4) = head;
        field<void*>(head, 0) = animation;
        field<void*>(head, 4) = animation;
        field<void*>(animation, 0) = head;
        field<void*>(animation, 0xc) = asset;
        field<float>(bundle.words, 0x1c) = length;
    }
    float length() { return field<float>(bundle.words, 0x1c); }
};

static int verify_shared_fire_restart() {
    for (u32 index = 0; index < WeaponProfileCount; ++index) {
        const bool mcx = index == WeaponProfileIdMcx;
        const char* sideName = mcx ? "ac_MCXSE_zoom_fire_side" : "zoom_fire";
        const char* sideTriggerName = mcx ? "zoom_side_fire" : "zoom_fire";
        for (u8 restart : {u8(0), u8(1)}) {
            for (u32 damaged = 0; damaged < 6; ++damaged) {
                char type;
                u32 asset[20] = {1}, foreign[20] = {1}, hipTrigger[16] = {}, sideTrigger[16] = {};
                field<float>(asset, 8) = field<float>(foreign, 8) = .375f;
                const float sideLength = mcx ? .208333f : .375f;
                SharedBundle hip, side, main;
                hip.init(&type, asset, .375f);
                side.init(&type, damaged == 1 ? foreign : asset, sideLength);
                main.init(&type, asset, .375f);
                field<u8>(hip.bundle.words, 0x2a) = restart;
                field<u8>(side.bundle.words, 0x2a) = 1-restart;
                field<float>(side.bundle.words, 0x20) = .025f;
                field<float>(side.bundle.words, 0x24) = .060f;
                field<u8>(side.bundle.words, 0x2b) = damaged == 4;
                void* hipBundles[] = {hip.bundle.words};
                void* sideBundles[] = {side.bundle.words, main.bundle.words};
                field<void*>(hipTrigger, 0) = field<void*>(sideTrigger, 0) = engine<void*>(0x941408);
                field<void*>(hipTrigger, 8) = hipBundles;
                field<void*>(hipTrigger, 0xc) = hipBundles+1;
                field<void*>(sideTrigger, 8) = sideBundles;
                field<void*>(sideTrigger, 0xc) = sideBundles+(damaged == 3 ? 2 : 1);
                field<u32>(hipTrigger, 0x30) = 1;
                field<u32>(sideTrigger, 0x30) = damaged == 2 ? 2 : 1;
                if (damaged == 5) {
                    field<void*>(sideTrigger, 0x18) = hipBundles;
                    field<void*>(sideTrigger, 0x1c) = hipBundles+1;
                }
                bundles = {{"fire", hip.bundle.words}, {sideName, side.bundle.words},
                           {mcx ? "zoom_fire" : "zoom_normal_fire", main.bundle.words}};
                triggers = {{"fire", hipTrigger}, {sideTriggerName, sideTrigger}};
                setup(index, "");
                u32 expected[16];
                std::memcpy(expected, side.bundle.words, sizeof(expected));
                if (!damaged) field<u8>(expected, 0x2a) = restart;
                if (WeaponProfileBinding(weapon, context) != index ||
                    std::memcmp(expected, side.bundle.words, sizeof(expected)) ||
                    field<u8>(hip.bundle.words, 0x2a) != restart ||
                    field<u8>(main.bundle.words, 0x2a) != 0) return 39;
            }
        }
    }
    bundles.clear();
    triggers.clear();
    return 0;
}

static int verify_mcx_timing() {
    static const char* const fireNames[] = {
        "fire", "ac_MCXSE_zoom_fire_side", "ac_MCXSE_zoom_fire_side_base", "ac_MCXSE_zoom_fire_side_alt"
    };
    static const char* const aimNames[] = {
        "ac_aim_enter_normal", "ac_MCXSE_tozoom_alt", "ac_normal_to_side_base",
        "ac_normal_to_side_alt", "ac_side_to_normal_base", "ac_side_to_normal_alt"
    };
    u32 fireAsset[20] = {1}, foreign[20] = {1}, reloadAsset[20] = {1}, entryAsset[20] = {1};
    field<float>(fireAsset, 8) = field<float>(foreign, 8) = .375f;
    field<float>(reloadAsset, 8) = 1.2f;
    field<float>(entryAsset, 8) = .15f;

    // Canonical graph and one independently damaged group at a time. The
    // reduced graph still has a complete main/side switch.
    for (u32 damaged = 0; damaged < 4; ++damaged) {
        bundles.clear();
        SharedBundle fire[4], aim[6], shared[2][5];
        char type;
        for (u32 i = 0; i < 4; ++i) {
            fire[i].init(&type, damaged == 1 && i == 3 ? foreign : fireAsset, .375f);
            bundles[fireNames[i]] = fire[i].bundle.words;
        }
        for (u32 i = 0; i < 2; ++i) {
            const auto& spec = mcx_shared_clip_specs[i];
            void* asset = i ? entryAsset : reloadAsset;
            for (u32 n = 0; n < 3; ++n) if (spec.baseline[n]) {
                shared[i][n].init(&type, asset, spec.sourceLength);
                bundles[spec.baseline[n]] = shared[i][n].bundle.words;
            }
            for (u32 n = 0; n < 2; ++n) {
                shared[i][n+3].init(&type, asset, spec.sourceLength);
                bundles[spec.retimed[n]] = shared[i][n+3].bundle.words;
                field<float>(shared[i][n+3].bundle.words, 0x24) = .025f;
            }
        }
        if (damaged == 2) field<void*>(shared[0][4].animation, 0xc) = foreign;
        if (damaged == 3) field<u8>(shared[1][4].bundle.words, 0x28) = 1;
        for (u32 n = 0; n < 6; ++n) {
            aim[n].init(&type, entryAsset, n < 2 ? .15f : .35f);
            bundles[aimNames[n]] = aim[n].bundle.words;
        }
        setup(WeaponProfileIdMcx, "");
        auto& profile = WeaponProfiles[WeaponProfileIdMcx];
        if (WeaponProfileBinding(weapon, context) != WeaponProfileIdMcx || !profile.validated ||
            profile.status != 1 || !profile.issued || profile.factory != factory) return 10;
        if (fire[0].length() != .375f) return 11;
        for (u32 i = 1; i < 4; ++i)
            if (fire[i].length() != (damaged == 1 ? .375f : .208333f)) return 12;
        for (u32 i = 0; i < 2; ++i) {
            const auto& spec = mcx_shared_clip_specs[i];
            bool accepted = damaged != i+2;
            if ((mcx_shared_clip_timing.clips[i].source != nullptr) != accepted) return 13;
            for (u32 n = 3; n < 5; ++n) {
                if (shared[i][n].length() != (accepted ? spec.length : spec.sourceLength)) return 14;
                if (field<float>(shared[i][n].bundle.words, 0x24) != .025f) return 15;
            }
        }
        if (!WeaponProfileAimEnabled(weapon, context)) return 16;
        for (u32 v = 0; v < 2; ++v) {
            // MAIN is native, while the single SIDE source and direction of
            // the reversible mode transition still have configured fallbacks.
            if (WeaponProfileBundle(context, WeaponProfile::MainIn, v, aimNames[v]) ||
                WeaponProfileBundle(context, WeaponProfile::MainToSide, v, aimNames[2+v]) != aim[2+v].bundle.words ||
                WeaponProfileBundle(context, WeaponProfile::SideToMain, v, aimNames[4+v]))
                return 26;
            const auto& entry = mcx_shared_clip_specs[1];
            if (WeaponProfileBundle(context, WeaponProfile::SideIn, v, entry.retimed[v]) != shared[1][3+v].bundle.words)
                return 27;
        }
        if (WeaponProfileBundle(context, WeaponProfile::SideOut, 0, aimNames[0])) return 28;
        field<u32>(aim[2].bundle.words, 8) = 2;
        if (WeaponProfileAimEnabled(weapon, context) || WeaponProfileBinding(weapon, context) != WeaponProfileIdMcx) return 17;
    }
    return 0;
}

static int verify_aim_topology() {
    for (u32 index = 0; index < WeaponProfileCount; ++index) {
        setup(index, "");
        SharedBundle enterMain, enterSide, transition;
        u32 asset[20] = {1};
        char type;
        enterMain.init(&type, asset, .15f);
        enterSide.init(&type, asset, .15f);
        transition.init(&type, asset, .35f);
        u32 root[16] = {}, mode[16] = {}, hip[4] = {}, main[4] = {}, side[4] = {};
        void* rootChildren[] = {mode, hip};
        void* modeChildren[] = {side, main};
        void* rootBundles[] = {enterMain.bundle.words};
        void* modeBundles[] = {transition.bundle.words, enterMain.bundle.words};
        field<void*>(root, 0) = field<void*>(mode, 0) = engine<void*>(0x941610);
        field<u32>(root, 0x30) = 4;
        field<u32>(mode, 0x30) = 16;
        field<void*>(root, 0x18) = rootChildren;
        field<void*>(root, 0x1c) = rootChildren+2;
        field<void*>(mode, 0x18) = modeChildren;
        field<void*>(mode, 0x1c) = modeChildren+2;
        field<void*>(root, 8) = rootBundles;
        field<void*>(root, 0xc) = rootBundles+1;
        field<void*>(mode, 8) = modeBundles;
        field<void*>(mode, 0xc) = modeBundles+1;
        bundles = {{"ac_aim_enter_normal", enterMain.bundle.words}, {"ac_aim_enter_side", enterSide.bundle.words},
                   {"ac_aim_transition", transition.bundle.words}};
        triggers = {{"root",root},{"ac_aim_mode",mode},{"normal",hip},{"zoom_side",side},
                    {index==WeaponProfileIdMk47?"zoom_normal":"zoom",main}};
        AimModeContract contract;
        if (!aim_mode_contract(weapon, contract) || contract.modeTrigger != mode ||
            contract.enterNormal != enterMain.bundle.words) return 18;
        if (index == WeaponProfileIdMk47) {
            if (!WeaponProfileAimEnabled(weapon, context) ||
                WeaponProfileBundle(context, WeaponProfile::MainIn, 0, "ac_aim_enter_normal") != enterMain.bundle.words ||
                WeaponProfileBundle(context, WeaponProfile::SideIn, 0, "ac_aim_enter_side") != enterSide.bundle.words ||
                WeaponProfileBundle(context, WeaponProfile::MainToSide, 0, "ac_aim_transition") != transition.bundle.words)
                return 29;
            setup(index, "Action.aim.side.in unavailable\n");
            if (WeaponProfileAimEnabled(weapon, context) ||
                WeaponProfileBundle(context, WeaponProfile::SideIn, 0, "ac_aim_enter_side"))
                return 31;
            setup(index, "");
        }
        // BF2OE temporarily disables the transition and substitutes the
        // native SIDE entry. Both are legal states of the same graph.
        field<void*>(mode, 0xc) = modeBundles;
        rootBundles[0] = enterSide.bundle.words;
        if (!aim_mode_contract(weapon, contract)) return 19;
        WeaponProfileReject(index, WeaponProfile::BadIdentity);
        if (aim_mode_contract(weapon, contract) || !AimModeNativeContract(context,index,contract)) return 25;
        setup(index, "");
        field<void*>(mode, 0xc) = modeBundles+2;
        if (aim_mode_contract(weapon, contract)) return 20;
        field<void*>(mode, 0xc) = modeBundles+1;
        modeChildren[0] = main;
        modeChildren[1] = side;
        if (aim_mode_contract(weapon, contract)) return 21;
        modeChildren[0] = side;
        modeChildren[1] = main;
        modeBundles[0] = enterMain.bundle.words;
        if (aim_mode_contract(weapon, contract)) return 22;
        modeBundles[0] = transition.bundle.words;
        rootBundles[0] = transition.bundle.words;
        if (aim_mode_contract(weapon, contract)) return 23;
        rootBundles[0] = enterMain.bundle.words;
        triggers.erase("zoom_side");
        if (aim_mode_contract(weapon, contract)) return 24;
        bundles.clear();
        triggers.clear();
    }
    return 0;
}

static int verify_mcx_flip_defaults() {
    static const char* const names[] = {"ac_variant_hip_to_alt", "ac_variant_hip_to_base"};
    Bundle flips[2], custom;
    char kind;
    bundles.clear();
    for (u32 i = 0; i < 2; ++i) {
        field<void*>(flips[i].words, 0) = &kind;
        bundles[names[i]] = flips[i].words;
    }
    field<void*>(custom.words, 0) = &kind;
    bundles["custom-optic"] = custom.words;
    setup(WeaponProfileIdMcx, "");
    for (u32 v = 0; v < 2; ++v)
        if (McxProfileFlip(context, true, v) != flips[0].words || McxProfileFlip(context, false, v) != flips[1].words) return 32;
    const auto before = draws;
    setup(WeaponProfileIdMcx, "Action.optic.hip.toAlt custom-optic\n");
    if (McxProfileFlip(context, true, 0) != custom.words || McxProfileFlip(context, false, 1) != flips[1].words || draws != before) return 34;
    bundles.erase(names[1]);
    if (McxProfileFlip(context, false, 1)) return 35;
    setup(WeaponProfileIdMk47, "");
    if (McxProfileFlip(context, true, 0) ||
        WeaponProfileBundle(context, WeaponProfile::OpticHipAlt, 0, names[0])) return 37;
    auto templateName = reinterpret_cast<char*>(nameText) + 4;
    std::strcpy(templateName, "unregistered");
    field<u32>(nameText, 0x14) = 12;
    if (WeaponProfileAimEnabled(weapon, context) || McxProfileFlip(context, true, 0)) return 38;
    return 0;
}

extern "C" __declspec(dllexport) int __cdecl verify_weapon_profile_binding() {
    static Bundle deploy, alternate, run, newRun;
    field<void*>(alternate.words, 0) = &deploy;
    field<void*>(newRun.words, 0) = &run;
    bundles = {{"deploy", deploy.words}, {"backup", alternate.words}, {"zoom_still", run.words}, {"side-idle", newRun.words}};
    const u32 index = WeaponProfileIdMk47;
    setup(index, "Candidate.deploy.1 missing\nCandidate.deploy.2 backup\nAction.idle.sidezoom side-idle\n");
    auto& record = WeaponProfiles[index];
    if (WeaponProfileBinding(weapon, context) != index || !record.validated || record.status != 1 ||
        !record.issued || record.factory != factory || WeaponProfileDebug.reason != 30 ||
        WeaponProfileLocation.stage != 3 || WeaponProfileLocation.slot != WeaponProfile::Deploy) return 1;
    if (WeaponProfileMk47Map(context, deploy.words, 1.0f, &component) != alternate.words || draws != 0) return 2;
    if (WeaponProfileMk47Map(context, run.words, 1.0f) != newRun.words) return 3;
    WeaponProfileNativeLookup lookup = {factory};
    u32 slot = 0, variant = 0;
    if (WeaponProfile::References(record.profile, lookup, slot, variant) || slot != WeaponProfile::Deploy) return 4;

    setup(index, "Candidate.deploy.1 missing\nCandidate.deploy.2 missing-too\n");
    if (WeaponProfileMk47Map(context, deploy.words, 1.0f, &component) != deploy.words || draws != 0) return 5;
    setup(index, "Candidate.deploy.1 off\nCandidate.deploy.2 backup\n");
    if (WeaponProfileMk47Map(context, deploy.words, 1.0f, &component) != deploy.words || draws != 0) return 6;
    selectedWeapon = nullptr;
    if (WeaponProfileBinding(weapon, context) >= 0) return 7;
    selectedWeapon = weapon;
    field<void*>(context, 0x48) = &bundles;
    if (WeaponProfileBinding(weapon, context) >= 0) return 8;

    setup(WeaponProfileIdMcx, "Candidate.deploy.1 missing\n");
    if (WeaponProfileBinding(weapon, context) != WeaponProfileIdMcx || WeaponProfileDebug.reason != 30 ||
        WeaponProfiles[WeaponProfileIdMcx].status != 1 || WeaponProfileAimEnabled(weapon, context)) return 9;
    int restart = verify_shared_fire_restart();
    if (restart) return restart;
    int timing = verify_mcx_timing();
    if (timing) return timing;
    int aim = verify_aim_topology();
    return aim ? aim : verify_mcx_flip_defaults();
}
