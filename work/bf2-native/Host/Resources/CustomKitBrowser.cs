using System;
using System.Collections.Generic;
using System.Drawing;
using System.Globalization;
using System.Linq;
using System.Text;

namespace BF2Patcher {
 internal static partial class CustomKitEditorPack {
  internal static readonly string[] ToolLabels={"搜索 Find","类别 Type","可用 Ready","收藏 Stars","置顶 Pin","清除 Clear","恢复栏 Reset"};
  const string ToolKeys="FTAGPLR"; // order follows ToolLabels
  static void ToolButton(StringBuilder hud,Dictionary<string,byte[]> files,string id,string command,Rectangle bounds,int x,int y,string caption) {
   string action="tool"+id;
   files["BF2OECKXP/ui/actions/"+action+".con"]=Encoding.ASCII.GetBytes("Console.run __ckxp_tool_"+command+"\r\n");
   hud.AppendFormat(CultureInfo.InvariantCulture,"hudBuilder.createButtonNode CKXPPanel CKXPTool{0} {1} {2} {3} {4}\nhudBuilder.setButtonNodeMouseArea 0 0 {3} {4}\n",id,bounds.X+x,bounds.Y+y,bounds.Width,bounds.Height);
   hud.Append("hudBuilder.setButtonNodeTexture 1 Ingame/BF2OECKXP/idle\nhudBuilder.setButtonNodeTexture 2 Ingame/BF2OECKXP/pressed\nhudBuilder.setButtonNodeTexture 3 Ingame/BF2OECKXP/hover\n");
   hud.Append("hudBuilder.setButtonNodeConCmd \"run /Menu/BF2OECKXP/ui/actions/").Append(action).Append(".con\" 0\n");
   UserText(hud,"CKXPToolLabel"+id,bounds,x,y,"Ingame/BF2OECKXP/editor/"+(caption=="☆"?"star":action),caption,caption=="☆"?2:0,1,0xffffff,100,files);
  }
  static void RewardHud(StringBuilder hud,CustomKitDecoration style,Dictionary<string,byte[]> files){
   const string root="CKXPGrantRoot",texture="Ingame/BF2OECKXP/editor/grant";
   hud.Append("hudBuilder.createTransformNode TopLayerHud CKXPGrantRoot 1600 1200 800 600\nhudBuilder.setNodeShowVariable ShowIngameHud\n");
   int width=Math.Min(640,Math.Max(370,style.Width));
   int x=Math.Max(0,Math.Min(800-width,style.X+(style.Width-width)/2)),y=Math.Min(568,style.Y);
   Picture(hud,"CKXPGrantBG",new Rectangle(x,y,width,32),0,0,"Ingame/BF2OECKXP/panel",style.Color,Math.Max(65,style.Opacity),root);
   Picture(hud,"CKXPGrantAccent",new Rectangle(x,y,3,32),0,0,"Ingame/BF2OECKXP/panel",style.AccentColor,100,root);
   var labels=new[]{"全部装备已解锁  ·  ALL UNLOCKED","装备奖励生效  ·  BONUS ACTIVE","限时装备已开放  ·  TIMED BONUS","装备奖励结束  ·  BONUS ENDED"};
   for(int i=0;i<labels.Length;i++)files["HUD/Texture/"+texture+(i+1)+".dds"]=TextTexture(labels[i],width-90,24,1,1);
   Picture(hud,"CKXPGrantText",new Rectangle(x+7,y+4,width-90,24),0,0,texture+"1",style.TextColor,100,root);
   DynamicText(hud,"CKXPGrantTime",new Rectangle(x+width-81,y+5,77,22),0,0,1,1,style.AccentColor,100,root);
  }
  static string BrowserLayout(string panel,Settings settings,CustomKitDecoration style,CustomKitUnlockDocument policy,Dictionary<string,byte[]> files) {
   int x=settings.CustomKitPanelOffsetX,y=settings.CustomKitPanelOffsetY;
   var hud=new StringBuilder();
   for(int n=0;n<7;n++){
    var area=n==6?new Rectangle(450,493,76,25):new Rectangle(274+n*68,150,66,21);
    ToolButton(hud,files,n.ToString(CultureInfo.InvariantCulture),ToolKeys[n].ToString(),area,x,y,ToolLabels[n]);
   }
   for(int i=0;i<8;i++){
    string id="S"+i.ToString(CultureInfo.InvariantCulture);
    ToolButton(hud,files,id,id,new Rectangle(644,174+36*i,28,33),x,y,"☆");
   }
   int index=0;
   foreach(var item in policy.Catalog){
    bool alias=item.Alias.Length!=0;
    string token="-";
    if(alias){
     ++index;
     string path="HUD/Texture/Ingame/BF2OECKXP/editor/alias"+index.ToString(CultureInfo.InvariantCulture);
     files[path+".dds"]=TextTexture(item.Alias,260,18,0,0,true);
     files[path+"s.dds"]=TextTexture(item.Alias,132,16,0,0,true);
     token="a"+String.Concat(item.Alias.Where(c=>c>=32&&c<127).Select(c=>((int)c).ToString("x2",CultureInfo.InvariantCulture)));
    }
    hud.AppendFormat(CultureInfo.InvariantCulture,"Console.run __ckxp_catalog_{0}_{1}_{2}_{3}\n",item.Category,alias?index:0,token,item.Code);
   }
   if(index>0){
    for(int i=0;i<8;i++){
     Picture(hud,"CKXPAlias"+i,new Rectangle(284,175+36*i,260,18),x,y,"Ingame/BF2OECKXP/editor/alias1",0xffffff,100);
     hud.Append("hudBuilder.setNodeShowVariable DemoRecInterfaceShow\n");
     Picture(hud,"CKXPSideAlias"+(i+1),new Rectangle(116,132+51*i,132,16),x,y,"Ingame/BF2OECKXP/editor/alias1s",0xffffff,100);
     hud.Append("hudBuilder.setNodeShowVariable DemoRecInterfaceShow\n");
    }
   }
   RewardHud(hud,style,files);
   return panel.Insert(panel.IndexOf("Console.run __ckxp_ready",StringComparison.Ordinal),hud.ToString());
  }
 }
}
