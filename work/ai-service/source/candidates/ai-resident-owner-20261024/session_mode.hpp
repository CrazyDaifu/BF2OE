#pragma once
#include "../ai-shared-batch-lock-20261024/product_receipt.hpp"
#include <stdexcept>
namespace bf2_session_mode {
// One contract for fresh payload sealing and both installation checks.
// Resident product captures are compact; timed diagnostics follow loaded Config.
struct Contract {
 bool resident;
 uint32_t expected(uint32_t configDebug) const {
  if(configDebug>1)throw std::runtime_error("invalid loaded Config debug mode");
  return resident?0u:configDebug;
 }
 void validate(const unsigned char* data,uint32_t configDebug,uint64_t nonce) const {
  uint32_t w[8];std::memcpy(w,data,sizeof(w));uint64_t actual;
  std::memcpy(&actual,data+16,sizeof(actual));
  if(w[0]!=bf2_product_receipt::ModeMagic||w[1]!=bf2_product_receipt::Version||
     w[2]!=expected(configDebug)||w[3]!=bf2_product_receipt::Size||
     actual!=nonce||w[6]||w[7])
   throw std::runtime_error("session mode/version/nonce ABI mismatch");
 }
 void seal(unsigned char* data,uint32_t configDebug,uint64_t nonce) const {
  if(!nonce)throw std::runtime_error("fresh session nonce is zero");
  validate(data,configDebug,0);
  std::memcpy(data+16,&nonce,sizeof(nonce));
  validate(data,configDebug,nonce);
 }
};
}
