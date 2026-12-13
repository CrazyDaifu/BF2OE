#pragma once
#include "ActionCore.h"
namespace ActionCore {
// Authoritative future selection contract: emptiness and speed are orthogonal.
// Legacy ReloadVariant below is retained only for the P1 observer ABI.
struct ReloadConditions { Word ammunitionKnown,empty,fastRequested; };
struct ReloadPath { Word supported,nativeTimingValidated,durationMs; };
struct ReloadCapabilities { ReloadPath paths[4]; }; // normal, empty, fast, empty+fast
inline Word reloadPathIndex(const ReloadConditions& c) {
    return (c.empty?1u:0u)|(c.fastRequested?2u:0u);
}
inline const ReloadPath* supportedReloadPath(const ReloadConditions& c,const ReloadCapabilities& caps) {
    if(!c.ammunitionKnown)return 0;
    const ReloadPath& p=caps.paths[reloadPathIndex(c)];
    // Unknown/unsupported combinations use original reload; no forced fallback
    // to another custom variant and no magazine capacity changes.
    return p.supported && p.nativeTimingValidated && p.durationMs ? &p : 0;
}
// Future extension contract, not a replacement AmmoComp or reload implementation.
struct ReloadStartObservation {
    Word actor,weapon,actorEpoch,weaponEpoch;
    Word nativeAccepted;
    Word ammunitionKnown,usableRounds;
    Word chamberModelKnown,chamberLoaded;
};
struct ReloadTimingProfile {
    Word profileVersion,tacticalDurationMs,emptyDurationMs;
    Word tacticalNativePathValidated,emptyNativePathValidated;
};
inline ReloadVariant classifyReload(const ReloadStartObservation& s) {
    // Freeze this classification on acceptance; do not reclassify when the
    // magazine is temporarily removed, or when ammo refills mid-animation.
    if(!s.nativeAccepted||!s.ammunitionKnown)return ReloadUnknown;
    if(s.usableRounds)return TacticalReload;
    if(!s.chamberModelKnown)return ReloadUnknown;
    return s.chamberLoaded?TacticalReload:EmptyReload;
}
inline Word reloadDuration(ReloadVariant variant,const ReloadTimingProfile& p) {
    if(variant==TacticalReload&&p.tacticalNativePathValidated)return p.tacticalDurationMs;
    if(variant==EmptyReload&&p.emptyNativePathValidated)return p.emptyDurationMs;
    return 0; // unknown timing: use original native path, never instant completion
}
}
