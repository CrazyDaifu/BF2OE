#pragma once
#include "ai_product_protocol.hpp"
#include "ai_session_lifetime.hpp"

// The singleton is constructed in permanently resident main-image storage.
// Platform supplies two DISTINCT nonrecursive gates: engine_lock/unlock protects
// this complete owner protocol; lock/unlock protects Controller internals. Order
// is engine then Controller. IPC never touches engine objects or DLL entrypoints.
namespace bf2oe_ai_product {
template<class Platform> class Product {
    Platform& p_;
    Controller<Platform> lifetime_;
    struct Guard { Platform& p; explicit Guard(Platform& x):p(x){p.engine_lock();}
        ~Guard(){p.engine_unlock();} Guard(const Guard&)=delete; };
    struct Lane { Word handle=0, pid=0; Id creation{}; ExecutionToken execution{};
        bool claimed=false, retired=false; } lanes_[2];
    ExecutionToken preflight_{};
    ModuleToken module_{};
    SessionToken session_{};
    LeaseToken lease_{};
    StopToken stop_{};
    SessionToken candidate_{};
    Word server_=0,game_=0;
    bool candidateValid_=false, admissionClosed_=true, nativeContinuation_=false;
    bool stopSent_=false, releaseSent_=false;
    Word fault_=0;
    Event events_[8]{}; Word head_=0,count_=0;
    void invalidate() noexcept { candidateValid_=false; server_=game_=0; }
    Word publish(Word type) noexcept {
        if(count_==8){fault_=EventQueueFull;admissionClosed_=true;return fault_;}
        events_[(head_+count_)%8]=Event{type,lifetime_.snapshot()};++count_;return Ok;
    }
    void clear_lanes() noexcept {
        // All handles must already have been closed after verified retirement.
        for(Word i=0;i<2;++i)lanes_[i]=Lane{};
    }
    Word release_locked() noexcept {
        const Status status=lifetime_.release_retired_reference(stop_);
        if(status!=Ok&&status!=AlreadyReleased)return status;
        if(!releaseSent_&&!zero(lease_.lease)) {
            if(publish(EventReleased)!=Ok)return fault_;
            releaseSent_=true;
        }
        return Ok;
    }
    void cancel_unleased_ready(SessionToken session) noexcept {
        // Pending readiness without a lease has no owner; superseding STOP may
        // discard only this scheduling hint, never STOP/release evidence.
        Word kept=0;
        for(Word i=0;i<count_;++i) {
            const Event event=events_[(head_+i)%8];
            if(event.type==EventReady&&same(event.snapshot.session,session))continue;
            events_[(head_+kept)%8]=event;++kept;
        }
        count_=kept;
    }
    Word stop_locked() noexcept {
        admissionClosed_=true;invalidate();
        const Snapshot initial=lifetime_.snapshot();
        if(zero(initial.lease))cancel_unleased_ready(initial.session);
        if(zero(initial.session.nonce))return lifetime_.has_session_or_debt()?WrongPhase:Ok;
        const Status status=lifetime_.request_stop_once(initial.session,stop_);
        if(status!=Ok)return status;
        if(!stopSent_&&!zero(initial.lease)) {
            if(publish(EventStop)!=Ok)return fault_;
            stopSent_=true;
        }
        // Under the SAME gate that admits ClaimLane, unclaimed means no lane
        // has ever entered PREPARE or any cold DLL call. This is native evidence
        // of never-started, not a fabricated worker acknowledgement.
        for(Word i=0;i<2;++i)if(!lanes_[i].claimed&&!lanes_[i].retired) {
            const Status s=lifetime_.confirm_lane_retired(stop_,i);
            if(s==NotQuiescent)continue; // synchronous preflight still owns execution
            if(s!=Ok&&s!=AlreadyReleased)return s;
            lanes_[i].retired=true;
        }
        // Only locally known NEVER-CLAIMED lanes may auto-release. Once an
        // owner was claimed, the supervisor must consume both retire replies
        // before its explicit Release op; a repeated engine STOP must not race
        // that acknowledgement and publish a premature release event.
        if(!lanes_[0].claimed&&!lanes_[1].claimed&&lanes_[0].retired&&lanes_[1].retired)return release_locked();
        return Ok;
    }
    bool lease_matches(LeaseToken l) const noexcept {return !zero(lease_.lease)&&same(l,lease_);}
public:
    explicit Product(Platform& p) noexcept:p_(p),lifetime_(p){}
    Product(const Product&)=delete;Product& operator=(const Product&)=delete;
    Word bind_verified(Word base,Word bytes,Word anchor,ModuleToken& out) noexcept {
        Guard guard(p_);
        if(fault_)return fault_;
        // New verified load is a fresh incarnation, never an autostart reopen.
        const Status s=lifetime_.bind_verified_module(base,bytes,anchor,out);
        if(s!=Ok)return s;
        module_=out;session_={};lease_={};stop_={};candidate_={};preflight_={};
        admissionClosed_=true;nativeContinuation_=false;stopSent_=releaseSent_=false;
        invalidate();clear_lanes();return Ok;
    }
    Word native_init_result(Word base,bool success) noexcept {
        Guard guard(p_);const Snapshot s=lifetime_.snapshot();
        if(s.moduleBase!=base)return NativeIdentityMismatch;
        if(!success){invalidate();admissionClosed_=true;return Ok;}
        Status result=lifetime_.module_init_succeeded(module_);
        if(result!=Ok)return result;
        result=lifetime_.begin_session(module_,session_);
        return result;
    }
    Word before_native_cleanup(Word base) noexcept {
        Guard guard(p_);const Snapshot s=lifetime_.snapshot();
        if(!s.moduleBase)return Ok; // no accepted private module, native-only path
        if(s.moduleBase!=base)return NativeIdentityMismatch;
        const Word status=stop_locked();if(status!=Ok)return status;
        if(zero(s.session.nonce)&&!lifetime_.has_session_or_debt())return Ok;
        // UNKNOWN direct cleanup never skips destruction and returns success.
        // Its caller must fail-fast if this proof is unavailable; ordinary menu
        // and rotation paths reached this only after their postponable barrier.
        if(lifetime_.query_transition(stop_)!=GrantTransition)return NotQuiescent;
        // Retirement is NOT a second continuation permit. A formerly leased
        // session must have the sole menu/rotation arbitration grant as well.
        return zero(s.lease)||nativeContinuation_?Ok:NotQuiescent;
    }
    Word native_module_absent(Word base) noexcept {
        Guard guard(p_);const Snapshot s=lifetime_.snapshot();
        if(s.moduleBase!=base)return NativeIdentityMismatch;
        invalidate();admissionClosed_=true;
        const Status status=lifetime_.confirm_native_module_unloaded(module_);
        if(status==Ok){module_={};session_={};lease_={};stop_={};nativeContinuation_=false;}
        return status;
    }
    Word request_transition(Word,StopToken& out) noexcept {
        Guard guard(p_);admissionClosed_=true;invalidate();out={};
        if(fault_)return 3; // transition::Failure
        if(!lifetime_.has_session_or_debt()) {
            nativeContinuation_=true;return 2; // NoSession, gate remains closed
        }
        const Word status=stop_locked();out=stop_;
        if(status!=Ok)return 3;
        return lifetime_.query_transition(stop_)==GrantTransition?1u:0u;
    }
    Word poll_transition(StopToken in,StopToken& out) noexcept {
        Guard guard(p_);out=in;
        if(fault_||!same(in,stop_))return 3;
        return lifetime_.query_transition(in)==GrantTransition?1u:0u;
    }
    void allowed(StopToken in,Word) noexcept {
        Guard guard(p_);
        if(same(in,stop_)&&lifetime_.query_transition(in)==GrantTransition)nativeContinuation_=true;
    }
    void load_succeeded(Word server,Word game) noexcept {
        Guard guard(p_);invalidate();
        if(fault_||!server||!game||zero(session_.nonce))return;
        const Snapshot s=lifetime_.snapshot();
        if(!same(s.session,session_)||s.stopRequested||s.phase!=SessionPreparing)return;
        if(lifetime_.confirm_load_succeeded(session_)!=Ok)return;
        candidate_=session_;server_=server;game_=game;candidateValid_=true;
    }
    void load_failed() noexcept {Guard guard(p_);invalidate();admissionClosed_=true;}
    Word safe_tick(Word server,Word game,bool nativeReady) noexcept {
        Guard guard(p_);
        if(fault_)return fault_;
        if(!candidateValid_||!nativeReady||server!=server_||game!=game_)return WrongPhase;
        const Snapshot s=lifetime_.snapshot();
        if(!same(candidate_,session_)||!same(s.session,candidate_)||s.phase!=LoadSucceeded||s.stopRequested)
            return StaleToken;
        Status status=lifetime_.confirm_map_ready(candidate_);if(status!=Ok)return status;
        admissionClosed_=false;nativeContinuation_=false;candidateValid_=false;
        const Word queued=publish(EventReady);
        if(queued!=Ok){stop_locked();return queued;}
        return Ok;
    }
    Snapshot snapshot() noexcept {Guard guard(p_);return lifetime_.snapshot();}
    // Event worker uses peek/ack so failed pipe writes never discard STOP.
    bool peek_event(Event& out) noexcept {Guard guard(p_);if(!count_)return false;out=events_[head_];return true;}
    void acknowledge_event(const Event& acknowledged) noexcept {
        Guard guard(p_);if(!count_)return;
        const Event& pending=events_[head_];
        if(pending.type==acknowledged.type&&same(pending.snapshot.session,acknowledged.snapshot.session)&&
           same(pending.snapshot.lease,acknowledged.snapshot.lease)&&same(pending.snapshot.stopRequest,acknowledged.snapshot.stopRequest)) {
            head_=(head_+1)%8;--count_;
        }
    }
private:
    // command() owns the engine gate across each operation AND completed reply.
    Word claim_lane_locked(LeaseToken lease,Word lane,Word pid,Id creation) noexcept {
        if(fault_)return fault_;
        if(admissionClosed_)return AdmissionClosed;
        if(lane>=2||!pid||zero(creation)||!lease_matches(lease))return InvalidInput;
        Lane& l=lanes_[lane];if(l.claimed||l.retired)return AlreadyOwned;
        const Word handle=p_.open_owner(pid,creation);if(!handle)return OwnerMismatch;
        ExecutionToken token{};const Status status=lifetime_.begin_execution(lease,lane,token);
        if(status!=Ok){p_.close_owner(handle);return status;}
        l.handle=handle;l.pid=pid;l.creation=creation;l.execution=token;l.claimed=true;
        return Ok;
    }
    Word retire_lane_locked(LeaseToken lease,StopToken stop,Word lane,Word pid,Id creation,Word proofs) noexcept {
        if(lane>=2||!lease_matches(lease)||!same(stop,stop_))return StaleToken;
        Lane& l=lanes_[lane];
        if(!l.claimed||l.pid!=pid||!same(l.creation,creation))return OwnerMismatch;
        if(l.retired)return AlreadyCompleted;
        if(proofs!=AllProof&&proofs!=PreparedWithoutWorkersProof)return ProofIncomplete;
        if(!p_.owner_exited(l.handle,pid,creation))return OwnerStillRunning;
        // Producer has joined all helper/RPC paths and validated exact immutable
        // DONE/CAPTURE/WORKER_EXIT receipts. Completion is in MAIN-image code,
        // never a DLL epilogue. The native retained lane-process handle joins it.
        Status status=lifetime_.end_execution(l.execution);if(status!=Ok)return status;
        status=lifetime_.confirm_lane_retired(stop,lane);if(status!=Ok)return status;
        if(!p_.close_owner(l.handle)){fault_=PlatformFailure;return fault_;}
        l.handle=0;l.retired=true;return Ok;
    }
    Word cancel_unstarted_locked(LeaseToken lease,StopToken stop,Word lane,Word pid,Id creation,Word proof) noexcept {
        if(lane>=2||!lease_matches(lease)||!same(stop,stop_))return StaleToken;
        Lane& l=lanes_[lane];
        if(!l.claimed||l.pid!=pid||!same(l.creation,creation))return OwnerMismatch;
        if(l.retired)return AlreadyCompleted;
        // Only the authenticated supervisor may attest its PREPARE marker was
        // never published, or a token-bound lane receipt proves target access
        // never began. Missing files, timeout and exit code are not that proof.
        if(proof!=NeverTargetProof)return ProofIncomplete;
        if(!p_.owner_exited(l.handle,pid,creation))return OwnerStillRunning;
        Status status=lifetime_.end_execution(l.execution);if(status!=Ok)return status;
        status=lifetime_.confirm_lane_retired(stop,lane);if(status!=Ok)return status;
        if(!p_.close_owner(l.handle)){fault_=PlatformFailure;return fault_;}
        l.handle=0;l.retired=true;return Ok;
    }
public:
    Word command(const Command& c,Response& response,Word targetPid,Id targetCreation) noexcept {
        for(Word i=0;i<32;++i)response.w[i]=0;
        response.w[0]=CommandMagic;response.w[1]=CommandVersion;response.w[2]=CommandBytes;
        response.w[3]=c.w[3];response.w[4]=c.w[4];
        Guard commandGuard(p_);
        Word status=InvalidInput;
        bool valid=c.w[0]==CommandMagic&&c.w[1]==CommandVersion&&c.w[2]==CommandBytes&&c.w[4]&&
            c.w[18]==targetPid&&same(Id{c.w[19],c.w[20]},targetCreation);
        for(Word i=21;i<32;++i)if(c.w[i])valid=false;
        if(valid)switch(c.w[3]) {
        case SnapshotOp:
            if(c.w[17]==0)status=Ok;
            else if(c.w[17]==1&&c.w[13]<2&&lease_matches(command_lease(c))) {
                const Lane& lane=lanes_[c.w[13]];
                status=lane.claimed&&!lane.retired&&lane.pid==c.w[14]&&same(lane.creation,Id{c.w[15],c.w[16]})&&
                    !zero(lane.execution.ticket)?Word(Ok):Word(OwnerMismatch);
            }else status=InvalidInput;
            break;
        case AcquireLeaseOp:{
            if(fault_)status=fault_;
            else if(admissionClosed_||!same(command_session(c),session_))status=AdmissionClosed;
            else {LeaseToken acquired{};status=lifetime_.acquire_lease(session_,acquired);
                const Snapshot observed=lifetime_.snapshot();
                if(status==Ok)lease_=acquired;
                else if(status==AlreadyOwned&&same(observed.session,session_)&&observed.ownedModule&&
                        same(observed.lease,lease_.lease)&&!zero(lease_.lease))status=Ok;
                else { // Failed/partial acquisition still owns its exact debt.
                    lease_=LeaseToken{observed.session,observed.lease};
                    admissionClosed_=true;invalidate();stop_locked();}}
            break;}
        case BeginPreflightOp:
            if(admissionClosed_||!lease_matches(command_lease(c)))status=AdmissionClosed;
            else if(!zero(preflight_.ticket))status=AlreadyOwned;
            else status=lifetime_.begin_execution(lease_,0,preflight_);
            break;
        case EndPreflightOp:
            if(!lease_matches(command_lease(c)))status=StaleToken;
            else if(zero(preflight_.ticket))status=AlreadyCompleted;
            else {status=lifetime_.end_execution(preflight_);
                if(status==Ok){preflight_={};if(lifetime_.snapshot().stopRequested)status=stop_locked();}}
            break;
        case ClaimLaneOp:status=claim_lane_locked(command_lease(c),c.w[13],c.w[14],Id{c.w[15],c.w[16]});break;
        case RetireLaneOp:status=retire_lane_locked(command_lease(c),command_stop(c),c.w[13],c.w[14],Id{c.w[15],c.w[16]},c.w[17]);break;
        case CancelUnstartedOp:status=cancel_unstarted_locked(command_lease(c),command_stop(c),c.w[13],c.w[14],Id{c.w[15],c.w[16]},c.w[17]);break;
        case ReleaseOp:{status=lease_matches(command_lease(c))&&same(command_stop(c),stop_)?release_locked():StaleToken;break;}
        case StopOp:{status=lease_matches(command_lease(c))?stop_locked():StaleToken;break;}
        default:break;
        }
        response.w[5]=status;
        const Snapshot s=lifetime_.snapshot();const unsigned char* bytes=reinterpret_cast<const unsigned char*>(&s);
        unsigned char* dst=reinterpret_cast<unsigned char*>(&response.w[6]);
        for(Word i=0;i<sizeof(Snapshot);++i)dst[i]=bytes[i];
        response.w[30]=status>=OwnerMismatch?status:0;
        return status;
    }
};
} // namespace bf2oe_ai_product
