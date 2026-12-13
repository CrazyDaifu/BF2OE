#pragma once
// Keep the legacy include path as a forwarding alias. The product and startup
// code must share one physical AIL2 ABI definition so both #pragma once guards
// identify the same header in a single translation unit.
#include "ai-product/core/ai_session_abi.hpp"
