#pragma once
#include <windows.h>
#include "diagnostic_recording.hpp"
namespace hud_api {
static const DWORD Version=6;
using Record=hud_log::RecordT<DWORD>;
using Snapshot=hud_log::SnapshotT<DWORD>;
static_assert(sizeof(Record)==136,"Protocol 4 legacy record layout");
static_assert(std::is_trivially_copyable<Snapshot>::value,"Snapshot must remain a fixed byte copy");
struct InstallArgs { DWORD version,size,exe,renderer,correctiveTestRequested; };
static_assert(sizeof(InstallArgs)==20,"Corrective protocol 5 install arguments"); // Only after exact identity + windows gate.
}
