#pragma once
#include "motion_schedule_protocol.hpp"
#include "ads_sight_protocol.hpp"
#include <cmath>
#include <cstring>
#include <sstream>

namespace bf2oe_motion_schedule {
// All formatting, trigonometry and comparisons run on the existing writer thread.
inline void switch_json(std::ostream& out,const Snapshot& n){
    const auto& e=n.lastSwitch;
    const auto& h=n.hierarchy;
    if(!e.serial||!h.serial||e.actor!=h.actor||e.weapon!=h.weapon||e.context!=h.context||
       h.tick-e.tick>250){out<<"null";return;}
    const char* name="Unknown";
    switch(e.decision){
    case SwitchDecision::Native:name="Native";break;
    case SwitchDecision::WaitFire:name="WaitFire";break;
    case SwitchDecision::KeepReload:name="KeepReload";break;
    case SwitchDecision::KeepModern:name="KeepModern";break;
    case SwitchDecision::CarryBolt:name="CarryBolt";break;
    }
    out<<R"({"serial":)"<<e.serial<<R"(,"tick":)"<<e.tick<<R"(,"message":)"<<e.message
       <<R"(,"priority":)"<<e.priority<<R"(,"decision":")"<<name<<R"(","trigger":)"<<e.trigger
       <<R"(,"bundle":)"<<e.bundle<<R"(,"instance":)"<<e.instance<<'}';
}
inline const char* sight_status(int status){
    switch(status){
    case bf2oe_ads_sight::NotChecked:return "NotChecked";
    case bf2oe_ads_sight::Fullscreen:return "Fullscreen";
    case bf2oe_ads_sight::Unbound:return "Unbound";
    case bf2oe_ads_sight::WrongThread:return "WrongThread";
    case bf2oe_ads_sight::InvalidOwner:return "InvalidOwner";
    case bf2oe_ads_sight::Busy:return "Busy";
    case bf2oe_ads_sight::NoDraw:return "NoDraw";
    case bf2oe_ads_sight::ChangedView:return "ChangedView";
    case bf2oe_ads_sight::StaleDraw:return "StaleDraw";
    case bf2oe_ads_sight::NoRevision:return "NoRevision";
    case bf2oe_ads_sight::ProjectionChanged:return "ProjectionChanged";
    case bf2oe_ads_sight::Unresolved:return "Unresolved";
    case bf2oe_ads_sight::Ordinary:return "Ordinary";
    case bf2oe_ads_sight::LostProof:return "LostProof";
    case bf2oe_ads_sight::PresentationBlocked:return "PresentationBlocked";
    case bf2oe_ads_sight::MissingIdle:return "MissingIdle";
    case bf2oe_ads_sight::InvalidPose:return "InvalidPose";
    case bf2oe_ads_sight::PublishFailed:return "PublishFailed";
    case bf2oe_ads_sight::Published:return "Published";
    case bf2oe_ads_sight::ProbePending:return "ProbePending";
    case bf2oe_ads_sight::GeometryUnavailable:return "GeometryUnavailable";
    default:return "Unknown";
    }
}
inline void action_name(std::ostream& out,const char* name){
    if(!name[0]){out<<"null";return;}
    out<<'"';
    for(;*name;++name){
        const unsigned char c=static_cast<unsigned char>(*name);
        if(c=='"'||c=='\\')out<<'\\';
        if(c>=32&&c<127)out<<*name;
        else out<<"\\u00"<<"0123456789abcdef"[c>>4]<<"0123456789abcdef"[c&15];
    }
    out<<'"';
}
inline void action_value(std::ostream& out,float value){
    if(std::isfinite(value))out<<value;
    else out<<"null";
}
inline void movement_json(std::ostream& out,const Snapshot& n){
    const auto& m=n.movement;
    if(!m.update || !m.pass || m.pass!=n.action.pass || !n.hierarchy.serial){
        out<<"null";return;
    }
    out<<R"({"updateSerial":)"<<m.update<<R"(,"pass":)"<<m.pass
       <<R"(,"worldTick":)"<<m.worldTick<<R"(,"transitionMode":)"<<m.mode<<R"(,"dt":)";
    action_value(out,m.dt);
    out<<R"(,"speed":)";action_value(out,m.speed);
    out<<R"(,"sprintStep":)";
    const auto& s=m.step;
    if(!s.serial)out<<"null";
    else{
        out<<R"({"serial":)"<<s.serial<<R"(,"worldTick":)"<<s.worldTick
           <<R"(,"qpc":)"<<((uint64_t(s.qpcHigh)<<32)|s.qpcLow)<<R"(,"flags":)"<<s.flags;
        auto bit=[&](const char* key,uint32_t v){
            out<<",\""<<key<<"\":";
            if(v>1)out<<"null";else out<<(v?"true":"false");
        };
        bit("requested",s.requested);bit("previousRequest",s.previousRequest);
        bit("pending",s.pending);bit("pendingAfter",s.pendingAfter);
        bit("activeBefore",s.activeBefore);bit("activeAfter",s.activeAfter);
        bit("blocked",s.blocked);
        out<<R"(,"result":)"<<s.result<<R"(,"dt":)";action_value(out,s.dt);
        out<<R"(,"appliedDt":)";action_value(out,s.appliedDt);
        out<<R"(,"factor":)";action_value(out,s.factor);
        out<<R"(,"staminaBefore":)";action_value(out,s.staminaBefore);
        out<<R"(,"staminaAfter":)";action_value(out,s.staminaAfter);out<<'}';
    }
    out<<R"(,"playCount":)"<<m.playCount<<R"(,"plays":[)";
    for(unsigned i=0;i<m.playCount&&i<MaxPlays;++i){
        if(i)out<<',';
        const auto& p=m.plays[i];
        out<<R"({"token":)"<<p.token<<R"(,"trigger":)"<<p.trigger<<R"(,"bundle":)"<<p.bundle
           <<R"(,"priority":)"<<p.priority<<R"(,"instance":)"<<p.instance<<R"(,"start":)";
        action_value(out,p.start);out<<R"(,"speed":)";action_value(out,p.speed);out<<'}';
    }
    out<<R"(],"weightCount":)"<<m.weightCount<<R"(,"weights":[)";
    for(unsigned i=0;i<m.weightCount&&i<MaxWeights;++i){
        if(i)out<<',';
        const auto& w=m.weights[i];
        out<<R"({"apply":)"<<w.apply<<R"(,"path":")"<<(w.eventPath?"event":"pose")
           <<R"(","instance":)"<<w.instance<<R"(,"source":)"<<w.source<<R"(,"bundle":)"<<w.bundle
           <<R"(,"decision":)"<<w.decision<<R"(,"base":)";action_value(out,w.base);
        auto scalar=[&](const char* key,uint32_t bits){
            float value;std::memcpy(&value,&bits,sizeof(value));
            out<<",\""<<key<<"\":";action_value(out,value);
        };
        scalar("native",w.nativeBits);scalar("selected",w.selectedBits);
        scalar("factor20",w.factor20Bits);scalar("factor24",w.factor24Bits);
        if(w.eventPath)scalar("eventFactor",w.eventBits);
        out<<'}';
    }
    out<<"]}";
}
inline void action_pose(std::ostream& out,const LocalPose& pose){
    out<<'[';
    for(unsigned i=0;i<4;++i){
        if(i)out<<',';
        out<<'[';
        for(unsigned j=0;j<16;++j){
            if(j)out<<',';
            action_value(out,pose.matrix[i][j]);
        }
        out<<']';
    }
    out<<']';
}
inline bool same_action_owner(const Pose& a,const Pose& b){
    return a.actor==b.actor&&a.weapon==b.weapon&&a.context==b.context&&a.skeleton==b.skeleton&&
           a.epoch==b.epoch&&a.thread==b.thread;
}
inline bool complete_layers(const ActionSample& a){
    return a.pass&&a.listValid&&a.layerCount==a.layerTotal&&a.layerCount<=MaxLayers;
}
inline void changed_layers(std::ostream& out,const ActionSample& a,const ActionSample& b){
    if(!complete_layers(a)||!complete_layers(b)){out<<"null";return;}
    out<<'[';
    bool comma=false;
    for(unsigned i=0;i<a.layerCount;++i){
        const auto& layer=a.layers[i];
        bool found=false;
        for(unsigned j=0;j<b.layerCount;++j){
            const auto& other=b.layers[j];
            if(layer.instance==other.instance&&layer.bundle==other.bundle&&layer.trigger==other.trigger){
                found=true;
                break;
            }
        }
        if(!found){
            if(comma)out<<',';
            out<<layer.instance;
            comma=true;
        }
    }
    out<<']';
}
inline const char* acceptance(unsigned i){
    static const char* const names[]={"Accepted","OwnerOrDisabled","Duplicate","PrepareOrState",
        "AmmoTemplate","Timer","Dispatch"};
    return i<sizeof(names)/sizeof(*names)?names[i]:"NotChecked";
}
inline const char* reference_source(unsigned i){
    static const char* const names[]={"None","Mounted","Detached","Repeated","ConfirmedEndpoint"};
    return i<sizeof(names)/sizeof(*names)?names[i]:"Unknown";
}
inline const char* eligibility(unsigned i,bool side){
    static const char* const reload[]={"Ready","OwnerOrDisabled","Selection","Skeleton","ContextOrZoom",
        "ReloadGraph","PoseRead","MissingIdle","WaitingForStableAim"};
    static const char* const lateral[]={"Ready","DedicatedOrOwner","Context","BranchOrIdle","Transition",
        "Timing","HipIdle","RequiredBones","GraphMapping"};
    if(side)return i<sizeof(lateral)/sizeof(*lateral)?lateral[i]:"NotChecked";
    return i<sizeof(reload)/sizeof(*reload)?reload[i]:"NotChecked";
}
inline void parts_json(std::ostream& out,const PartSample& p){
    out<<R"({"lod":)"<<p.lod<<R"(,"count":)"<<p.count<<R"(,"splitMask":)"<<p.borrowed;
    const PartStage* stages[]={&p.before,&p.after,&p.hierarchy};
    const char* names[]={"before","after","hierarchy"};
    for(unsigned i=0;i<3;i++){
        out<<",\""<<names[i]<<"\":[";
        bool comma=false;
        for(unsigned k=1;k<16;k++)if(stages[i]->valid&(1u<<k)){
            if(comma)out<<',';
            comma=true;out<<'['<<k;
            for(float v:stages[i]->relative[k-1]){out<<',';action_value(out,v);}
            out<<']';
        }
        out<<']';
    }
    out<<'}';
}
inline void action_json(std::ostream& out,const ActionSample& a,const ActionSample* prior){
    if(!a.pass){out<<"null";return;}
    out<<"{\"pass\":"<<a.pass<<",\"weaponName\":";
    action_name(out,a.weaponName);
    out<<",\"messages\":"<<a.messages<<",\"previousMessages\":"<<a.previousMessages<<",\"zoomLevel\":";
    if(a.zoomLevel==~0u)out<<"null";else out<<a.zoomLevel;
    out<<",\"ammoState\":";
    if(a.ammoState==~0u)out<<"null";else out<<a.ammoState;
    out<<",\"defaultSide\":"<<(a.defaultSide?"true":"false")
       <<",\"sideMessage\":"<<((a.messages&16)?"true":"false")
       <<",\"adsMessage\":"<<((a.messages&4)?"true":"false")
       <<",\"reloadMessage\":"<<((a.messages&2)?"true":"false")
       <<",\"adsReferenceSource\":\""<<reference_source(a.referenceSource)<<"\""
       <<",\"adsReloadEligibility\":\""<<eligibility(a.reloadEligibility,false)<<"\""
       <<",\"adsReloadAcceptance\":\""<<acceptance(a.reloadAcceptance)<<"\""
       <<",\"sideEligibility\":\""<<eligibility(a.sideEligibility,true)<<"\""
       <<",\"sightBound\":"<<(a.sightBound?"true":"false")
       <<",\"sightEntry\":\""<<sight_status(a.sightEntry)<<"\",\"sightStatus\":\""<<sight_status(a.sightStatus)<<"\""
       <<",\"adsReloadInstance\":"<<a.reloadInstance<<",\"modernInstance\":"<<a.modernInstance
       <<",\"modernAds\":"<<a.modernAds<<",\"modernFast\":"<<a.modernFast<<",\"modernEmpty\":"<<a.modernEmpty
       <<",\"layerTotal\":"<<a.layerTotal
       <<",\"listValid\":"<<(a.listValid?"true":"false")<<",\"layers\":[";
    for(unsigned i=0;i<a.layerCount&&i<MaxLayers;++i){
        const auto& l=a.layers[i];
        if(i)out<<',';
        out<<"{\"instance\":"<<l.instance<<",\"trigger\":"<<l.trigger<<",\"bundle\":"<<l.bundle
           <<",\"singleClip\":"<<l.singleClip<<",\"priority\":"<<l.priority<<",\"class\":"<<l.applicationClass
           <<",\"triggerName\":";
        action_name(out,l.triggerName);
        out<<",\"bundleName\":";
        action_name(out,l.bundleName);
        out<<",\"elapsed\":";action_value(out,l.elapsed);
        out<<",\"duration\":";action_value(out,l.duration);
        out<<",\"progress\":";action_value(out,l.duration>0?l.elapsed/l.duration:NAN);
        out<<",\"rate\":";action_value(out,l.rate);
        out<<",\"base\":";action_value(out,l.base);
        out<<",\"effective\":";action_value(out,l.effective);
        out<<",\"factor20\":";action_value(out,l.factor20);
        out<<",\"factor24\":";action_value(out,l.factor24);
        out<<'}';
    }
    out<<"],\"entered\":";
    if(prior)changed_layers(out,a,*prior);else out<<"null";
    out<<",\"left\":";
    if(prior)changed_layers(out,*prior,a);else out<<"null";
    out<<",\"beforeWriters\":";
    if(a.stages&1)action_pose(out,a.before);else out<<"null";
    out<<",\"afterWriters\":";
    if(a.stages&2)action_pose(out,a.after);else out<<"null";
    out<<'}';
}

// Row-vector wrist * inverse(mesh1). Root/camera motion cancels here.
inline bool relative_wrist(const Snapshot& s,unsigned hand,double relative[12]){
    float wrist[16],mesh[16];
    std::memcpy(wrist,s.matrices[hand],sizeof(wrist));
    std::memcpy(mesh,s.matrices[2],sizeof(mesh));
    for(unsigned i=0;i<4;++i){
        for(unsigned j=0;j<3;++j){
            double value=0;
            for(unsigned k=0;k<3;++k)
                value+=(double(wrist[4*i+k])-(i==3?mesh[12+k]:0))*mesh[4*j+k];
            if(!std::isfinite(value))return false;
            relative[3*i+j]=value;
        }
    }
    return true;
}
inline bool consecutive_pose(const Snapshot& previous,const Snapshot& current){
    const auto& a=previous.hierarchy;
    const auto& b=current.hierarchy;
    return a.serial&&b.serial==a.serial+1&&same_action_owner(a,b)&&previous.mesh==current.mesh&&
           previous.dropped==current.dropped;
}
inline unsigned jump_mask(const Snapshot& previous,const Snapshot& current){
    unsigned mask=0;
    for(unsigned hand=0;hand<2;++hand){
        double p[12],q[12];
        if(!relative_wrist(previous,hand,p)||!relative_wrist(current,hand,q))continue;
        double trace=0,dist2=0;
        for(unsigned i=0;i<9;++i)trace+=p[i]*q[i];
        for(unsigned i=9;i<12;++i)dist2+=(p[i]-q[i])*(p[i]-q[i]);
        // A bookmark for review, never a pose correction.
        if(trace<1+2*0.8660254037844386||dist2>0.05*0.05)mask|=1u<<hand;
    }
    return mask;
}
}
