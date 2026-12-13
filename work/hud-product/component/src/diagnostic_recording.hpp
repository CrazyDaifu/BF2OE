#pragma once
#include "diagnostic_core.hpp"
#include "batch_core.hpp"
#include "batch_shader_capture.hpp"
#include "batch_math_capture.hpp"
#include <type_traits>
namespace hud_log {
static const unsigned ScopeCapacity=256, DrawCapacity=64, OtherDrawCapacity=64;
// Fixed storage; serialized by the existing callback gate, copied only after stop.
// Sequence numbers describe observation order, not frames or queued batch ownership.
template<class Word> struct RecordT {
 uint64_t sequence,eventSequence;
 Word event,thread,node,caller,manager,controller,xAddress,yAddress,child,childClass,childSibling,quad,quad11,quad54,quad5c,quadCount,camera,canvasWidthBits,canvasHeightBits,mode,rendererInstance,primitiveCount,primitiveType,startVertex,scopeDepth,quadClass,cameraClass,rendererClass;
 Word valid,scopeTopNode;
};
struct CorrectiveStats {
 uint64_t protectionReasons[18]{};
 // AdmissionReason order: admitted, provenance, math, geometry, shader, device.
 uint64_t tickReasons[6]{},canvasReasons[6]{};
 uint64_t requested=0,tickAttempts=0,tickAdmitted=0,tickRejected=0,canvasAttempts=0,canvasAdmitted=0,canvasRejected=0,submitted=0,nativeFallback=0,restoreFaults=0,busy=0,drainAcknowledged=0;
};
template<class Word> struct SnapshotT {
 CorrectiveStats corrective;
 Word version,size;
 uint64_t recordsWritten,scopeRecordsWritten,drawRecordsWritten,otherDrawRecordsWritten,eventCounts[3];
 Word ringNext,drawRingNext,otherDrawRingNext,scopeCount,drawCount,otherDrawCount,active,stopped,acquisitionFault;
 hud::Stats stats;
 hud_batch::Core batch;
 hud_shader_log::Log shaders;
 hudbatchmath::Recorder math;
 RecordT<Word> records[ScopeCapacity],drawRecords[DrawCapacity],otherDrawRecords[OtherDrawCapacity];
};
// Called only inside SnapshotImpl's existing quiescent-stop gate. No live copy.
template<class Snapshot,class Word>
void SealStopped(Snapshot& logData,const hud::Core& state,Word version,Word active,Word fault) {
 logData.version=version;logData.size=sizeof logData;logData.active=active;
 logData.stopped=state.stopped;logData.acquisitionFault=fault;logData.stats=state.stats;
}
// This is the production recording path, also exercised by the portable fixture.
// Readers remain injected SEH wrappers in the DLL; no allocation, IO or native flush.
template<class Snapshot,class Word,class Frame,class ReadWordFn,class ReadByteFn>
void Record(Snapshot& logData,hud::Core& state,Word exeBase,Word rendererBase,
            Word event,Word node,Word caller,const Frame* f,Word tid,
            ReadWordFn ReadWord,ReadByteFn ReadByte) {
 typename std::remove_reference<decltype(logData.records[0])>::type a={};a.sequence=++logData.recordsWritten;a.event=event;a.eventSequence=++logData.eventCounts[event];a.thread=tid;a.node=node;a.caller=caller;
 if(ReadWord(exeBase+0x610890,a.manager)&&ReadWord(a.manager+0x12c,a.controller))a.valid|=1;
 if(node && ReadWord(node+0x34,a.xAddress)&&ReadWord(node+0x38,a.yAddress))a.valid|=2;
 if(node && ReadWord(node+8,a.child)&&a.child && ReadWord(a.child,a.childClass)&&ReadWord(a.child+4,a.childSibling))a.valid|=4;
 a.scopeDepth=state.depth;a.scopeTopNode=state.depth?state.frames[state.depth-1].node:0;
 if(event==2 && f){
  a.rendererInstance=f->esi;a.primitiveCount=f->edi;
  if(ReadWord(f->ebp+0xc,a.primitiveType)&&ReadWord(f->ebp+0x10,a.startVertex))a.valid|=8;
  // Native renderer+F8 camera getter; raw fields are observations, not admission.
  if(ReadWord(f->esi,a.rendererClass)&&a.rendererClass==rendererBase+0x1e0468 && ReadWord(f->esi+0xf8,a.camera)&&a.camera && ReadWord(a.camera,a.cameraClass)&&a.cameraClass==rendererBase+0x21c968 && ReadWord(a.camera+0x34,a.canvasWidthBits)&&ReadWord(a.camera+0x38,a.canvasHeightBits)&&ReadWord(a.camera+0x18,a.mode))a.valid|=16;
  // Exact ordinary flush uses EBX=this. Unknown/cached callers never interpreted.
  if(caller==rendererBase+0x8d19a){a.quad=f->ebx;
   if(a.quad && ReadWord(a.quad,a.quadClass)&&a.quadClass==rendererBase+0x20b640 && ReadByte(a.quad+0x11,a.quad11)&&ReadByte(a.quad+0x54,a.quad54)&&ReadByte(a.quad+0x5c,a.quad5c)&&ReadWord(a.quad+0x60,a.quadCount))a.valid|=32;
  }
 }
 if(event==2){
  if(!(a.valid&16))++state.stats.canvasUnreadable;
  else if(a.canvasWidthBits==0x44480000 && a.canvasHeightBits==0x44160000)++state.stats.canvas800x600;
  else ++state.stats.canvasOther;
  if(a.valid&32){if(a.quad11)++state.stats.quadHazards[0];if(!a.quad5c)++state.stats.quadHazards[1];if(a.quadCount>=0x6000)++state.stats.quadHazards[2];if(a.quad54)++state.stats.quadHazards[3];}
 }
 if(event==2 && caller!=rendererBase+0x8d19a){
  ++logData.otherDrawRecordsWritten;logData.otherDrawRecords[logData.otherDrawRingNext]=a;
  logData.otherDrawRingNext=(logData.otherDrawRingNext+1)%OtherDrawCapacity;
  if(logData.otherDrawCount<OtherDrawCapacity)++logData.otherDrawCount;
 }else if(event==2){
  ++logData.drawRecordsWritten;logData.drawRecords[logData.drawRingNext]=a;
  logData.drawRingNext=(logData.drawRingNext+1)%DrawCapacity;
  if(logData.drawCount<DrawCapacity)++logData.drawCount;
 }else{
  ++logData.scopeRecordsWritten;logData.records[logData.ringNext]=a;
  logData.ringNext=(logData.ringNext+1)%ScopeCapacity;
  if(logData.scopeCount<ScopeCapacity)++logData.scopeCount;
 }
}
}
