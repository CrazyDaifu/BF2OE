#pragma once
#define NOMINMAX
#include <windows.h>
#include <memory>
#include <string>
#include "spatial_types.h"
namespace aispatial {
enum class Mode { Thread, Process };
enum class Submit { Submitted, Busy, Dead, Invalid };
enum class Take { Ready, Empty, Stale, Dead };
// All methods must have one host owner; lifecycle operations are never tick callbacks.
class Service {
 struct Impl; std::unique_ptr<Impl> impl;
 public:
 Service(); ~Service();
 Service(const Service&) = delete; Service& operator=(const Service&) = delete;
 void init(Mode, const std::wstring& workerExecutable = L"", uint32_t fixtureDelayMs = 0);
 void shutdown();
 Submit try_submit(const Snapshot&);
 // Ready means transport/session/epoch match only. Host must validate membership,
 // observation tokens, geometry/scene revision, and age before any engine adoption.
 // No native object identity or engine apply is supplied by this shadow service.
 Take try_take(Result&, uint32_t expectedEpoch);
 uint64_t session() const;
 // Test seam only: asks Windows to terminate this service's own child.
 void terminate_child_for_test();
};
int worker_main(const std::wstring& base);
}
