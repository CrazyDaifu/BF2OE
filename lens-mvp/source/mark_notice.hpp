#pragma once
#include <windows.h>
#include <mutex>
#include <cstdint>

namespace bf2oe_notice {
enum class Phase { Hidden, Waiting, Saved, Failed, Busy, RequireForce };
struct View {Phase phase=Phase::Hidden;unsigned key=0;std::uint32_t ticket=0;};
struct State {std::mutex mutex;std::uint32_t serial=0,started=0,completed=0;unsigned key=0;bool done=false,okay=false,busy=false,forceRequired=false;};
inline State& state(){static State value;return value;}
inline std::uint32_t begin(unsigned key,std::uint32_t now=GetTickCount()){
    auto& s=state();std::lock_guard<std::mutex> lock(s.mutex);
    if(++s.serial==0)++s.serial;
    s.key=key;s.started=now;s.completed=0;s.done=s.okay=s.busy=s.forceRequired=false;return s.serial;
}
inline void finish(std::uint32_t ticket,bool success,std::uint32_t now=GetTickCount()){
    auto& s=state();std::lock_guard<std::mutex> lock(s.mutex);
    if(!ticket||ticket!=s.serial||s.done||s.busy||s.forceRequired)return;
    s.done=true;s.okay=success;s.completed=now;
}
inline void busy(unsigned key,std::uint32_t now=GetTickCount()){
    auto& s=state();std::lock_guard<std::mutex> lock(s.mutex);
    if(s.serial&&!s.done&&!s.busy)return; // Retain the actual in-progress job.
    if(++s.serial==0)++s.serial;s.key=key;s.started=now;s.completed=now;s.done=false;s.okay=false;s.busy=true;s.forceRequired=false;
}
inline void require_force(unsigned key,std::uint32_t now=GetTickCount()){
    auto& s=state();std::lock_guard<std::mutex> lock(s.mutex);
    if(++s.serial==0)++s.serial;s.key=key;s.started=now;s.completed=now;s.done=s.okay=s.busy=false;s.forceRequired=true;
}
inline View snapshot(std::uint32_t now=GetTickCount()){
    auto& s=state();std::lock_guard<std::mutex> lock(s.mutex);
    if(!s.serial)return {};
    const std::uint32_t age=now-s.started;
    if(s.forceRequired)return age<3000u?View{Phase::RequireForce,s.key,s.serial}:View{};
    if(s.busy)return age<2500u?View{Phase::Busy,s.key,s.serial}:View{};
    if(!s.done)return {Phase::Waiting,s.key,s.serial};
    if(!s.okay)return std::uint32_t(now-s.completed)<4000u?View{Phase::Failed,s.key,s.serial}:View{};
    if(age<1000u)return {Phase::Waiting,s.key,s.serial};
    // A fast save still shows orange for one second, then three seconds green.
    const std::uint32_t completedAge=s.completed-s.started;
    const std::uint32_t greenAge=completedAge<1000u?age-1000u:std::uint32_t(now-s.completed);
    return greenAge<3000u?View{Phase::Saved,s.key,s.serial}:View{};
}
struct ModeView {bool visible=false;unsigned key=0,mode=0;bool disabled=false;std::uint32_t ticket=0;};
struct ModeState {std::mutex mutex;std::uint32_t serial=0,started=0;unsigned key=0,mode=0;bool disabled=false;};
inline ModeState& mode_state(){static ModeState value;return value;}
inline void mode_changed(unsigned key,unsigned actualMode,bool disabled=false,std::uint32_t now=GetTickCount()){
    if((key!=8&&key!=9)||actualMode>2)return;
    auto& s=mode_state();std::lock_guard<std::mutex> lock(s.mutex);
    if(++s.serial==0)++s.serial;s.started=now;s.key=key;s.mode=actualMode;s.disabled=disabled;
}
inline ModeView mode_snapshot(std::uint32_t now=GetTickCount()){
    auto& s=mode_state();std::lock_guard<std::mutex> lock(s.mutex);
    return s.serial&&std::uint32_t(now-s.started)<3000u?ModeView{true,s.key,s.mode,s.disabled,s.serial}:ModeView{};
}
}
