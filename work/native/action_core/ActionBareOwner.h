#pragma once
#include "NativeIdentityCell.h"
// Equipment selection may precede activation/component binding. Quick tickets
// retain native identities, not reload's component/context snapshot.
struct ActionBareOwner {NativeIdentityCell actor,weapon;};
static void ActionBareClear(ActionBareOwner& s){NativeIdentityClear(s.actor);NativeIdentityClear(s.weapon);}
static bool ActionBareLive(const ActionBareOwner& s,void* actor,void* weapon){return NativeIdentityLive(s.actor,actor)&&NativeIdentityLive(s.weapon,weapon);}
static bool ActionBareCapture(ActionBareOwner& s,void* actor,void* weapon){ActionBareClear(s);if(!NativeIdentityCapture(s.actor,actor)||!NativeIdentityCapture(s.weapon,weapon)){ActionBareClear(s);return false;}return true;}
