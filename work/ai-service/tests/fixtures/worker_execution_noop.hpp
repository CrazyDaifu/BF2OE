#pragma once
#include <cstdint>
#include <ostream>

// Test-only counterfactual: the same selected computation with its optional
// observation calls disabled. Never included in the production worker build.
namespace worker_execution {
class Observation {
public:
 explicit Observation(unsigned) noexcept {}
 void job(unsigned, bool) noexcept {}
 void emit(std::ostream&, const char*, uint64_t, uint64_t) const noexcept {}
};
}
