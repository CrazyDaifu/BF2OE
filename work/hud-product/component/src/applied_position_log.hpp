#pragma once
// Bounded reporting into the existing HUD product log. No admission or state write.
#include <charconv>
#include <chrono>
#include <cstdio>
#include <share.h>
#include "layout_interval_receipt.hpp"
#include "capture_declaration.hpp"
#include "apply/apply_manager.hpp"
namespace hudreport {
struct Context {bool snapshot=true,compact=false;uint32_t snapshotReceipt=0,group=0,groupRoot=0;hudcapture::Declaration declaration{};uint32_t captureScene=0;uint32_t pid=0,serial=0,kind=0,mapScope=0,width=0,height=0,drawOrdinal=0,generation=0,quad=0,count=0,fieldMask=0;uint64_t creation=0;hudp0::Matrix nativeRows{};const hudlayout::Receipt* layout=nullptr;};
inline uint32_t bits(float value)noexcept{uint32_t word=0;std::memcpy(&word,&value,4);return word;}
// The maximum suffix is 10 decimal digits, four space-prefixed hex words and LF.
inline bool writeInspectedConstants(FILE* file,const Context& c,const hudapply::PositionProbe& p)noexcept {
 if(!c.snapshot||!p.inspectedConstantsCaptured||p.inspectedConstants.empty())return true;
 char line[192];
 const int prefix=std::snprintf(line,sizeof(line),"hud_inspected_constant/v1 session=%u_%llu receipt=%u register=",c.pid,c.creation,c.serial);
 if(prefix<0||size_t(prefix)+10+4*9+1>sizeof(line))return false;
 for(unsigned i=0;i<p.inspectedConstants.size();++i){
  char* end=std::to_chars(line+prefix,line+prefix+10,i).ptr;
  for(float value:p.inspectedConstants[i]){
   const unsigned word=bits(value);
   *end++=' ';
   for(int shift=28;shift>=0;shift-=4)*end++="0123456789abcdef"[(word>>shift)&15];
  }
  *end++='\n';
  const size_t length=end-line;
  if(std::fwrite(line,1,length,file)!=length)return false;
 }
 return true;
}
using Clock=std::chrono::steady_clock;
inline bool write(const wchar_t* path,const Context& c,const hudapply::PositionProbe& p,const hudapply::Outcome& o,
                  Clock::time_point probeStart={})noexcept {
 const bool timed=probeStart!=Clock::time_point{};
 const auto begin=timed?Clock::now():Clock::time_point{};
 FILE* file=nullptr;
 try {
  file=_wfsopen(path,L"a",_SH_DENYNO);if(!file)return false;
  const auto opened=timed?Clock::now():Clock::time_point{};
  if(c.group)std::fprintf(file,"hud_group_draw/v1 session=%u_%llu group=%u root=0x%08x receipt=%u snapshotReceipt=%u newSnapshot=%u\n",c.pid,c.creation,c.group,c.groupRoot,c.serial,c.snapshotReceipt,unsigned(c.snapshot));
  SYSTEMTIME t={};GetSystemTime(&t);
  std::fprintf(file,"hud_applied_position/v1 utc=%04u-%02u-%02uT%02u:%02u:%02u.%03uZ pid=%u creationTicks=%llu session=%u_%llu receipt=%u kind=%u mapScope=%u viewport=%ux%u originalShader=0x%08x cloneShader=0x%08x originalCaptured=%u booleansCaptured=%u originalHr=0x%08x boundObserved=%u shaderMatched=%u constantsMatched=%u boundHr=0x%08x slot=%u words=%u constants=%u submitted=%u drawHr=0x%08x restoreHr=0x%08x drawOrdinal=%u generationLow=%u quad=0x%08x count=%u fieldMask=0x%x\n",
   t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,t.wMilliseconds,c.pid,c.creation,c.pid,c.creation,c.serial,c.kind,c.mapScope,c.width,c.height,
   unsigned(p.originalShader),unsigned(p.cloneShader),unsigned(p.originalCaptured),unsigned(p.boolsCaptured),unsigned(p.originalHr),unsigned(p.boundObserved),unsigned(p.shaderMatched),unsigned(p.constantsMatched),unsigned(p.boundHr),p.constantBase,unsigned(p.originalWords.size()),unsigned(p.constants.size()),unsigned(o.submitted),unsigned(o.draw),unsigned(o.restore),c.drawOrdinal,c.generation,c.quad,c.count,c.fieldMask);
  std::fprintf(file,"hud_applied_outcome/v1 session=%u_%llu receipt=%u disposition=%u protection=%u applied=%u reason=%s setupStage=%s diagnosticOnly=1\n",
   c.pid,c.creation,c.serial,unsigned(o.disposition),unsigned(o.protection),unsigned(o.applied),o.reason?o.reason:"unknown",o.setupStage?o.setupStage:"unknown");
  // Bytes copied from the current shader-cache inspection, independently of
  // originalCaptured; constants and binding have not necessarily been read.
  std::fprintf(file,"hud_inspected_shader/v1 session=%u_%llu receipt=%u shader=0x%08x words=%u captured=%u diagnosticOnly=1\n",
   c.pid,c.creation,c.serial,unsigned(p.inspectedShader),unsigned(p.inspectedWords.size()),unsigned(p.inspectedShader!=0));
  for(unsigned at=0;c.snapshot&&at<p.inspectedWords.size();at+=16){
   std::fprintf(file,"hud_inspected_shader_words/v1 session=%u_%llu receipt=%u offset=%u",c.pid,c.creation,c.serial,at);
   for(unsigned i=at;i<p.inspectedWords.size()&&i<at+16;++i)std::fprintf(file," %08x",p.inspectedWords[i]);std::fputc('\n',file);
  }
  unsigned inspectedBoolMask=0;for(unsigned i=0;i<16;++i)if(p.inspectedBooleans[i])inspectedBoolMask|=1u<<i;
  std::fprintf(file,"hud_inspected_state/v1 session=%u_%llu receipt=%u constants=%u constantsCaptured=%u constantsHr=0x%08x booleansCaptured=%u booleansHr=0x%08x boolMask=0x%04x diagnosticOnly=1\n",
   c.pid,c.creation,c.serial,unsigned(p.inspectedConstants.size()),unsigned(p.inspectedConstantsCaptured),unsigned(p.inspectedConstantsHr),
   unsigned(p.inspectedBooleansCaptured),unsigned(p.inspectedBooleansHr),inspectedBoolMask);
  const auto rowsBegin=timed?Clock::now():Clock::time_point{};
  if(!writeInspectedConstants(file,c,p)){std::fclose(file);return false;}
  const auto rowsEnd=timed?Clock::now():Clock::time_point{};
  for(unsigned matrix=0;matrix<3;++matrix){const auto& rows=matrix==0?c.nativeRows:matrix==1?p.selected:p.bound;
   for(unsigned row=0;row<4;++row)std::fprintf(file,"hud_position_rows/v1 session=%u_%llu receipt=%u matrix=%s row=%u %08x %08x %08x %08x\n",c.pid,c.creation,c.serial,matrix==0?"native":matrix==1?"selected":"bound",row,bits(rows[row][0]),bits(rows[row][1]),bits(rows[row][2]),bits(rows[row][3]));}
  for(unsigned at=0;c.snapshot&&at<p.originalWords.size();at+=16){std::fprintf(file,"hud_shader_words/v1 session=%u_%llu receipt=%u offset=%u",c.pid,c.creation,c.serial,at);
   for(unsigned i=at;i<p.originalWords.size()&&i<at+16;++i)std::fprintf(file," %08x",p.originalWords[i]);std::fputc('\n',file);}
  // Only statically referenced registers are needed to replay this bounded VS3 capture.
  if(c.snapshot&&p.originalCaptured){hudp0::Caps limits;limits.slots=32768;hudp0::Program program;if(!c.compact)program=hudp0::inspect(p.originalWords,limits);
   for(unsigned i=0;i<p.constants.size();++i)if(c.compact||program.constants[i]){const auto& v=p.constants[i];std::fprintf(file,"hud_shader_constant/v1 session=%u_%llu receipt=%u register=%u %08x %08x %08x %08x\n",c.pid,c.creation,c.serial,i,bits(v[0]),bits(v[1]),bits(v[2]),bits(v[3]));}}
  unsigned boolMask=0;for(unsigned i=0;i<16;++i)if(p.booleans[i])boolMask|=1u<<i;
  std::fprintf(file,"hud_shader_booleans/v1 session=%u_%llu receipt=%u mask=0x%04x available=%u\n",c.pid,c.creation,c.serial,boolMask,unsigned(p.boolsCaptured));
  std::fprintf(file,"hud_draw_declaration/v1 session=%u_%llu receipt=%u scene=%u valid=%u vb=0x%08x offset=%u stride=%u count=%u\n",c.pid,c.creation,c.serial,c.captureScene,unsigned(c.declaration.valid),c.declaration.vb,c.declaration.offset,c.declaration.stride,c.declaration.count);
  for(unsigned i=0;i<c.declaration.count;++i){const auto& e=c.declaration.elements[i];std::fprintf(file,"hud_draw_element/v1 session=%u_%llu receipt=%u element=%u stream=%u offset=%u type=%u method=%u usage=%u index=%u\n",c.pid,c.creation,c.serial,i,e.stream,e.offset,e.type,e.method,e.usage,e.index);}
  if(c.layout){const auto& r=*c.layout;
   std::fprintf(file,"hud_layout_intervals/v1 session=%u_%llu receipt=%u generation=%llu quad=0x%08x covered=%u intervals=%u complete=%u uploadMatched=%u verticesComplete=%u ancestry=paired-transform-and-split\n",c.pid,c.creation,c.serial,r.generation,r.quad,r.covered,r.size,unsigned(r.complete),unsigned(r.uploaded),unsigned(r.verticesComplete));
   for(unsigned j=0;j<r.splitSize;++j){const auto& s=r.splits[j];if(c.compact&&s.node!=c.groupRoot)continue;
    std::fprintf(file,"hud_layout_split/v1 session=%u_%llu receipt=%u index=%u node=0x%08x frame=0x%08x child=0x%08x sibling=0x%08x serial=%llu readable=%u parentRectBits=%08x,%08x,%08x,%08x,%08x nameWords=",c.pid,c.creation,c.serial,j,s.node,s.frame,s.child,s.sibling,s.serial,unsigned(s.readable),s.parent[0],s.parent[1],s.parent[2],s.parent[3],s.parent[4]);
    for(unsigned w=0;w<12;++w)std::fprintf(file,"%08x%s",s.name[w],w==11?"\n":",");
   }
   for(unsigned k=0;k<r.size;++k){const auto& a=r.intervals[k];
    std::fprintf(file,"hud_layout_interval/v1 session=%u_%llu receipt=%u interval=%u first=%u count=%u depth=%u readable=%u\n",c.pid,c.creation,c.serial,k,a.first,a.count,a.depth,unsigned(a.readable));
    if(!c.compact){std::fprintf(file,"hud_layout_parents/v1 session=%u_%llu receipt=%u interval=%u count=%u",c.pid,c.creation,c.serial,k,a.splitCount);
    for(unsigned i=0;i<a.splitCount;++i)std::fprintf(file," %u",a.splitIndex[i]);std::fputc('\n',file);
    for(unsigned i=0;i<a.depth&&i<32;++i){const auto& s=a.scopes[i];
     std::fprintf(file,"hud_layout_scope/v1 session=%u_%llu receipt=%u interval=%u level=%u node=0x%08x vptr=0x%08x serial=%llu readable=%u localRectBits=%08x,%08x,%08x,%08x\n",c.pid,c.creation,c.serial,k,i,s.node,s.vptr,s.serial,unsigned(s.readable),s.rect[0],s.rect[1],s.rect[2],s.rect[3]);}
    }
    if(c.compact){bool member=false;for(unsigned i=0;i<a.splitCount;++i)if(r.splits[a.splitIndex[i]].node==c.groupRoot)member=true;std::fprintf(file,"hud_group_interval/v1 session=%u_%llu receipt=%u group=%u interval=%u member=%u\n",c.pid,c.creation,c.serial,c.group,k,unsigned(member));}
    for(unsigned i=0;i<a.count;++i){std::fprintf(file,"hud_layout_vertex/v1 session=%u_%llu receipt=%u interval=%u vertex=%u",c.pid,c.creation,c.serial,k,a.first+i);
     for(unsigned j=0;j<11;++j)std::fprintf(file," %08x",a.words[i][j]);
     uint32_t color[4]{};const bool available=r.uploaded&&c.declaration.color(a.words[i],color);
     std::fprintf(file," colorAvailable=%u colorBits=%08x,%08x,%08x,%08x\n",unsigned(available),color[0],color[1],color[2],color[3]);}
   }
  }
  // Only the bounded, individual receipts are timed. Excludes this line and fclose.
  if(timed){
   const auto written=Clock::now();
   if(std::fflush(file)!=0){std::fclose(file);return false;}
   const auto flushed=Clock::now();
   auto ns=[](Clock::duration elapsed){return std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count();};
   std::fprintf(file,"hud_applied_timing/v1 session=%u_%llu receipt=%u scene=%u mapScope=%u applyContextNs=%lld openNs=%lld writeNs=%lld inspectedRowsNs=%lld flushNs=%lld\n",
    c.pid,c.creation,c.serial,c.captureScene,c.mapScope,ns(begin-probeStart),ns(opened-begin),ns(written-opened),ns(rowsEnd-rowsBegin),ns(flushed-written));
  }
  const bool okay=std::ferror(file)==0;const int closed=std::fclose(file);file=nullptr;return okay&&closed==0;
 }catch(...){if(file)std::fclose(file);return false;}
}
} // namespace hudreport

