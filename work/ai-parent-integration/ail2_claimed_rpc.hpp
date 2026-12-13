#pragma once
#include "ail2_owner_snapshot_windows.hpp"
// Include AFTER current live_binding_core.hpp + generated binding. This is the
// actual implementation of its synchronous Rpc contract, not a declaration.
namespace bf2oe_live {
class ClaimedSessionRpc {
 HANDLE process_;uintptr_t module_;bf2oe_owner_snapshot::Expected expected_;
 const bf2oe_owner_snapshot::Authority* cached_;bf2oe_owner_snapshot::Authority observed_{};
public:
 ClaimedSessionRpc(HANDLE process,uint32_t pid,uint64_t ticks,uintptr_t module,uint32_t lane,
    const bf2oe_owner_snapshot::Authority* cached=nullptr)
   :process_(process),module_(module),expected_(bf2oe_owner_snapshot::expected(pid,ticks,lane)),cached_(cached){}
 SessionExpectation expectation()const{SessionExpectation e{};e.moduleLow=expected_.session[0];e.moduleHigh=expected_.session[1];e.sessionLow=expected_.session[2];e.sessionHigh=expected_.session[3];e.leaseLow=expected_.lease[0];e.leaseHigh=expected_.lease[1];return e;}
 const bf2oe_owner_snapshot::Authority& authority()const{return observed_;}
 bool completed_session_snapshot_rpc(uint32_t pid,uint64_t ticks,Module product,uintptr_t exportAddress,
      uint32_t version,uint32_t bytes,uint32_t* status,unsigned char* out,size_t outBytes){
  require(status&&out&&outBytes==96&&version==2&&bytes==96,"ACP2 snapshot result buffer/ABI");*status=UINT32_MAX;
  require(pid==expected_.targetPid&&ticks==expected_.targetCreation&&product.base==PackagedBinding.product.preferredBase&&
    exportAddress==product.base+PackagedBinding.sessionApi.snapshotRva,"ACP2 same-build host export identity");
  if(cached_){
   bf2oe_owner_snapshot::live(process_,expected_.targetPid,expected_.targetCreation);
   bf2oe_owner_snapshot::Handle owner(OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,expected_.ownerPid));
   bf2oe_owner_snapshot::live(owner.h,expected_.ownerPid,expected_.ownerCreation);
   const auto& a=cached_->expected;const auto& b=expected_;
   require(a.targetPid==b.targetPid&&a.targetCreation==b.targetCreation&&a.ownerPid==b.ownerPid&&a.ownerCreation==b.ownerCreation&&a.lane==b.lane&&
     std::memcmp(a.session,b.session,16)==0&&std::memcmp(a.lease,b.lease,8)==0,"frozen authority identity changed");
   // The host's pipe thread is frozen too. Use ONLY the exact already-claimed
   // long execution ticket witnessed before suspension; never acquire here.
   bf2oe_owner_snapshot::check(cached_->snapshot,expected_,module_,true);observed_=*cached_;
  }else observed_=bf2oe_owner_snapshot::snapshot(process_,expected_,module_,true);
  std::memcpy(out,&observed_.snapshot,96);*status=0;return true;
 }
};
}
