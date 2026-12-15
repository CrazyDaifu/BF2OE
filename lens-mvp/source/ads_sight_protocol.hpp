#pragma once

namespace bf2oe_ads_sight {
// Current local first-person view, read synchronously on the game thread.
// These are identity values. The worker must never dereference any of them.
struct Owner {
 unsigned size,actor,actorEpoch,weapon,weaponId,context,renderer,meshTemplate,lod;
 unsigned branch,zoom,level,fovBits,aimEpoch;
 unsigned verifiedParts; // Lookup output only. Always zero during identity checks.
};
static_assert(sizeof(Owner)==60,"ADS sight owner ABI");

// Only result 1 permits a pose capture from stable ADS. CheckProjection
// verifies a resumed view without sampling the moving reload bones.
using Read= int (__cdecl*)(Owner*,unsigned drawnRenderer);
// A zoom edge during a live reload may request a new token for the same
// previously confirmed scope. The next draw checks the projection only.
constexpr unsigned ResumeRequest=0xffffffffu;
constexpr int CheckProjection=2;
// Zero requests a fresh validated result. Other issued tokens check the
// original view's identity and liveness without changing its decision.
// Only Fullscreen grants a proof. Other codes describe the fallback in Ctrl+F10.
enum Status : int {
 NotChecked=0, Fullscreen=3, Unbound, WrongThread, InvalidOwner, Busy, NoDraw,
 ChangedView, StaleDraw, NoRevision, ProjectionChanged, Unresolved, Ordinary,
 LostProof, PresentationBlocked, MissingIdle, InvalidPose, PublishFailed, Published, ProbePending, GeometryUnavailable
};
using Lookup= int (__cdecl*)(Owner*,unsigned* proof);
}
