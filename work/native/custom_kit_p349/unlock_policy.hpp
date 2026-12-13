// Custom-loadout policy compiled outside the game. Native default Kit items are
// not removed. Only a complete current bootstrap batch grants custom admission.
struct UnlockPolicyRule {U mask;char equipment[64];};
static UnlockPolicyRule UnlockPolicyRules[128]={};
static U UnlockPolicyCount=0,UnlockPolicyExpected=0,UnlockPolicyEpoch=0,UnlockPolicyReadyEpoch=0;
static bool UnlockPolicyBuilding=false,UnlockPolicyHeader=false,UnlockPolicyFailed=false;
static U UnlockAdmissionEpoch=1;
static volatile long UnlockPolicyChanging=0;
static char unlockPolicyLower(char c){return c>='A'&&c<='Z'?c+32:c;}
static bool unlockPolicyPrefix(const char* text,const char* prefix){for(U i=0;prefix[i];i++)if(unlockPolicyLower(text[i])!=prefix[i])return false;return true;}
static bool unlockPolicySame(const char* a,const char* b){for(U i=0;i<64;i++){if(unlockPolicyLower(a[i])!=unlockPolicyLower(b[i]))return false;if(!a[i])return true;}return false;}
static bool unlockPolicyNumber(const char*& at,U limit,char end,U* result){
 U value=0,count=0;while(*at>='0'&&*at<='9'){U digit=(U)(*at++-'0');if(value>(limit-digit)/10)return false;value=value*10+digit;++count;}
 if(!count||*at!=end)return false;if(end)++at;*result=value;return true;
}
static void BeginUnlockPolicyHud(){++UnlockAdmissionEpoch;if(!UnlockAdmissionEpoch)++UnlockAdmissionEpoch;++UnlockPolicyEpoch;if(!UnlockPolicyEpoch)++UnlockPolicyEpoch;UnlockPolicyReadyEpoch=0;UnlockPolicyCount=UnlockPolicyExpected=0;UnlockPolicyBuilding=true;UnlockPolicyHeader=UnlockPolicyFailed=false;}
static void SealUnlockPolicyHud(){
 if(!UnlockPolicyBuilding)return;
 UnlockPolicyReadyEpoch=UnlockPolicyHeader&&!UnlockPolicyFailed&&UnlockPolicyCount==UnlockPolicyExpected?UnlockPolicyEpoch:0;
 UnlockPolicyBuilding=false;
}
static void EndUnlockPolicyHud(){if(UnlockPolicyBuilding){UnlockPolicyReadyEpoch=0;UnlockPolicyCount=0;UnlockPolicyBuilding=false;}}
static bool HandleUnlockPolicyCommand(const char* text){
 if(!unlockPolicyPrefix(text,"__ckxp_unlock"))return false;
 if(!UnlockPolicyBuilding)return true;
 if(unlockPolicyPrefix(text,"__ckxp_unlock_begin_")){
  const char* at=text+20;U count=0;
  if(UnlockPolicyHeader||!unlockPolicyNumber(at,128,0,&count)){UnlockPolicyFailed=true;return true;}
  UnlockPolicyHeader=true;UnlockPolicyExpected=count;return true;
 }
 if(!UnlockPolicyHeader||!unlockPolicyPrefix(text,"__ckxp_unlock_")){UnlockPolicyFailed=true;return true;}
 const char* at=text+14;UnlockPolicyRule rule;for(U i=0;i<64;i++)((volatile char*)rule.equipment)[i]=0;
 if(!unlockPolicyNumber(at,16383,'_',&rule.mask)){UnlockPolicyFailed=true;return true;}
 U n=0;for(;at[n]&&n<64;n++){char c=at[n];if(!((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'||c=='-')){UnlockPolicyFailed=true;return true;}if(n<63)rule.equipment[n]=c;}
 if(!n||n>63||UnlockPolicyCount>=UnlockPolicyExpected||UnlockPolicyCount>=128){UnlockPolicyFailed=true;return true;}rule.equipment[n]=0;
 for(U i=0;i<UnlockPolicyCount;i++)if(unlockPolicySame(UnlockPolicyRules[i].equipment,rule.equipment)){UnlockPolicyFailed=true;return true;}
 UnlockPolicyRules[UnlockPolicyCount++]=rule;return true;
}
static bool UnlockPolicyReady(){return UnlockPolicyEpoch&&UnlockPolicyReadyEpoch==UnlockPolicyEpoch&&!UnlockPolicyBuilding&&!UnlockPolicyFailed;}
// Bot randomization depends only on the static equipment policy, not on a
// local human kill/reset/error publication. A fresh HUD policy invalidates this
// ticket immediately, including incomplete/failed batches.
static U UnlockPolicyStaticTicket(){return UnlockPolicyReady()?UnlockPolicyEpoch:0;}
static bool UnlockPolicyStaticTicketCurrent(U ticket){return ticket&&ticket==UnlockPolicyStaticTicket();}
static U UnlockPolicyTicket(){return UnlockPolicyReady()&&!UnlockPolicyChanging?UnlockAdmissionEpoch:0;}
static bool UnlockPolicyTicketCurrent(U ticket){return ticket&&ticket==UnlockPolicyTicket();}
static bool UnlockPolicyAllows(const char* equipment,U team,U position){
 if(!UnlockPolicyReady()||!equipment||team<1||team>2||position>6)return false;
 U bit=1u<<((team-1)*7+position);
 for(U i=0;i<UnlockPolicyCount;i++)if(unlockPolicySame(equipment,UnlockPolicyRules[i].equipment))return (UnlockPolicyRules[i].mask&bit)!=0;
 return true;
}
