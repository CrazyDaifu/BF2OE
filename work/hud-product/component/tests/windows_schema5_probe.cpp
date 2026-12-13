#include "../src/diagnostic_api.hpp"
#include "../src/transaction.hpp"
#include <cstdio>
#include <cstddef>
static_assert(hud_api::Version==5 && hudtx::kVersion==2,"Protocol/control pairing");
static_assert(sizeof(hud_api::Record)==136 && sizeof(hud_api::InstallArgs)==20 && sizeof(hudtx::Status)==348,"x86 interface");
int main(){printf("protocol=%lu txABI=%lu Snapshot=%u Record=%u InstallArgs=%u Status=%u CorrectiveStats=%u offsets_version=%u stats=%u batch=%u scope=%u ordinary=%u other=%u\n",hud_api::Version,hudtx::kVersion,unsigned(sizeof(hud_api::Snapshot)),unsigned(sizeof(hud_api::Record)),unsigned(sizeof(hud_api::InstallArgs)),unsigned(sizeof(hudtx::Status)),unsigned(sizeof(hud_log::CorrectiveStats)),unsigned(offsetof(hud_api::Snapshot,version)),unsigned(offsetof(hud_api::Snapshot,stats)),unsigned(offsetof(hud_api::Snapshot,batch)),unsigned(offsetof(hud_api::Snapshot,records)),unsigned(offsetof(hud_api::Snapshot,drawRecords)),unsigned(offsetof(hud_api::Snapshot,otherDrawRecords)));return 0;}
