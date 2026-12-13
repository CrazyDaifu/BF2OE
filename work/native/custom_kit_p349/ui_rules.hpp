// Owned UI declarations. No Config fields, engine addresses or equipment policy.
struct UiRule {U binding,condition,slot,kind;char id[33];};
struct UiRuleView {bool valid;U view,count,start,end,team,position;};
static UiRule UiRules[32]={};
static U UiRuleCount=0,UiRuleHudEpoch=0,UiRuleReadyEpoch=0;
static bool UiRulesBuilding=false,UiRulesFailed=false;
static char uiRuleLower(char c){return c>='A'&&c<='Z'?c+32:c;}
static bool uiRuleSame(const char* a,const char* b){for(U i=0;i<192;i++){if(uiRuleLower(a[i])!=uiRuleLower(b[i]))return false;if(!a[i])return true;}return false;}
static bool uiRulePrefix(const char* text,const char* prefix){for(U i=0;prefix[i];i++)if(uiRuleLower(text[i])!=prefix[i])return false;return true;}
static void BeginUiRulesHud(){++UiRuleHudEpoch;if(!UiRuleHudEpoch)++UiRuleHudEpoch;UiRuleReadyEpoch=0;UiRuleCount=0;UiRulesBuilding=true;UiRulesFailed=false;}
static void SealUiRulesHud(){if(!UiRulesBuilding)return;UiRuleReadyEpoch=UiRulesFailed?0:UiRuleHudEpoch;UiRulesBuilding=false;}
static void EndUiRulesHud(){if(UiRulesBuilding){UiRuleReadyEpoch=0;UiRuleCount=0;UiRulesBuilding=false;}}
// Only the owned bootstrap may declare a table. Other rule commands are consumed
// but cannot reload an old ready receipt or fall through as a filename.
static bool HandleUiRuleCommand(const char* text){
 if(!uiRulePrefix(text,"__ckxp_rule"))return false;
 if(!UiRulesBuilding)return true;
 if(uiRuleSame(text,"__ckxp_rule_clear")){UiRuleCount=0;UiRuleReadyEpoch=0;UiRulesFailed=false;return true;}
 const char* prefix="__ckxp_rule_";if(!uiRulePrefix(text,prefix)){UiRulesFailed=true;return true;}
 U at=12;UiRule rule={};U* values[4]={&rule.binding,&rule.condition,&rule.slot,&rule.kind};
 for(U i=0;i<4;i++){char digit=text[at++];if(digit<'0'||digit>'9'||text[at++]!='_'){UiRulesFailed=true;return true;}*values[i]=(U)(digit-'0');}
 if(rule.binding>4||rule.condition>3||rule.slot<1||rule.slot>8||rule.kind>2||(!rule.kind&&rule.binding)){UiRulesFailed=true;return true;}
 U n=0;for(;text[at+n]&&n<33;n++){char c=text[at+n];bool letter=(c>='A'&&c<='Z')||(c>='a'&&c<='z');if(!letter&&(n==0||!((c>='0'&&c<='9')||c=='_'))){UiRulesFailed=true;return true;}if(n<32)rule.id[n]=c;}
 if(!n||n>32){UiRulesFailed=true;return true;}rule.id[n]=0;
 for(U i=0;i<UiRuleCount;i++)if(uiRuleSame(UiRules[i].id,rule.id)){UiRulesFailed=true;return true;}
 if(UiRuleCount>=32){UiRulesFailed=true;return true;}UiRules[UiRuleCount++]=rule;return true;
}
static bool UiRulesReady(){return UiRuleHudEpoch&&UiRuleReadyEpoch==UiRuleHudEpoch&&!UiRulesBuilding&&!UiRulesFailed;}
static bool UiRuleVisible(const UiRule& rule,const UiRuleView& view){
 if(!view.valid)return !rule.binding&&!rule.condition;
 if(rule.condition==1)return view.count!=0;if(rule.condition==2)return view.count==0;if(rule.condition==3)return view.view==rule.slot;return true;
}
