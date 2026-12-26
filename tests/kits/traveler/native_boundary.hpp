#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <vector>
#include <string>
#include <set>
#define __thiscall
using U=unsigned;
using B=unsigned char;
static unsigned assertions=0,scenarios=0;
static std::string label;
static void check(bool value,const char*message){++assertions;if(!value){std::printf("FAIL [%s] %s\n",label.c_str(),message);std::exit(2);}}
static std::map<U,U> memory,slotOf,active,usePhase;
static std::map<U,std::vector<U>> children;
static std::map<U,U> carryBySlot,uncarryBySlot;
static std::string failOp;
static int failAt=0,seenOp=0;
static bool failAfter=false,failureHit=false,arming=false;
static bool identityLive=true,policyLive=true,alwaysFailCarry=false;
static bool nestedNative=false;
static std::string lifeEvent; static U lifeAt=0,lifeSeen=0,postLifeCalls=0,deadReads=0;
static void boundaryEntry(){if(!nestedNative&&arming&&!identityLive)++postLifeCalls;}
static void boundaryExit(const char* op){if(!nestedNative&&arming&&!lifeEvent.empty()&&lifeEvent==op&&++lifeSeen==lifeAt)identityLive=false;}
static U totalCarry=0,selectionCalls=0,dieAfter=0,expireAfter=0,nonTargetDeactivations=0;
static U field(U p,int offset){if(arming&&!identityLive)++deadReads;check(p!=0,"production must not dereference null object");return memory[p+offset];}
static U& cell(U p,int offset){check(p!=0,"double must not write null object");return memory[p+offset];}
static bool fault(const char*name){if(nestedNative||!arming||failureHit||failOp!=name)return false;if(++seenOp!=failAt)return false;failureHit=true;return true;}
static void nativeDetach(U parent,U item){boundaryEntry();
 bool failed=fault("detach");if(failed&&!failAfter)return;
 auto &v=children[parent];for(auto it=v.begin();it!=v.end();++it)if(*it==item){v.erase(it);break;}
 cell(item,0x28)=0;boundaryExit("detach");
}
static void nativeAttach(U parent,U item){boundaryEntry();
 bool failed=fault("attach");if(failed&&!failAfter)return;
 check(!field(item,0x28),"native attach requires detached child");
 for(U child:children[parent])check(child!=item,"native child list cannot contain duplicate");
 children[parent].push_back(item);cell(item,0x28)=parent;boundaryExit("attach");
}
static void deactivate(U actor,U item){if(!item)return;if(slotOf[item]>=4&&active[item])++nonTargetDeactivations;
 if(field(item,0x28)==actor){bool was=nestedNative;nestedNative=true;nativeDetach(actor,item);nestedNative=was;}active[item]=0;usePhase[item]=0;
}
static void nativeCarry(U iface,U player,U actor){boundaryEntry();
 U item=iface-0x16c,slot=slotOf[item];check(slot>=1&&slot<=3,"carry only target slots");
 ++carryBySlot[slot];if(alwaysFailCarry)return;
 bool failed=fault("carry");if(failed&&!failAfter)return;
 check(!field(field(actor,0x1fc),slot*4),"carry never overwrites occupied slot");
 cell(item,0x1e4)=item+0x900;cell(item+0x900,4)=player;
 if(fault("proxy"))return;
 cell(field(actor,0x1fc),slot*4)=item;
 ++totalCarry;if(dieAfter==totalCarry)identityLive=false;if(expireAfter==totalCarry)policyLive=false;boundaryExit("carry");
}
static void nativeUncarry(U iface,U,U actor){boundaryEntry();
 U item=iface-0x16c,slot=slotOf[item];check(slot>=1&&slot<=3,"uncarry only target slots");
 ++uncarryBySlot[slot];bool failed=fault("uncarry");if(failed&&!failAfter)return;
 if(field(item,0x28)){bool was=nestedNative;nestedNative=true;nativeDetach(field(item,0x28),item);nestedNative=was;}
 cell(field(actor,0x1fc),slot*4)=0;cell(item,0x1e4)=0;active[item]=0;usePhase[item]=0;
 // 5AA750 -> 5A9BF0 clears actor current pointer group after firearm removal.
 cell(actor,0x1b8)=0;boundaryExit("uncarry");
}
static void nativeDeselect(U iface,U slot){boundaryEntry();
 U actor=iface-0x15c,item=field(field(actor,0x1fc),slot*4);
 bool failed=fault("deselect");if(failed&&!failAfter)return;
 deactivate(actor,item);boundaryExit("deselect");
}
