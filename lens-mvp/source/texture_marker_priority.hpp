#pragma once
#include "texture_lens_marker.hpp"
#include <array>
#include <cstring>
namespace bf2oe_texture_marker {
// Owned name/owner values only. These never restore a draw, mask or FOV ticket.
struct Priority {
 struct Hint {Result marker{};bool used=false,offered=false;};
 std::array<uint32_t,4> owner{};Hint hints[4]{};unsigned next=0,offers=0;
 uint64_t reserveFrame=~uint64_t(0),readFrame=~uint64_t(0);unsigned ordinal=0,start=0,lastCount=0,reads=0;bool hipPrepared=false;
 void clear(){owner={};for(auto& h:hints)h={};next=offers=0;reserveFrame=~uint64_t(0);hipPrepared=false;}
 bool current_owner(const std::array<uint32_t,4>& value){if(!value[0]||!value[1]||!value[2]){clear();return false;}if(owner!=value){clear();owner=value;}return true;}
 static bool same_name(const Result&a,const Result&b){return same_asset_name(a,b); }
 int find(const Result& marker)const{for(unsigned i=0;i<4;++i)if(hints[i].used&&same_name(hints[i].marker,marker))return int(i);return -1;}
 void remember(const Result& marker,bool hip){if(marker.status!=Status::Marked)return;int slot=find(marker);if(slot<0){slot=int(next);next=(next+1)%4;hints[slot]={};}hints[slot].used=true;hints[slot].marker=marker;hipPrepared=hipPrepared||hip;}
 void begin_ads(uint64_t frame){offers=0;reserveFrame=hipPrepared?frame:~uint64_t(0);for(auto& h:hints)h.offered=false;}
 void late(const Result& marker,uint64_t frame){remember(marker,false);const int slot=find(marker);if(slot>=0&&!hints[slot].offered&&offers<4){++offers;hints[slot].offered=true;reserveFrame=frame+1;}}
 bool defer(bool marked,uint64_t frame){if(marked){reserveFrame=~uint64_t(0);return false;}return reserveFrame==frame;}
 void finish(uint64_t frame){if(reserveFrame==frame)reserveFrame=~uint64_t(0);}
 // Bounded ADS name reads; rotating start prevents a stable early unmarked set
 // from consuming all four attempts forever. No native/D3D calls for skips.
 bool allow_read(uint64_t frame){if(readFrame!=frame){if(readFrame!=~uint64_t(0)){lastCount=ordinal;start=lastCount?(start+1)%lastCount:0;}readFrame=frame;ordinal=reads=0;}const unsigned at=ordinal++;if(at<start||reads>=4)return false;++reads;return true;}
};
// At most four distinct post-timeout names per ADS. Only an initial GPU
// certificate's isolated seed-empty result may grant one delayed retry/name.
// These tickets carry no mask, draw, FOV, or binding permission.
struct Recovery {
 static constexpr uint32_t RetryDelayMs=250; // Same floor as probe Budget::BackoffMs.
 struct Attempt {uint64_t generation=0;unsigned index=4,ordinal=0;explicit operator bool()const{return index<4&&ordinal!=0;}};
 std::array<uint32_t,4> owner{};Result names[4]{};unsigned used=0;
 uint64_t generation=1;unsigned attempts[4]{};uint32_t retryBegan[4]{};bool retryPending[4]{};
 void clear(){owner={};used=0;++generation;for(unsigned i=0;i<4;++i){attempts[i]=0;retryBegan[i]=0;retryPending[i]=false;}}
 void current_owner(const std::array<uint32_t,4>& value){if(owner!=value){clear();owner=value;}}
 int find(const Result& value)const{for(unsigned i=0;i<used;++i)if(Priority::same_name(names[i],value))return int(i);return -1;}
 bool available(const Result& value,uint32_t now=0)const{
  if(value.status!=Status::Marked||!matches(value.name,value.length))return false;
  const int index=find(value);if(index<0)return used<4;
  return attempts[index]==1&&retryPending[index]&&uint32_t(now-retryBegan[index])>=RetryDelayMs;
 }
 const char* reason(const Result& value,uint32_t now)const{
  if(value.status!=Status::Marked||!matches(value.name,value.length))return "recovery_current_marker_unavailable";
  const int index=find(value);if(index<0)return used<4?"recovery_new_name_available":"recovery_four_name_limit";
  if(attempts[index]==1&&retryPending[index])return available(value,now)?"initial_seed_empty_retry_ready":"initial_seed_empty_retry_wait";
  return "recovery_name_already_used";
 }
 bool consume(const Result& value,uint32_t now=0,Attempt* issued=nullptr){
  if(issued)*issued={};
  if(!available(value,now))return false;
  int index=find(value);if(index<0){index=int(used++);names[index]=value;attempts[index]=0;retryBegan[index]=0;}
  retryPending[index]=false;++attempts[index];
  if(issued)*issued={generation,unsigned(index),attempts[index]};
  return true;
 }
 bool consume_initial(const Result& value,uint32_t now=0){return find(value)<0&&consume(value,now);}
 bool defer_seed_empty(const Attempt& ticket,const Result& current,uint32_t now){
  if(ticket.generation!=generation||ticket.index>=used||ticket.ordinal!=1||attempts[ticket.index]!=1||
     retryPending[ticket.index]||current.status!=Status::Marked||!Priority::same_name(names[ticket.index],current))return false;
  const auto& original=names[ticket.index];
  if(original.nativeTextureId!=current.nativeTextureId||original.bindingTextureId!=current.bindingTextureId||
     original.bindingShaderId!=current.bindingShaderId||original.bindingSampler!=current.bindingSampler)return false;
  retryPending[ticket.index]=true;retryBegan[ticket.index]=now;return true;
 }
};

}
