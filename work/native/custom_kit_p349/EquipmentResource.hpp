#pragma once
// Retired demo-redirect diagnostic ABI. Keep the exported layout for existing
// diagnostic readers; no runtime path matches or replaces a mod animation INC.
// Generic lifecycle remains opt-in through the mod's own animation triggers.
struct EquipmentResourceStats {U magic,version,matched,redirected,missing,badFs;};
extern "C" __declspec(dllexport) EquipmentResourceStats EquipmentLifecycleResourceDebug={0x31524c45,1};
