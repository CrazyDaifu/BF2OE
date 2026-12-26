// Native-only boundary doubles. Game addresses are scalar map keys, never executed.
template<class T>static T field(void* p,int offset){
 U addr=(U)p;if(offset==0x1cc)return (T)(uintptr_t)active[addr];
 if constexpr(std::is_pointer_v<T>)return reinterpret_cast<T>(field(addr,offset));
 else return static_cast<T>(field(addr,offset));
}
static void* localActor=(void*)0x10000;
static void* captureDenied=0;
static u32 fakeTime=100;
static void* local_actor(){return localActor;}
static u32 clock_ms(){return fakeTime;}
static void* inspect_weapon(void* actor){return (void*)field((U)actor,0x1b8);}
static U nativeCurrent(U iface,U){return (U)inspect_weapon((void*)(iface-0x154));}
static void nativeSelect(void*,void*,u32);
static void nativeGetProxy(void* object,void** out){
 U p=field((U)object,0x7c);if(!p){p=(U)object+0x600;cell((U)object,0x7c)=p;cell(p,0)=1;cell(p,4)=(U)object;}
 ++cell(p,0);*out=(void*)p;
}
static void nativeFreeProxy(void*){}
static bool nativeBusy(void*,void*,bool){return false;}
static void* nativeQuery(void* object,u32){return (u8*)object+0x170;}
static u32 fakeQueryId=123;
template<class T>static T engine(U address){
 if constexpr(std::is_same_v<T,decltype(&nativeSelect)>){check(address==0x5a9280,"audited native select address");return &nativeSelect;}
 else if constexpr(std::is_same_v<T,decltype(&nativeGetProxy)>){check(address==0x720890,"audited native identity Get address");return &nativeGetProxy;}
 else if constexpr(std::is_same_v<T,decltype(&nativeFreeProxy)>){check(address==0x402d10,"audited native identity free address");return &nativeFreeProxy;}
 else if constexpr(std::is_same_v<T,decltype(&nativeBusy)>){check(address==0x5e0510,"audited native busy address");return &nativeBusy;}
 else if constexpr(std::is_same_v<T,u32*>){check(address==0x91c3dc,"audited native query identifier");return &fakeQueryId;}
 else {if(address==0x720890)return reinterpret_cast<T>((uintptr_t)&nativeGetProxy);return reinterpret_cast<T>(address);}
}
template<class T>static T method(void* object,U offset){
 if constexpr(std::is_same_v<T,void*>){check(offset==0x18,"audited native identity virtual method");return object==captureDenied?nullptr:engine<T>(0x720890);}
 else {check(offset==0xc,"only audited native query method may be called");return &nativeQuery;}
}
