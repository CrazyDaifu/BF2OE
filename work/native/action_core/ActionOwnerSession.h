#pragma once
#include "NativeIdentityCell.h"
// Each cross-frame receipt owns its identity cells and exact reload component/context.
struct ActionOwnerSession {NativeIdentityCell actor,weapon;void *component,*context;};
static void ActionOwnerClear(ActionOwnerSession& s){NativeIdentityClear(s.actor);NativeIdentityClear(s.weapon);s.component=s.context=0;}
static bool ActionOwnerLive(const ActionOwnerSession& s,void* actor,void* weapon){
 if(!NativeIdentityLive(s.actor,actor)||!NativeIdentityLive(s.weapon,weapon))return false;
 void* component=field<void*>(weapon,0x1a4);
 return component==s.component&&(!component||(field<void*>(component,0)==engine<void*>(0x8f6ca0)&&field<void*>(component,4)==s.context));
}
static bool ActionOwnerCapture(ActionOwnerSession& s,void* actor,void* weapon){
 ActionOwnerClear(s);if(!NativeIdentityCapture(s.actor,actor)||!NativeIdentityCapture(s.weapon,weapon)){ActionOwnerClear(s);return false;}
 s.component=field<void*>(weapon,0x1a4);
 if(s.component){if(field<void*>(s.component,0)!=engine<void*>(0x8f6ca0)){ActionOwnerClear(s);return false;}s.context=field<void*>(s.component,4);}
 if(!ActionOwnerLive(s,actor,weapon)){ActionOwnerClear(s);return false;}return true;
}
