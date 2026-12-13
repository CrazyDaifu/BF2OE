#pragma once
// Source-only integration query. This reports loaded startup configuration,
// never service availability or a UI/disk draft. RuntimeConfig stays immutable
// after startup; a future live writer requires its own admission serialization.
struct BF2OEAiSettingsProof {
    u32 magic, version, bytes, configMagic, configVersion, configBytes;
    u32 parentEnabled, childRequested, debugRequested;
};
typedef char BF2OEAiSettingsProofSize[sizeof(BF2OEAiSettingsProof)==36?1:-1];
extern "C" u32 __cdecl BF2OEQueryAiSettings(BF2OEAiSettingsProof* out,u32 bytes) {
    if(!out || bytes!=sizeof(BF2OEAiSettingsProof))return 0;
    // Clear first, so failure cannot leave an old positive proof in the caller.
    out->magic=0;out->version=0;out->bytes=0;out->configMagic=0;
    out->configVersion=0;out->configBytes=0;
    out->parentEnabled=0;out->childRequested=0;out->debugRequested=0;
    if(RuntimeConfig.magic!=0x32434642u || RuntimeConfig.version!=RuntimeConfigVersion)return 0;
    const u32 parent=RuntimeConfig.AiEnhancementEnabled;
    const u32 child=RuntimeConfig.AiAsyncEnabled;
    const u32 debug=RuntimeConfig.AiAsyncDebugEnabled;
    if(parent>1u || child>1u || debug>1u)return 0;
    out->version=1;out->bytes=sizeof(BF2OEAiSettingsProof);
    out->configMagic=RuntimeConfig.magic;out->configVersion=RuntimeConfigVersion;
    out->configBytes=sizeof(Config);out->parentEnabled=parent;
    out->childRequested=child;out->debugRequested=debug;
    out->magic=0x31514941u; // AIQ1; not a readiness/adoption/cleanup receipt.
    return 1;
}
