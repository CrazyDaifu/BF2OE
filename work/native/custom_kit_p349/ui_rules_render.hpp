// Uses only the existing UI setters and scalar state supplied by renderInteraction.
static void UiRuleValue(const UiRule& rule,const UiRuleView& view,TextBuffer* value){
 if(rule.binding==1){const char* slots[9]={"Loadout","Knife","Sidearm","Primary weapon","Grenades","Equipment 1","Equipment 2","Equipment 3","Equipment 4"};value->add(slots[view.view<=8?view.view:0]);}
 else if(rule.binding==2){value->number(view.count?view.start:0);value->add("-");value->number(view.count?view.end:0);value->add(" / ");value->number(view.count);}
 else if(rule.binding==3)value->number(view.count);
 else if(rule.binding==4){value->add("Team ");value->number(view.team);value->add(" / Class ");value->number(view.position+1);}
}
static void UiRuleNode(TextBuffer* name,const char* prefix,const char* id){name->add(prefix);name->add(id);}
static void RenderUiRulesForView(const UiRuleView& state){
 if(!UiRulesReady())return;
 UiRuleView view=state;view.valid=view.valid&&view.view<=8&&view.team>=1&&view.team<=2&&view.position<7;
 for(U i=0;i<UiRuleCount;i++){
  const UiRule& rule=UiRules[i];bool visible=UiRuleVisible(rule,view);TextBuffer base;UiRuleNode(&base,"CKXPU_",rule.id);
  TextBuffer caption,value;if(rule.kind==2){UiRuleNode(&caption,"CKXPC_",rule.id);UiRuleNode(&value,"CKXPV_",rule.id);}
  if(visible&&rule.binding){TextBuffer text,node;UiRuleValue(rule,view,&text);node=rule.kind==2?value:base;node.add("TextNode");if(text.ok&&node.ok)uiText(node.b,text.b);}
  showUi(base.b,visible);if(rule.kind==2){showUi(caption.b,visible);showUi(value.b,visible);}
 }
}
