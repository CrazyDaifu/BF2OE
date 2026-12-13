#pragma once
#include <cstdint>
namespace hudanchor {
// Diagnostic only; no reason grants placement authority.
enum class WideMapStatus : uint32_t { None, SelectorUnknown, EntryContext, ParentChanged,
 MapPathEffect, CandidateEffect, StructuralProof, StateChanged, OuterEffect, CandidatePictureGeometry, CandidateUnsupported, CandidateBarGeometry, CandidateBarCode,
 MapIdentity, MapGeometry, DomainHeader, MapBranch, CandidateProof, Recheck,
 GeometryInput, OuterChain, CandidateBranch, MapParent, Budget, CandidateLayout,
 MapRecheck, DomainRecheck, ManagerRecheck, ObservedMapGeometry, AuthoredFrameGeometry, InsetPictureOverlap };
struct WideMapEvidence {WideMapStatus reason=WideMapStatus::None;uint32_t node=0,observed=0;bool readable=false;};
}
