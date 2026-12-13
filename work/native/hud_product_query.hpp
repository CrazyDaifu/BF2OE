#pragma once
#include <stddef.h>
// Independent of AI: the existing Config owns HUD mode at byte 660.
static_assert(offsetof(Config,hudWidescreenMode)==660,"HUD stored config ABI");
struct HudProductQuery {u32 magic,version,bytes,configVersion,configBytes,modeOffset,configAddress;};
extern "C" __declspec(dllexport) u32 __cdecl BF2OEQueryHudSettings(HudProductQuery* out) {
 if(!out || RuntimeConfig.magic!=0x32434642u || RuntimeConfig.version!=RuntimeConfigVersion)return 0;
 out->magic=0x31514448u;out->version=1;out->bytes=sizeof(HudProductQuery);
 out->configVersion=RuntimeConfigVersion;out->configBytes=sizeof(Config);out->modeOffset=660;
 out->configAddress=(u32)&RuntimeConfig;return 1;
}
// Final packager fills this fixed-size DATA only, after helpers are built.
// Startup refuses zero/missing identities. No addresses or config move.
struct HudProductArtifactIdentity {u32 magic,version,bytes,dllBytes,loaderBytes;unsigned char dllSha[32],loaderSha[32];};
extern "C" __declspec(dllexport) HudProductArtifactIdentity HudProductArtifacts={0x31414448u,1,sizeof(HudProductArtifactIdentity),0,0,{0},{0}};
static_assert(sizeof(HudProductQuery)==28&&sizeof(HudProductArtifactIdentity)==84,"HUD query/artifact ABI");
