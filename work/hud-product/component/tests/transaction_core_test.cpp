#include "../src/transaction_core.hpp"
#include <cassert>
#include <iostream>
struct Plan {unsigned count=8;};
struct Mock {
 int bytes[8]={};bool open[8]={};int calls=0,failAt=0,secondFail=0;bool saved=false;
 bool fail(){++calls;return calls==failAt||calls==secondFail;}
 void reset(unsigned i){open[i]=false;}
 bool writable(unsigned i,bool){if(open[i])return true;if(fail())return false;open[i]=true;return true;}
 bool write(unsigned i,bool install){bytes[i]=install?1:0;return !fail();} // failure may occur AFTER partial write
 bool restore(unsigned i){if(fail())return false;open[i]=false;return true;}
 bool flush(unsigned){return !fail();}
 void preserveError(){saved=true;}
};
int main(){
 static_assert(hudtx::ExpectedMemoryAccessFault(0xC0000005UL),"AV expected");
 static_assert(hudtx::ExpectedMemoryAccessFault(0xC0000006UL),"in-page expected");
 for(unsigned long code : {0UL,0xE06D7363UL,0xC00000FDUL,0xC000001DUL,0x80000003UL,0xC0000094UL})
  assert(!hudtx::ExpectedMemoryAccessFault(code)); // C++ EH, stack, instruction, breakpoint, divide

 Plan p;
 {Mock m;bool poison=false;assert(hudtx::ExecutePatchSet(p,true,m,poison));for(int x:m.bytes)assert(x==1);assert(!poison);assert(hudtx::ExecutePatchSet(p,false,m,poison));for(int x:m.bytes)assert(x==0);}
 for(int failure=1;failure<=32;++failure){Mock m;m.failAt=failure;bool poison=false;assert(!hudtx::ExecutePatchSet(p,true,m,poison));assert(!poison);for(int x:m.bytes)assert(x==0);for(bool x:m.open)assert(!x);assert(m.saved);}
 // Failed rollback must be distinguished from safe rollback and never resumed.
 {Mock m;m.failAt=4;m.secondFail=5;bool poison=false;assert(!hudtx::ExecutePatchSet(p,true,m,poison));assert(poison);}
 for(int failure=1;failure<=32;++failure){Mock m;for(int& x:m.bytes)x=1;m.failAt=failure;bool poison=false;assert(!hudtx::ExecutePatchSet(p,false,m,poison));assert(!poison);for(int x:m.bytes)assert(x==1);}
 std::cout<<"transaction core: success, 64 primary fault cases, rollback poison passed\n";
}
