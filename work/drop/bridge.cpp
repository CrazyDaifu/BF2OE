// Isolated 32-bit native bridge. Build evidence does not establish runtime safety.
// Caller must execute in verified fallingWeapons.con completion phase.
typedef unsigned int uint32_t;
struct EngineString { uint32_t proxy; union {char inlineData[16];const char* data;}; uint32_t length,capacity; };
static_assert(sizeof(EngineString)==28,"MSVCP71 layout");
typedef void (__thiscall *Assign)(void*,const EngineString*);
typedef void (__thiscall *SetCollision)(void*,const EngineString*);
typedef void (__thiscall *MapMaterial)(void*,uint32_t,const EngineString*,uint32_t);
typedef void* (__thiscall *Lookup)(void*,const EngineString*);
static bool ExactBounded(const EngineString* s,const char* expected,uint32_t limit) {
 if(!s || s->length>limit || s->capacity<s->length || s->capacity>1048576) return false;
 const char* data=s->capacity<16?s->inlineData:s->data;
 if(!data) return false;
 uint32_t n=0;while(expected[n]) {if(n>=s->length || data[n]!=expected[n]) return false;++n;}
 return n==s->length && data[n]==0;
}
static bool Exact(const EngineString* s,const char* expected){return ExactBounded(s,expected,64);}
static bool ExactPath(const EngineString* s,const char* expected){return ExactBounded(s,expected,256);}
struct BridgeLedger {volatile uint32_t entered;uint32_t status;uint32_t owned;uint32_t rollback;};
struct BridgeInputs {void* particle;const EngineString *name,*prefix,*material0,*material1;};
// Inputs must be real engine-created strings. No fabricated allocator/proxy.
// Return 1: configured; 0: untouched due to precondition; -1: partial mutation.
int __cdecl ConfigureNativeFallback(const BridgeInputs* in,BridgeLedger* ledger) {
 if(!ledger || ledger->entered) return 0;
 if(!in || !in->particle || !in->name || !in->prefix || !in->material0 || !in->material1) return 0;
 if(!Exact(in->name,"usrif_m4") || !Exact(in->prefix,"Objects/Weapons/Handheld/USRIF_M4/Meshes/") || !Exact(in->material0,"Collision_Material") || !Exact(in->material1,"lambert1")) return 0;
 unsigned char* p=(unsigned char*)in->particle;
 if(*(uint32_t*)p!=0x009016C8) return 0;
 if(!Exact((EngineString*)(p+0x0C),"fallingWeapon")) return 0;
 void* otm=*(void**)0x00A08F5C;void* cm=*(void**)0x00A05F90;
 if(!otm || !cm || *(uint32_t*)cm!=0x00919160 || *(void**)((unsigned char*)otm+0x54)!=p || !*((unsigned char*)cm+0x28)) return 0;
 // Never reconfigure a template with an existing binding/material vector.
 if(*(uint32_t*)(p+0x9C)!=0 || *(uint32_t*)(p+0x83C)!=*(uint32_t*)(p+0x840)) return 0;
 // Never alter a previously registered/shared fallback entry.
 Lookup lookup=(Lookup)0x006FBA80;
 unsigned char* existing=(unsigned char*)lookup(cm,in->name);
 if(existing){
 if(*(uint32_t*)existing!=0x919758 || existing[0x60]!=1 || !Exact((EngineString*)(existing+0x40),"usrif_m4") || !Exact((EngineString*)(existing+0x24),"Objects/Weapons/Handheld/USRIF_M4/Meshes/"))return 0;
 uint32_t ib=*(uint32_t*)(existing+8),ie=*(uint32_t*)(existing+12);if(!ib || ie<=ib || (ie-ib)%36)return 0;
 uint32_t cache=*(uint32_t*)(existing+0x18),count=*(uint32_t*)(existing+0x1C);
 if(cache && (count!=2 || ((unsigned short*)cache)[0]!=68 || ((unsigned short*)cache)[1]!=68))return 0;
 }
 // Native setter assigns template name then registers under ambient context.
 ledger->entered=1;ledger->status=1;
 ((SetCollision)0x00649BF0)(p,in->name);
 unsigned char* owned=(unsigned char*)lookup(cm,in->name);
 // Failure after setter is partial: caller must abort candidate activation.
 if(!owned || *(uint32_t*)owned!=0x00919758 || (existing ? owned!=existing : (*(void**)(owned+0x5C)!=p || owned[0x60]!=0))) return -1;
 ledger->owned=existing?0:(uint32_t)owned;
 // Only newly registered, unloaded, owned entry receives the stock prefix.
 Assign assign=*(Assign*)0x0087F318;
 if(!existing)assign(owned+0x24,in->prefix);
 ((MapMaterial)0x0064B9E0)(p,0,in->material0,68);
 ((MapMaterial)0x0064B9E0)(p,1,in->material1,68);
 uint32_t begin=*(uint32_t*)(p+0x83C),end=*(uint32_t*)(p+0x840);
 if(!Exact((EngineString*)(p+0x88),"usrif_m4") || !Exact((EngineString*)(owned+0x24),"Objects/Weapons/Handheld/USRIF_M4/Meshes/") || !begin || end-begin!=64 || !Exact((EngineString*)begin,"Collision_Material") || !Exact((EngineString*)(begin+32),"lambert1") || *(uint32_t*)(begin+28)!=68 || *(uint32_t*)(begin+60)!=68) {ledger->status=3;return -1;}
 ledger->status=2;
 return 1;
}
// Normal postcondition-failure rollback only. No SEH recovery claim.
int __cdecl RollbackNativeFallback(const BridgeInputs* in,BridgeLedger* ledger,const EngineString* empty) {
 if(!in || !ledger || !Exact(empty,"")) return 0;
 unsigned char* p=(unsigned char*)in->particle;void* cm=*(void**)0x00A05F90;
 if(!cm) return 0;
 unsigned char* owned=(unsigned char*)((Lookup)0x006FBA80)(cm,in->name);
 if(!cm || !*((unsigned char*)cm+0x28) || !owned || (ledger->owned && ((uint32_t)owned!=ledger->owned || *(void**)(owned+0x5C)!=p || owned[0x60]!=0))) return 0;
 uint32_t begin=*(uint32_t*)(p+0x83C),end=*(uint32_t*)(p+0x840);
 if(end<begin || end-begin>64 || (end-begin)%32) return 0;
 // Native vector erase(this, iterator output, first, last), ret12.
 typedef void (__thiscall *EraseMaterials)(void*,uint32_t*,uint32_t,uint32_t);
 uint32_t ignored=0;
 if(begin!=end) ((EraseMaterials)0x005EC540)(p+0x838,&ignored,begin,end);
 (*(Assign*)0x0087F318)(p+0x88,empty);
 typedef void (__thiscall *RemoveCollision)(void*,const EngineString*);
 if(ledger->owned)((RemoveCollision)0x006FDFD0)(cm,in->name);
 if((ledger->owned && ((Lookup)0x006FBA80)(cm,in->name)) || !Exact((EngineString*)(p+0x88),"") || *(uint32_t*)(p+0x83C)!=*(uint32_t*)(p+0x840)) return 0;
 ledger->rollback=1;ledger->status=4;return 1;
}
// Caller owns engine-created strings and must destroy them after this function.
int __cdecl ConfigureWithRollback(const BridgeInputs* in,BridgeLedger* ledger,const EngineString* empty) {
 int result=ConfigureNativeFallback(in,ledger);
 if(result<0 && !RollbackNativeFallback(in,ledger,empty)) {ledger->status=5;return -2;}
 return result;
}