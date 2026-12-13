#pragma once

namespace bf2oe_ads_sight {
// Current local first-person view, read synchronously on the game thread.
// These are identity values. The worker must never dereference any of them.
struct Owner {
 unsigned size,actor,actorEpoch,weapon,weaponId,context,renderer,meshTemplate,lod;
 unsigned branch,zoom,level,fovBits,aimEpoch;
};
static_assert(sizeof(Owner)==56,"ADS sight owner ABI");

// The renderer supplies the instance it is drawing. A capture must originate
// from stable ADS with no mechanical animation in progress.
using Read= int (__cdecl*)(Owner*,unsigned drawnRenderer);
// Zero proof requests a fresh validated result. Nonzero proof checks the
// original view's identity and liveness without changing its decision.
// Only Fullscreen grants a proof. Other codes describe the fallback in Ctrl+F10.
enum Status : int {
 NotChecked=0, Fullscreen=3, Unbound, WrongThread, InvalidOwner, Busy, NoDraw,
 ChangedView, StaleDraw, NoRevision, ProjectionChanged, Unresolved, Ordinary,
 LostProof, PresentationBlocked, MissingIdle, InvalidPose, PublishFailed, Published
};
using Lookup= int (__cdecl*)(const Owner*,unsigned* proof);
}
