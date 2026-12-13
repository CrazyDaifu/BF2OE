#pragma once
// Native proxy Get may create the first canonical cell. Retain its reference;
// do not require some unrelated feature to have created a proxy beforehand.
struct NativeIdentityCell {void *object,*proxy;u32 id;};
static void NativeIdentityRelease(void*& proxy){if(!proxy)return;u32 refs=--((u32*)proxy)[0];if(!refs){typedef void (__cdecl* Free)(void*);engine<Free>(0x402d10)(proxy);}proxy=0;}
static void NativeIdentityClear(NativeIdentityCell& s){NativeIdentityRelease(s.proxy);s.object=0;s.id=0;}
static bool NativeIdentityLive(const NativeIdentityCell& s,void* object){return object&&s.object==object&&s.proxy&&field<void*>(s.proxy,4)==object&&field<void*>(object,0x7c)==s.proxy&&field<u32>(object,0x10)==s.id;}
static bool NativeIdentityCapture(NativeIdentityCell& s,void* object){
 NativeIdentityClear(s);if(!object||method<void*>(object,0x18)!=engine<void*>(0x720890))return false;
 void* existing=field<void*>(object,0x7c);if(existing&&(!field<u32>(existing,0)||field<u32>(existing,0)>=0x7fffffffu||field<void*>(existing,4)!=object))return false;
 typedef void (__thiscall* Get)(void*,void**);void* proxy=0;engine<Get>(0x720890)(object,&proxy);
 if(!proxy||field<void*>(object,0x7c)!=proxy||field<void*>(proxy,4)!=object){NativeIdentityRelease(proxy);return false;}
 s.object=object;s.proxy=proxy;s.id=field<u32>(object,0x10);if(!NativeIdentityLive(s,object)){NativeIdentityClear(s);return false;}return true;
}
