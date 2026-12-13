// Node colors wrap the selected layout's slot 1 in a ColorEffect. They must
// target the outer layout so the effect paints before its Picture/Text child.
// The three owned background textures are opaque white at their original
// dimensions. They load when the UI is created; changing a theme never swaps
// a live PictureNode's texture. Default colors/alpha restore the original art.
static U themeChannel(int value){return value<0?0:value>255?255:(U)value;}
static U themeRgb(int r,int g,int b){return (themeChannel(r)<<16)|(themeChannel(g)<<8)|themeChannel(b);}
static void themeUnit(TextBuffer* line,U value){
 U scaled=(value*10000u+127u)/255u;if(scaled>=10000u){line->add("1");return;}
 line->add("0.");U divisor=1000;while(divisor){char digit[2]={(char)('0'+scaled/divisor),0};line->add(digit);scaled%=divisor;divisor/=10;}
}
static bool themeColor(const char* parent,const char* node,U rgb,U alpha){
 TextBuffer active;active.add("hudBuilder.setActiveObject ");active.add(parent);active.add(" ");active.add(node);if(!uiLine(active.b))return false;
 TextBuffer command;command.add("hudBuilder.setNodeColor ");themeUnit(&command,(rgb>>16)&255);command.add(" ");themeUnit(&command,(rgb>>8)&255);command.add(" ");themeUnit(&command,rgb&255);command.add(" ");themeUnit(&command,alpha);return command.ok&&uiLine(command.b);
}
static bool themeBackground(const char* node,U rgb,U alpha){
 return themeColor("CKXPPanel",node,rgb,alpha);
}
static U themeOpacity(U percent){return percent==78?200:(percent*255+50)/100;}
static void themeText(const char* parent,const char* node,U rgb){if(rgb<=0xffffffu)themeColor(parent,node,rgb,255);}
static void themeTextSeries(const char* prefix,U first,U count,U rgb){
 if(rgb>0xffffffu)return;
 for(U i=first;i<first+count;i++){TextBuffer name;name.add(prefix);name.number(i);themeText("CKXPPanel",name.b,rgb);}
}
static void ApplyEditorTextTheme(){
 U title=RuntimeConfig.customKitTextColor,slots=RuntimeConfig.customKitSlotTextColor,weapons=RuntimeConfig.customKitWeaponTextColor;
 U meta=RuntimeConfig.customKitMetaTextColor,hints=RuntimeConfig.customKitHintTextColor,actions=RuntimeConfig.customKitActionTextColor;
 const char* titleNodes[]={"CKXPTitle","CKXPVersion","CKXPMessage"};
 for(U i=0;i<sizeof(titleNodes)/sizeof(titleNodes[0]);i++)themeText("CKXPPanel",titleNodes[i],title);
 themeTextSeries("CKXPSlotTitle",1,8,slots);themeTextSeries("CKXPSlotValue",1,8,slots);
 themeTextSeries("CKXPRow",0,8,weapons);themeTextSeries("CKXPMeta",0,8,meta);
 const char* hintNodes[]={"CKXPStatus","CKXPWheelHint","CKXPEmpty","CKXPHelp"};
 for(U i=0;i<sizeof(hintNodes)/sizeof(hintNodes[0]);i++)themeText("CKXPPanel",hintNodes[i],hints);
 themeText("CKXPPanel","CKXPResetLabel",actions);themeText("TopLayerHud","CKXPLabel",actions);
}
static void ApplyEditorTheme(){
 U opacity=RuntimeConfig.customKitBackgroundOpacity,rgb=RuntimeConfig.customKitBackgroundColor;
 if(opacity>100||rgb>0xffffffu)return;
 U header=RuntimeConfig.customKitHeaderColor,headerOpacity=RuntimeConfig.customKitHeaderOpacity;
 U sidebar=RuntimeConfig.customKitSidebarColor,sidebarOpacity=RuntimeConfig.customKitSidebarOpacity;
 if((header!=0xffffffffu&&header>0xffffffu)||(sidebar!=0xffffffffu&&sidebar>0xffffffu))return;
 if((headerOpacity!=0xffffffffu&&headerOpacity>100)||(sidebarOpacity!=0xffffffffu&&sidebarOpacity>100))return;
 U alpha=themeOpacity(opacity);int r=(rgb>>16)&255,g=(rgb>>8)&255,b=rgb&255;
 themeBackground("CKXPBackground",rgb,alpha);
 themeBackground("CKXPHeader",header==0xffffffffu?themeRgb(r-7,g-7,b-7):header,headerOpacity==0xffffffffu?alpha*190/200:themeOpacity(headerOpacity));
 for(U slot=1;slot<=8;slot++){TextBuffer name;name.add("CKXPSlotBack");name.number(slot);themeBackground(name.b,sidebar==0xffffffffu?themeRgb(r+13,g+16,b+18):sidebar,sidebarOpacity==0xffffffffu?alpha*70/200:themeOpacity(sidebarOpacity));}
 ApplyEditorTextTheme();
}
