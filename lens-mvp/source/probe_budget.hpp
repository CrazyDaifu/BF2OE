#pragma once
#include <array>
#include <cstdint>

namespace bf2oe_probe_budget {
using Key=std::array<std::uint32_t,15>;
enum class Decision { Probe, FrameBudget, RetryCooldown, FairYield, DiscoveryReserve, GlobalCooldown };
enum class Failure { None, Unknown, SeedEmpty, Permanent, LayerPose, SortPose };
inline const char* decision_name(Decision d){switch(d){case Decision::Probe:return "probe";case Decision::FrameBudget:return "frame_budget";case Decision::RetryCooldown:return "key_cooldown";case Decision::FairYield:return "fair_yield";case Decision::DiscoveryReserve:return "unknown_discovery_reserve";case Decision::GlobalCooldown:return "global_backoff";}return "unknown";}
inline const char* failure_name(Failure f){switch(f){case Failure::None:return "none";case Failure::Unknown:return "api_or_unclassified";case Failure::SeedEmpty:return "seed_empty";case Failure::Permanent:return "proof_rejected";case Failure::LayerPose:return "layer_pose_rejected";case Failure::SortPose:return "verified_sort_pose_rejected";}return "unknown";}
// Scheduling only. No key or credit authorizes reuse of an image or rendering.
using DrawKey=std::array<std::uint32_t,37>;
// Adjacent equal-topology layers can have different shaders and textures.
// Remember only the first pose miss in this ADS. It can ask for another
// current proof, never supply a mask, camera ticket or material identity.
struct LayerPreference {
    // Last two opportunities must use existing bounded history recovery credits.
    static constexpr std::array<std::uint32_t,6> offsets{16,48,112,224,448,896};
    DrawKey first{};
    std::uint32_t began=0,attempts=0;
    void missed(const DrawKey& key,std::uint32_t now){
        if(!first[0]){first=key;began=now;}
    }
    bool due(const DrawKey& key,const DrawKey& locked,std::uint32_t now) const {
        const auto age=std::uint32_t(now-began);
        if(!first[0]||attempts>=offsets.size()||age<offsets[attempts]||first!=key)return false;
        for(unsigned i=0;i<key.size();++i){
            if(i==6||i==7||i==9||i==12||i==35)continue;
            if(key[i]!=locked[i])return false;
        }
        return key[11]&&key[13]&&std::uint64_t(key[9])+key[11]==locked[9]&&
            std::uint64_t(key[12])+3ull*key[13]<=locked[12];
    }
};

// Cold ADS may have a stable, unambiguous draw before its center becomes
// visible. Only the current GPU certificate can display pixels. No promotion.
struct ColdDraw {
    DrawKey key{};
    unsigned level=0,empty=0;
    bool competing=false;
    void observe(const DrawKey& current,unsigned currentLevel){
        if(!level){key=current;level=currentLevel;}
        else if(key!=current||level!=currentLevel)competing=true;
    }
    void miss(bool isolated){
        if(!isolated)empty=0;
        else if(empty<3)++empty;
    }
    bool ready()const{return !competing&&level&&empty==3;}
};

struct Budget {
    ColdDraw cold;
    LayerPreference layers;
    static constexpr std::uint32_t EntryMs=300,EntryLimit=8,SeedRetries=2,SeedSpacingMs=16,
        BackoffMs=250,VariantLimit=4,RecoveryWindowMs=1000,RecoverySpacingMs=32,RecoveryLimit=4;
    struct Memo {
        Key key{};std::uint32_t began=0,seenFrame=0,seedRetries=0;
        std::uint32_t poseBegan=0,poseRetries=0;
        bool knownPose=false;
        Failure failure=Failure::None;bool used=false,attempted=false,variantUsed=false,sortRetryUsed=false;
    };
    struct Diagnostic {
        Decision decision=Decision::RetryCooldown;Failure failure=Failure::None;
        std::uint32_t ageMs=0,entryRemaining=EntryLimit,seedRemaining=SeedRetries,
            variantRemaining=VariantLimit,keyHash=0,recoveryRemaining=RecoveryLimit;
        bool seedRecovery=false,poseRetry=false;
    } last;
    std::array<Memo,32> recent{};
    std::array<Key,VariantLimit> variantKeys{};
    std::array<std::uint32_t,4> owner{};
    std::uint32_t frame=0,entryBegan=0,entryAttempts=0,variantAttempts=0,lastGlobal=0;
    unsigned cursor=0,recoveryAttempts=0;
    bool frameUsed=false,started=false,haveOwner=false,haveGlobal=false;
    void clear(){*this=Budget{};}
    void start_ads(std::uint32_t now){clear();started=true;entryBegan=now;}
    void restart_view(std::uint32_t now){
        const bool spent=frameUsed;
        const auto serial=frame;
        start_ads(now);
        frameUsed=spent;frame=serial;
    }
    void next_frame(){frameUsed=false;++frame;}
    static std::uint32_t hash(const Key& key){std::uint32_t h=2166136261u;for(auto v:key){h^=v;h*=16777619u;}return h;}
    bool entry(std::uint32_t now) const {return std::uint32_t(now-entryBegan)<EntryMs&&entryAttempts<EntryLimit;}
    bool gpuGap(Decision decision,std::uint32_t now,bool confirmed=false)const{
        // Preserve every scheduled CPU probe. Fill only the former dead
        // interval, once per Present, without restarting the retry clock.
        return !frameUsed&&last.failure==Failure::SeedEmpty&&(confirmed||!last.seedRemaining)&&
            (decision==Decision::RetryCooldown||decision==Decision::DiscoveryReserve)&&
            std::uint32_t(now-entryBegan)<RecoveryWindowMs&&last.ageMs<=BackoffMs;
    }
    bool layerWindow(std::uint32_t now,bool recognized) const {
        return entry(now)||(recognized&&recoveryAttempts<RecoveryLimit&&
            std::uint32_t(now-entryBegan)<RecoveryWindowMs);
    }
    bool ordinaryReady(const Memo& m,std::uint32_t now) const {
        if(!m.attempted||m.failure==Failure::None)return true;
        if(std::uint32_t(now-m.began)>=BackoffMs)return true;
        return entry(now)&&m.failure==Failure::SeedEmpty&&m.seedRetries<SeedRetries&&
            std::uint32_t(now-m.began)>=SeedSpacingMs;
    }
    bool present(const Memo& m) const {return m.used&&std::uint32_t(frame-m.seenFrame)<=2u;}
    Decision result(Decision d,const Memo& m,std::uint32_t now){
        last.decision=d;last.failure=m.failure;last.ageMs=m.attempted?std::uint32_t(now-m.began):0;
        last.entryRemaining=entry(now)?EntryLimit-entryAttempts:0;
        last.seedRemaining=m.seedRetries<SeedRetries?SeedRetries-m.seedRetries:0;
        last.variantRemaining=VariantLimit-variantAttempts;last.keyHash=hash(m.key);
        last.recoveryRemaining=RecoveryLimit-recoveryAttempts;last.seedRecovery=last.poseRetry=false;return d;
    }
    // strictRangeVariant and layerRetry are supplied only after draw-domain checks.
    Decision begin(const Key& key,std::uint32_t now,bool strictRangeVariant=false,bool currentRecognized=false,
                   bool verifiedThermalSort=false,bool verifiedColorTarget=false,
                   bool ordinaryLens=false,bool layerRetry=false,bool hudRecheck=false,
                   bool sceneLod=false,bool earlyLod=false){
        if(!started)start_ads(now);
        std::array<std::uint32_t,4> current{{key[4],key[5],key[6],key[7]}};
        if(haveOwner&&current!=owner)restart_view(now);
        // Delayed zoom LODs may first appear well after the ADS input.
        // Start the bounded burst once, never on each new draw or failure.
        if(!haveOwner&&ordinaryLens)entryBegan=now;
        owner=current;haveOwner=true;
        unsigned index=32;
        for(unsigned i=0;i<32;++i)if(recent[i].used&&recent[i].key==key){index=i;break;}
        if(index==32){
            for(unsigned i=0;i<32;++i)if(!recent[i].used){index=i;break;}
            if(index==32){
                // Prefer expired competitors. A reserved discovery frame may replace
                // one live memo if all 32 slots are occupied; global credits still apply.
                for(unsigned n=0;n<32;++n){unsigned i=(cursor+n)%32;if(!present(recent[i])){index=i;break;}}
            }
            if(index==32&&(frame%4u)==3u&&!frameUsed)index=cursor;
            if(index==32){Memo absent;absent.key=key;return result(frameUsed?Decision::FrameBudget:Decision::FairYield,absent,now);}
            recent[index]=Memo{};recent[index].used=true;recent[index].key=key;
        }
        Memo& m=recent[index];
        const bool returning=ordinaryLens&&currentRecognized&&m.attempted&&!present(m);
        m.seenFrame=frame;
        m.knownPose=ordinaryLens&&currentRecognized;
        if(frameUsed)return result(Decision::FrameBudget,m,now);
        // Before a lock exists, both layers may touch the screen edge during
        // pose recovery. Prefer a recently seen, previously proven layer.
        // Never relax the actual visibility/rim test or retry hard rejections.
        bool poseRetry=false;
        if(ordinaryLens&&!layerRetry&&entry(now)&&m.failure==Failure::LayerPose){
            // Absolute deadlines keep frame rounding from pushing the last
            // recovery opportunity past the original cooldown.
            constexpr std::array<std::uint32_t,5> offsets{16,48,96,160,BackoffMs};
            if(!m.knownPose)for(const auto& other:recent)
                if(present(other)&&other.knownPose&&other.failure==Failure::LayerPose&&
                   other.poseRetries<offsets.size())return result(Decision::FairYield,m,now);
            const unsigned limit=m.knownPose?unsigned(offsets.size()):2u;
            if(!m.poseRetries)m.poseBegan=m.began;
            poseRetry=m.poseRetries<limit&&std::uint32_t(now-m.poseBegan)>=offsets[m.poseRetries]&&
                std::uint32_t(now-m.began)>=SeedSpacingMs;
        }
        bool variantSeen=false;for(unsigned i=0;i<variantAttempts;++i)if(variantKeys[i]==key)variantSeen=true;
        const bool variant=strictRangeVariant&&!variantSeen&&!m.variantUsed&&variantAttempts<VariantLimit&&
            (m.failure==Failure::None||m.failure==Failure::SeedEmpty);
        // Scheduling permission only: the caller must prove this current marker
        // binding or a previously successful exact draw. Never grant old pixels.
        // A moving lens can miss the center beyond the original 300ms entry.
        // Share four extra opportunities across the whole ADS/owner, not per key.
        const bool recoverSeed=!entry(now)&&currentRecognized&&m.attempted&&m.failure==Failure::SeedEmpty&&
            std::uint32_t(now-entryBegan)<RecoveryWindowMs&&recoveryAttempts<RecoveryLimit&&
            std::uint32_t(now-m.began)>=RecoverySpacingMs&&std::uint32_t(now-m.began)<BackoffMs;
        // A rejected current outline of an already proved thermal lens can
        // change with the weapon pose. Revalidate once on a later frame.
        const bool sortRetry=verifiedThermalSort&&m.failure==Failure::SortPose&&!m.sortRetryUsed&&
            std::uint32_t(now-m.began)<BackoffMs;
        // The live scene receipt and an otherwise identical pinned draw have
        // already identified this lens. Give its fresh proof the frame slot.
        const bool targetRetry=((verifiedColorTarget||sceneLod)&&ordinaryReady(m,now))||
            (sceneLod&&earlyLod&&m.failure==Failure::SeedEmpty);
        if(layerRetry&&(!ordinaryLens||!layerWindow(now,currentRecognized)||!m.attempted||
            (m.failure!=Failure::SeedEmpty&&m.failure!=Failure::LayerPose)))
            return result(Decision::RetryCooldown,m,now);
        const bool recover=recoverSeed||(layerRetry&&!entry(now));
        const bool priority=variant||sortRetry||targetRetry||layerRetry||poseRetry||
            (hudRecheck&&m.attempted&&m.failure==Failure::None);
        if(!priority&&!recover&&!ordinaryReady(m,now))return result(Decision::RetryCooldown,m,now);
        if(!entry(now)&&!priority&&!recover&&haveGlobal&&std::uint32_t(now-lastGlobal)<BackoffMs)
            return result(Decision::GlobalCooldown,m,now);
        // One in four frames reserves the slot for a newly observed key. With no
        // unknown draw this intentionally spends no proof; known work resumes next frame.
        const bool discovery=(frame%4u)==3u;
        // A memo can be created after another draw spent the frame's probe.
        // Such a draw is still undiscovered until it actually runs a proof.
        // An exact previously successful sight reappeared after a gap.
        // Do not reserve its first ready draw for an unknown candidate.
        if(discovery&&m.attempted&&!priority&&!returning)return result(Decision::DiscoveryReserve,m,now);
        if(!priority&&!returning&&!(discovery&&!m.attempted)){
            unsigned chosen=32;
            for(unsigned n=0;n<32;++n){unsigned i=(cursor+n)%32;
                if(present(recent[i])&&(ordinaryReady(recent[i],now)||(i==index&&recover))){chosen=i;break;}}
            if(chosen!=index)return result(Decision::FairYield,m,now);
        }
        const bool seedRetry=m.attempted&&m.failure==Failure::SeedEmpty&&std::uint32_t(now-m.began)<BackoffMs;
        if(poseRetry)++m.poseRetries;
        if(layerRetry)++layers.attempts;
        if(variant){m.variantUsed=true;variantKeys[variantAttempts++]=key;}
        else if(sortRetry)m.sortRetryUsed=true;
        else if(seedRetry)++m.seedRetries;
        if(std::uint32_t(now-entryBegan)<EntryMs)++entryAttempts;
        m.attempted=true;m.began=now;m.failure=Failure::Unknown;
        frameUsed=true;haveGlobal=true;lastGlobal=now;cursor=(index+1)%32;
        if(recover)++recoveryAttempts;
        const auto decision=result(Decision::Probe,m,now);last.seedRecovery=recoverSeed;last.poseRetry=poseRetry;return decision;
    }
    void rejected(const Key& key,Failure why){for(auto& m:recent)if(m.used&&m.key==key){m.failure=why;if(last.keyHash==hash(key))last.failure=why;return;}}
    // Success clears only this negative classification, never ADS/variant credits.
    void accepted(const Key& key){for(auto& m:recent)if(m.used&&m.key==key){m.failure=Failure::None;m.sortRetryUsed=false;return;}}
};
}
