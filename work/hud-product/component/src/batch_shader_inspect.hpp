#pragma once
// Structural diagnostic ONLY, never a POSITION/matrix/draw authorization.
// p0b/position_authority.hpp derives from:
// recovery/prototypes/POSITION_AUTHORITY_P0B_CORE_WINDOWS/position-authority-prototype/position_authority.hpp
// VS1.1 profile parsing/resource limits are local extensions. Resource and
// owned-clone-marker predicates follow native_tick_authority.hpp, without constructing any fake Contract,
// rewriting words, uploading constants, creating a shader, or issuing a draw.
#include "p0b/position_authority.hpp"
#include <type_traits>
namespace hud_batch_shader {
enum Reason : uint32_t { Accepted, InvalidCapture, UnsupportedCaps, BytecodeRejected,
 AlreadyPatched, NoUnusedTemp, NoFourConstants, SlotBudget, TokenBudget, Exception };
struct Result {
 bool accepted=false;
 Reason reason=InvalidCapture;
 int32_t positionInput=-1,positionOutput=-1,unusedTemp=-1,constantBase=-1;
 uint32_t slots=0; // ORIGINAL instruction slots; the P0B suffix needs four more.
};
static_assert(std::is_trivially_copyable<Result>::value,"snapshot result must remain fixed POD-like data");
static_assert(sizeof(Result)==28,"protocol-6 full snapshot Result layout");
// Separate from Result: the legacy stopped-only protocol-6 snapshot stays fixed.
struct Diagnostic {
 uint32_t version=0,wordCount=0,capsConstants=0,capsTemps=0,capsSlots=0;
 uint32_t errorOffset=UINT32_MAX,snippetStart=0,snippetCount=0;
 uint32_t words[8]{};char error[96]{};
};
static_assert(std::is_trivially_copyable<Diagnostic>::value&&sizeof(Diagnostic)==160,"bounded shader diagnostic");
inline void beginDiagnostic(const uint32_t* words,uint32_t count,const hudp0::Caps& caps,Diagnostic* out) noexcept {
 if(!out)return;
 *out=Diagnostic{};out->capsConstants=caps.constants;out->capsTemps=caps.temps;out->capsSlots=caps.slots;
 // An invalid count is not proof of a readable buffer, even for its first word.
 if(words&&count&&count<=4096){out->wordCount=count;out->version=words[0];}
}
inline void diagnosticError(const uint32_t* words,Diagnostic* out,const char* message,size_t offset=SIZE_MAX) noexcept {
 if(!out)return;
 if(message){size_t n=0;for(;n+1<sizeof(out->error)&&message[n];++n)out->error[n]=message[n];out->error[n]=0;}
 if(offset<out->wordCount)out->errorOffset=static_cast<uint32_t>(offset);
 if(!words||!out->wordCount)return;
 out->snippetStart=offset<out->wordCount&&offset>2?static_cast<uint32_t>(offset-2):0;
 const uint32_t left=out->wordCount-out->snippetStart;out->snippetCount=left<8?left:8;
 for(uint32_t i=0;i<out->snippetCount;++i)out->words[i]=words[out->snippetStart+i];
}
// words must point to a successful owned capture, never directly to game memory.
// Call outside SEH leaf functions: original P0B inspect uses std::vector/Error.
// At most 4096 captured DWORDs; exceptions/allocation failure remain diagnostic.
inline Result inspect(const uint32_t* words,uint32_t count,const hudp0::Caps& caps,Diagnostic* diagnostic=nullptr) noexcept {
 Result r;beginDiagnostic(words,count,caps,diagnostic);
 if(!words||!count||count>4096){diagnosticError(nullptr,diagnostic,"invalid_capture");return r;}
 if(!caps.constants||caps.constants>256||!caps.temps||caps.temps>32||!caps.slots||caps.slots>32768){r.reason=UnsupportedCaps;diagnosticError(words,diagnostic,"unsupported_caps");return r;}
 try {
  const std::vector<hudp0::Word> captured(words,words+count);
  const hudp0::Program p=hudp0::inspect(captured,caps);
  r.positionInput=p.positionInput;r.positionOutput=p.positionOutput;r.slots=p.slots;
  // inspect above validates lengths before this token-aware comment traversal.
  for(size_t i=1;i<captured.size();) {
   const unsigned code=captured[i]&0xffff;
   if(code==0xfffe) {
    const unsigned n=(captured[i]>>16)&0x7fff;
    if(n==2&&captured[i+1]==0x42503048u&&captured[i+2]==1){r.reason=AlreadyPatched;diagnosticError(words,diagnostic,"already_patched");return r;}
    i+=1+n;
   } else if(code==0xffff)break;
   else i+=1+(hudp0::legacy(p)?hudp0::format(code,i).first:(captured[i]>>24)&15);
  }
  for(unsigned i=0;i<p.limits.temps;++i)if(!p.temps[i]){r.unusedTemp=static_cast<int32_t>(i);break;}
  for(unsigned i=0;i+4<=p.limits.constants;++i)
   if(!p.constants[i]&&!p.constants[i+1]&&!p.constants[i+2]&&!p.constants[i+3]){r.constantBase=static_cast<int32_t>(i);break;}
  if(r.unusedTemp<0){r.reason=NoUnusedTemp;diagnosticError(words,diagnostic,"no_unused_temp");return r;}
  if(r.constantBase<0){r.reason=NoFourConstants;diagnosticError(words,diagnostic,"no_four_constants");return r;}
  if(p.slots+4>p.limits.slots){r.reason=SlotBudget;diagnosticError(words,diagnostic,"slot_budget");return r;}
  if(captured.size()+19>65536){r.reason=TokenBudget;diagnosticError(words,diagnostic,"token_budget");return r;}
  r.reason=Accepted;r.accepted=true;return r;
 } catch(const hudp0::Error& e) {r.reason=BytecodeRejected;diagnosticError(words,diagnostic,e.what(),e.offset);return r;}
 catch(...) {r.reason=Exception;diagnosticError(words,diagnostic,"inspection_exception");return r;}
}
}
