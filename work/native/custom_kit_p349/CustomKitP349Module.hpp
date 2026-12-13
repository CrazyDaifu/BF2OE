#pragma once
// P349 accepted custom-kit module. One configuration cell, default OFF.
// Include once at the end of the current native/runtime.cpp translation unit.
// All native installation/shared-entry dispatch belongs to the core assembler.
extern "C" __declspec(dllexport) unsigned int CustomKitP349Enabled=0;
#include "../action_core/WeaponProfileTweakName.h"
namespace CustomKitP349 {
#include "RuntimeBody.hpp"
}
