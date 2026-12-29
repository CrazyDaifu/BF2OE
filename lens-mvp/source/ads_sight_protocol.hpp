#pragma once

namespace bf2oe_ads_sight {
// Current local first-person view, read synchronously on the game thread.
// These are identity values. The worker must never dereference any of them.
struct Owner {
 unsigned size,actor,actorEpoch,weapon,weaponId,context,renderer,meshTemplate,lod;
 unsigned branch,zoom,level,fovBits,aimEpoch;
 unsigned weaponEpoch,stance,idleBundle;
 // Immutable, camera-relative mesh1 from the mounted ADS idle clip.
 // Only an alternate one-part LOD may use this in place of rendered bones.
 float idleBasis[4][3];
 unsigned verifiedParts; // Lookup output only. Always zero during identity checks.
};
static_assert(sizeof(Owner)==120,"ADS sight owner ABI");

// Both modes attest the displayed model and projection. Only IdleDraw
// may read live matrices. CheckProjection never learns an action pose.
// Explicit optional request. No view token is issued or consumed.
constexpr unsigned PartQuery=0x41525054u;
constexpr int PartReply=0x41525052;
constexpr int IdleDraw=1;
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
