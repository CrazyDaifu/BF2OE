#include "ui_panel_geometry.h"
static int AppliedPanelOffsetX=0,AppliedPanelOffsetY=0;
static bool PanelLayoutAvailable=true;
// The owned panel emits __ckxp_ready only after rebuilding its original nodes.
// Applied coordinates belong to those nodes, not to the retained config value.
static void ResetPanelLayout(){AppliedPanelOffsetX=AppliedPanelOffsetY=0;PanelLayoutAvailable=true;}
static bool panelContains(int x,int y){return PanelLayoutAvailable&&x>=100+AppliedPanelOffsetX&&x<700+AppliedPanelOffsetX&&y>=90+AppliedPanelOffsetY&&y<520+AppliedPanelOffsetY;}
static U panelX(U x){return (U)((int)x+AppliedPanelOffsetX);}
static U panelY(U y){return (U)((int)y+AppliedPanelOffsetY);}
static bool positionPanelNodes(int x,int y){
 bool ok=true;
 for(U i=0;i<sizeof(UiPanelNodes)/sizeof(UiPanelNodes[0]);i++){
  TextBuffer active;active.add("hudBuilder.setActiveObject CKXPPanel ");active.add(UiPanelNodes[i].name);
  if(!uiLine(active.b)){ok=false;continue;}
  int px=UiPanelNodes[i].x,py=UiPanelNodes[i].y;
  if(equals(UiPanelNodes[i].name,"CKXPStatus"))py=131;
  if(equals(UiPanelNodes[i].name,"CKXPWheelHint")){px=490;py=131;}
  TextBuffer position;position.add("hudBuilder.setNodePos ");position.number((U)(px+x));position.add(" ");position.number((U)(py+y));if(!uiLine(position.b))ok=false;
 }
 return ok;
}
static void ApplyPanelLayout(){
 int x=(int)RuntimeConfig.customKitPanelOffsetX,y=(int)RuntimeConfig.customKitPanelOffsetY;
 if(x< -100||x>100||y< -90||y>80)return;
 if(x==AppliedPanelOffsetX&&y==AppliedPanelOffsetY&&PanelLayoutAvailable)return;
 if(positionPanelNodes(x,y)){AppliedPanelOffsetX=x;AppliedPanelOffsetY=y;PanelLayoutAvailable=true;return;}
 // An unsupported setter must not publish shifted mouse bounds. Restore all
 // original owned layouts; no mod HUD or native spawn nodes are touched.
 PanelLayoutAvailable=positionPanelNodes(0,0);AppliedPanelOffsetX=AppliedPanelOffsetY=0;
 if(!PanelLayoutAvailable){uiLine("hudBuilder.setActiveObject TopLayerHud CKXPPanel");uiLine("hudBuilder.setNodeShowVariable DemoRecInterfaceShow");ReleaseEditorClip(false);EditorOpen=false;}
}
