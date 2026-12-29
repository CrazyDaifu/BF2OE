using System;using System.IO;using System.Text;using System.Linq;using System.Collections.Generic;using System.IO.Compression;using System.Drawing;using System.Drawing.Imaging;using System.Drawing.Text;using System.Drawing.Drawing2D;using System.Globalization;using System.Text.RegularExpressions;
namespace BF2Patcher {
 internal static partial class CustomKitEditorPack {
  internal const int NoticeFadeInMs=180,NoticeFadeOutMs=240;
  internal static int NoticeEnvelope(int elapsed,int duration){if(elapsed<0||elapsed>=duration)return 0;int unit=elapsed<NoticeFadeInMs?elapsed*1000/NoticeFadeInMs:duration-elapsed<NoticeFadeOutMs?(duration-elapsed)*1000/NoticeFadeOutMs:1000;return (unit*unit*(3000-2*unit)+500000)/1000000;}
  // Keep this integer timeline identical to custom_kit_p349/unlock_notice_motion.hpp.
  // The icon alone grows, overshoots once, then settles; text and plate never move.
  internal const int NoticeMotionEndMs=420;
  internal struct NoticeMotion {internal int Scale,X,Y;internal NoticeMotion(int scale,int x,int y){Scale=scale;X=x;Y=y;}}
  static readonly int[] NoticeMotionTimes={180,210,250,290,330,370,420};
  static readonly int[] NoticeMotionX={0,3,-3,2,-1,1,0},NoticeMotionY={0,-1,1,0,0,0,0};
  static int NoticeEase(int value){return (value*value*(3000-2*value)+500000)/1000000;}
  static int NoticeLerp(int a,int b,int unit){int value=(b-a)*unit;return a+(value>=0?(value+500)/1000:-((-value+500)/1000));}
  internal static NoticeMotion NoticePose(int elapsed){
   if(elapsed<0)elapsed=0;int scale=elapsed<200?NoticeLerp(480,1120,NoticeEase(elapsed*1000/200)):elapsed<320?NoticeLerp(1120,1000,NoticeEase((elapsed-200)*1000/120)):1000;
   int x=0,y=0;for(int i=0;i<NoticeMotionTimes.Length-1;i++)if(elapsed>=NoticeMotionTimes[i]&&elapsed<NoticeMotionTimes[i+1]){int unit=NoticeEase((elapsed-NoticeMotionTimes[i])*1000/(NoticeMotionTimes[i+1]-NoticeMotionTimes[i]));x=NoticeLerp(NoticeMotionX[i],NoticeMotionX[i+1],unit);y=NoticeLerp(NoticeMotionY[i],NoticeMotionY[i+1],unit);break;}
   return new NoticeMotion(scale,x,y);
  }
  internal static int NoticeMotionStrength(CustomKitDecoration element,Rectangle rect){int marginX=Math.Min(rect.X-element.X,element.X+element.Width-rect.Right),marginY=Math.Min(rect.Y-Math.Max(element.Y,NoticeNameRectangle(element).Bottom+1),element.Y+element.Height-rect.Bottom),padX=(rect.Width*120+1999)/2000+3,padY=(rect.Height*120+1999)/2000+1;return Math.Max(0,Math.Min(1000,Math.Min(marginX*1000/padX,marginY*1000/padY)));}
  internal static Rectangle NoticeAnimatedIconRectangle(CustomKitDecoration element,int elapsed){var rect=NoticeIconRectangle(element);var pose=NoticePose(elapsed);int strength=NoticeMotionStrength(element,rect);pose.Scale=1000+(pose.Scale-1000)*strength/1000;pose.X=pose.X*strength/1000;pose.Y=pose.Y*strength/1000;int width=Math.Max(1,(rect.Width*pose.Scale+500)/1000),height=Math.Max(1,(rect.Height*pose.Scale+500)/1000);return new Rectangle(rect.X+(rect.Width-width)/2+pose.X,rect.Y+(rect.Height-height)/2+pose.Y,width,height);}
  internal static readonly byte[] MarkerMagic=Encoding.ASCII.GetBytes("BF2OECKEDITOR1\0\0");
  internal const int MarkerBytes=64,MaximumPackBytes=32*1024*1024;
  static readonly string[] StaticNodes={"CKXPTitle","CKXPVersion","CKXPWheelHint","CKXPEmpty","CKXPHelp","CKXPResetLabel"};
  static readonly string[] Fonts={"Fonts/scoreboardFont_8.dif","Fonts/hudFontLocalBold_9.dif","Fonts/dynamicText_13.dif"};
  // Dynamic values must use the language-aware small font. Static user text
  // is rasterized separately and keeps the existing 12/16/20 pixel sizes.
  static string DynamicFont(int font){return "Fonts/hudFontLocalBold_9.dif";}
  static readonly int[] RasterSizes={12,16,20};
  internal static int FontPixels(int font){return RasterSizes[font<0?1:font];}
  // Layout is expressed in the 800 x 600 editor document, before panel offsets.
  // Card parts share these rectangles with the preview and keep one logical owner.
  internal static Rectangle ContentRectangle(CustomKitDecoration element){int padding=element.Kind=="card"||element.Kind=="notice"?Math.Min(element.Padding,Math.Max(0,(Math.Min(element.Width,element.Height)-1)/2)):0;return new Rectangle(element.X+padding,element.Y+padding,element.Width-padding*2,element.Height-padding*2);}
  internal static Rectangle NoticeCaptionRectangle(CustomKitDecoration element){var inner=ContentRectangle(element);return new Rectangle(inner.X,inner.Y,inner.Width,String.IsNullOrEmpty(element.Text)?1:Math.Min(FontPixels(element.Font)+6,inner.Height));}
  internal static Rectangle NoticeNameRectangle(CustomKitDecoration element){var inner=ContentRectangle(element);int top=String.IsNullOrEmpty(element.Text)?inner.Y:Math.Min(inner.Bottom-1,NoticeCaptionRectangle(element).Bottom+2);return new Rectangle(inner.X,top,inner.Width,Math.Max(1,Math.Min(21,inner.Bottom-top)));}
  internal static Rectangle NoticeIconRectangle(CustomKitDecoration element){var inner=ContentRectangle(element);var name=NoticeNameRectangle(element);int top=Math.Min(inner.Bottom-1,name.Bottom+8),available=Math.Max(1,inner.Bottom-top),fit=Math.Min(1000,Math.Min(inner.Width*1000/element.IconWidth,available*1000/element.IconHeight)),width=Math.Max(1,element.IconWidth*fit/1000),height=Math.Max(1,element.IconHeight*fit/1000);return new Rectangle(inner.X+(inner.Width-width)/2,top+(available-height)/2,width,height);}
  internal static Rectangle CaptionRectangle(CustomKitDecoration element){var content=ContentRectangle(element);if(element.Binding==0)return content;int height=Math.Min(FontPixels(element.Font)+6,Math.Max(1,content.Height/2));return new Rectangle(content.X,content.Y,content.Width,height);}
  internal static Rectangle ValueRectangle(CustomKitDecoration element){var content=ContentRectangle(element);if(element.Binding==0)return new Rectangle(content.X,content.Bottom-1,content.Width,1);var caption=CaptionRectangle(element);int top=Math.Min(content.Bottom-1,caption.Bottom+Math.Min(3,Math.Max(0,content.Height-caption.Height-1)));return new Rectangle(content.X,top,content.Width,content.Bottom-top);}
  internal static string RuleCommand(CustomKitDecoration element){int kind=element.Kind=="block"?0:element.Kind=="text"?1:2;return "__ckxp_rule_"+element.Binding+"_"+element.Condition+"_"+element.ConditionSlot+"_"+kind+"_"+element.Id;}
  internal static uint Fnv(byte[] bytes,int zeroAt){uint hash=2166136261;for(int i=0;i<bytes.Length;i++)hash=unchecked((hash^(i>=zeroAt&&i<zeroAt+4?(byte)0:bytes[i]))*16777619);return hash;}
  static byte[] Read(ZipArchiveEntry entry){if(entry==null)throw new InvalidDataException("内置界面资源不完整。");using(var input=entry.Open())using(var output=new MemoryStream()){input.CopyTo(output);return output.ToArray();}}
  static void Put(byte[] bytes,int offset,uint value){Buffer.BlockCopy(BitConverter.GetBytes(value),0,bytes,offset,4);}
  static int Category(string name){if(name=="CKXPTitle"||name=="CKXPVersion"||name=="CKXPMessage")return 0;if(name.StartsWith("CKXPSlotTitle",StringComparison.Ordinal)||name.StartsWith("CKXPSlotValue",StringComparison.Ordinal))return 1;if(name.StartsWith("CKXPRow",StringComparison.Ordinal))return 2;if(name.StartsWith("CKXPMeta",StringComparison.Ordinal))return 3;if(name=="CKXPStatus"||name=="CKXPWheelHint"||name=="CKXPEmpty"||name=="CKXPHelp")return 4;return 5;}
  // BF2 con text is kept ASCII. User text is a white RGBA mask, tinted by the
  // outer node just like existing text. This avoids con encoding and DIF glyph limits.
  internal static byte[] TextTexture(string text,int width,int height,int font,int align,bool compact=false){
   int textureWidth=1,textureHeight=1;while(textureWidth<width)textureWidth*=2;while(textureHeight<height)textureHeight*=2;
   using(var bitmap=new Bitmap(textureWidth,textureHeight,PixelFormat.Format32bppArgb)){
    using(var graphics=Graphics.FromImage(bitmap))using(var typeface=new Font("Microsoft YaHei",FontPixels(font),FontStyle.Regular,GraphicsUnit.Pixel))using(var brush=new SolidBrush(Color.White))using(var format=new StringFormat(StringFormat.GenericTypographic)){
     graphics.Clear(Color.Transparent);graphics.TextRenderingHint=TextRenderingHint.AntiAliasGridFit;graphics.CompositingMode=CompositingMode.SourceOver;
     graphics.ScaleTransform(textureWidth/(float)width,textureHeight/(float)height);
     format.Alignment=align==1?StringAlignment.Center:align==2?StringAlignment.Far:StringAlignment.Near;format.LineAlignment=StringAlignment.Near;format.FormatFlags=StringFormatFlags.NoClip;
     if(compact){format.FormatFlags=StringFormatFlags.NoWrap;format.Trimming=StringTrimming.EllipsisCharacter;format.LineAlignment=StringAlignment.Center;}
     graphics.DrawString(text,typeface,brush,new RectangleF(0,0,width,height),format);
    }
    var bytes=new byte[128+textureWidth*textureHeight*4];Put(bytes,0,0x20534444);Put(bytes,4,124);Put(bytes,8,0x100f);Put(bytes,12,(uint)textureHeight);Put(bytes,16,(uint)textureWidth);Put(bytes,20,(uint)(textureWidth*4));Put(bytes,76,32);Put(bytes,80,0x41);Put(bytes,88,32);Put(bytes,92,0x00ff0000);Put(bytes,96,0x0000ff00);Put(bytes,100,0x000000ff);Put(bytes,104,0xff000000);Put(bytes,108,0x1000);
    var locked=bitmap.LockBits(new Rectangle(0,0,textureWidth,textureHeight),ImageLockMode.ReadOnly,PixelFormat.Format32bppArgb);try{for(int y=0;y<textureHeight;y++)System.Runtime.InteropServices.Marshal.Copy(IntPtr.Add(locked.Scan0,y*locked.Stride),bytes,128+y*textureWidth*4,textureWidth*4);}finally{bitmap.UnlockBits(locked);}for(int p=128;p<bytes.Length;p+=4)bytes[p]=bytes[p+1]=bytes[p+2]=255;return bytes;
   }
  }
  static int OriginalAlign(string block){var m=Regex.Match(block,@"setTextNodeStyle\s+\S+\s+(\d+)");int value=m.Success?Int32.Parse(m.Groups[1].Value):2;return value==0?1:value==1?2:0;}
  static string Number(double value){return value.ToString("0.####",CultureInfo.InvariantCulture);}
  static string ColorLine(int rgb,int opacity){return "hudBuilder.setNodeColor "+Number(((rgb>>16)&255)/255.0)+" "+Number(((rgb>>8)&255)/255.0)+" "+Number((rgb&255)/255.0)+" "+Number(opacity/100.0)+"\n";}
  static void Picture(StringBuilder target,string node,Rectangle rectangle,int offsetX,int offsetY,string texture,int color,int opacity,string parent="CKXPPanel"){target.Append("hudBuilder.createPictureNode ").Append(parent).Append(' ').Append(node).Append(' ').Append(rectangle.X+offsetX).Append(' ').Append(rectangle.Y+offsetY).Append(' ').Append(rectangle.Width).Append(' ').Append(rectangle.Height).Append('\n').Append("hudBuilder.setPictureNodeTexture ").Append(texture).Append('\n').Append(ColorLine(color,opacity));}
  static void UserText(StringBuilder target,string node,Rectangle rectangle,int offsetX,int offsetY,string texture,string text,int font,int align,int color,int opacity,Dictionary<string,byte[]> replacements,string parent="CKXPPanel"){replacements["HUD/Texture/"+texture+".dds"]=TextTexture(text,rectangle.Width,rectangle.Height,font,align);Picture(target,node,rectangle,offsetX,offsetY,texture,color,opacity,parent);}
  static void DynamicText(StringBuilder target,string node,Rectangle rectangle,int offsetX,int offsetY,int font,int align,int color,int opacity,string parent="CKXPPanel"){target.Append("hudBuilder.createTextNode ").Append(parent).Append(' ').Append(node).Append(' ').Append(rectangle.X+offsetX).Append(' ').Append(rectangle.Y+offsetY).Append(' ').Append(rectangle.Width).Append(' ').Append(rectangle.Height).Append('\n').Append("hudBuilder.setTextNodeStyle ").Append(DynamicFont(font)).Append(' ').Append(align==0?2:align==1?0:1).Append('\n').Append("hudBuilder.setTextNodeString \"-\"\n").Append(ColorLine(color,opacity));}
  static string RewritePanel(string source,CustomKitEditorDocument document,Settings settings,Dictionary<string,byte[]> replacements){
   source=source.Replace("\r\n","\n");var rx=new Regex(@"(?m)^hudBuilder\.createTextNode CKXPPanel (\S+) (\d+) (\d+) (\d+) (\d+)\n(?:(?!hudBuilder\.create|Console\.run).*(?:\n|$))*");
   source=Regex.Replace(source,@"(CKXPPick\d 274 \d+) 398 33\nhudBuilder.setButtonNodeMouseArea 0 0 398 33","$1 368 33\nhudBuilder.setButtonNodeMouseArea 0 0 368 33");
   source=Regex.Replace(source,@"(CKXPIcon\d 550 \d+) 120 32","$1 90 32");
   source=source.Replace("CKXPStatus 274 135 410 20","CKXPStatus 274 131 212 18")
                .Replace("CKXPWheelHint 274 151 410 18","CKXPWheelHint 490 131 194 18")
                .Replace("Wheel: 3 items  |  Shift + wheel: 8","Wheel 3  /  Shift + wheel 8");
   source=rx.Replace(source,match=>{
    string node=match.Groups[1].Value;int category=Category(node);var style=document.GetStyle(category);int staticIndex=Array.IndexOf(StaticNodes,node);
    if(staticIndex>=0&&(document.HasTextOverride(CustomKitEditorDocument.TextKeys[staticIndex])||style.Font>=0||style.Align>=0)){
     int width=Int32.Parse(match.Groups[4].Value),height=Int32.Parse(match.Groups[5].Value);string texture="static_"+staticIndex;int font=style.Font>=0?style.Font:match.Value.Contains("scoreboardFont_8")?0:1,align=style.Align>=0?style.Align:OriginalAlign(match.Value);
     replacements["HUD/Texture/Ingame/BF2OECKXP/editor/"+texture+".dds"]=TextTexture(document.GetText(CustomKitEditorDocument.TextKeys[staticIndex]),width,height,font,align);
     string suffix=Regex.Replace(match.Value,@"(?m)^hudBuilder\.(?:createTextNode|setTextNodeStyle|setTextNodeString)[^\n]*\n?","");return "hudBuilder.createPictureNode CKXPPanel "+node+" "+match.Groups[2].Value+" "+match.Groups[3].Value+" "+width+" "+height+"\nhudBuilder.setPictureNodeTexture Ingame/BF2OECKXP/editor/"+texture+"\n"+suffix;
    }
    if(style.Font<0&&style.Align<0)return match.Value;return Regex.Replace(match.Value,@"hudBuilder.setTextNodeStyle (\S+) (\d+)",m=>"hudBuilder.setTextNodeStyle "+(style.Font>=0?DynamicFont(style.Font):m.Groups[1].Value)+" "+(style.Align<0?m.Groups[2].Value:style.Align==0?"2":style.Align==1?"0":"1"));
   });
   var blocks=new StringBuilder();var texts=new StringBuilder();var rules=new StringBuilder("Console.run __ckxp_rule_clear\n");foreach(var element in document.Elements.Where(e=>e.Kind!="notice")){
    string node="CKXPU_"+element.Id;var rectangle=new Rectangle(element.X,element.Y,element.Width,element.Height);int offsetX=settings.CustomKitPanelOffsetX,offsetY=settings.CustomKitPanelOffsetY;
    if(element.Kind=="block"||element.Kind=="card")Picture(blocks,node,rectangle,offsetX,offsetY,"Ingame/BF2OECKXP/panel",element.Color,element.Opacity);
    if(element.Kind=="text"){
     if(element.Binding==0)UserText(texts,node,rectangle,offsetX,offsetY,"Ingame/BF2OECKXP/editor/user_"+element.Id,element.Text,element.Font,element.Align,element.TextColor,element.TextOpacity,replacements);
     else DynamicText(texts,node,rectangle,offsetX,offsetY,element.Font,element.Align,element.TextColor,element.TextOpacity);
    }else if(element.Kind=="card"){
     UserText(texts,"CKXPC_"+element.Id,CaptionRectangle(element),offsetX,offsetY,"Ingame/BF2OECKXP/editor/caption_"+element.Id,element.Text,element.Font,element.Align,element.TextColor,element.TextOpacity,replacements);
     if(element.Binding==0)UserText(texts,"CKXPV_"+element.Id,ValueRectangle(element),offsetX,offsetY,"Ingame/BF2OECKXP/editor/value_"+element.Id,"",element.Font,element.Align,element.TextColor,element.TextOpacity,replacements);
     else DynamicText(texts,"CKXPV_"+element.Id,ValueRectangle(element),offsetX,offsetY,element.Font,element.Align,element.TextColor,element.TextOpacity);
    }
    rules.Append("Console.run ").Append(RuleCommand(element)).Append('\n');
   }
   // Decorative blocks sit above the panel background and below functional art.
   // Text is foreground art. Neither kind introduces a button, mouse area or command.
   int header=source.IndexOf("hudBuilder.createPictureNode CKXPPanel CKXPHeader ",StringComparison.Ordinal);if(header<0)throw new InvalidDataException("界面源缺少标题背景节点。");source=source.Insert(header,blocks.ToString());int ready=source.IndexOf("Console.run __ckxp_ready",StringComparison.Ordinal);if(ready<0)throw new InvalidDataException("界面源缺少完成标记。");return source.Insert(ready,texts.ToString()+LockedNodes(source,settings,replacements)+rules.ToString()+NoticeNodes(document.GetNotice(),replacements));
  }
  static string LockedNodes(string source,Settings settings,Dictionary<string,byte[]> replacements){
   // Share one rasterized Chinese label across rows. Con stays ASCII and the
   // weapon's complete hudName/localization key remains its own TextNode.
   const int width=54,height=15;const string texture="Ingame/BF2OECKXP/editor/locked_state";
   replacements["HUD/Texture/"+texture+".dds"]=TextTexture("未解锁",width,height,0,1);var output=new StringBuilder();
   for(int i=0;i<8;i++){
    var match=Regex.Match(source,@"(?m)^hudBuilder\.createPictureNode CKXPPanel CKXPIcon"+i+@" (\d+) (\d+) (\d+) (\d+)\s*$");if(!match.Success)throw new InvalidDataException("界面源缺少装备图标节点。");
    int x=Int32.Parse(match.Groups[1].Value),y=Int32.Parse(match.Groups[2].Value),w=Int32.Parse(match.Groups[3].Value),h=Int32.Parse(match.Groups[4].Value);var rectangle=new Rectangle(x+w-width-3,y+h-height-2,width,height);
    Picture(output,"CKXPLockBack"+i,rectangle,settings.CustomKitPanelOffsetX,settings.CustomKitPanelOffsetY,"Ingame/BF2OECKXP/panel",0x101820,100);output.Append("hudBuilder.setNodeShowVariable DemoRecInterfaceShow\n");
    Picture(output,"CKXPLocked"+i,rectangle,settings.CustomKitPanelOffsetX,settings.CustomKitPanelOffsetY,texture,0xd9e0e6,100);output.Append("hudBuilder.setNodeShowVariable DemoRecInterfaceShow\n");
   }
   return output.ToString();
  }
  static string NoticeNodes(CustomKitDecoration element,Dictionary<string,byte[]> replacements){
   // setNodePos requires Bf2TransformNode; SplitNode only groups children.
   // Start outside the 800x600 HUD and move the whole component on unlock.
   const string parent="CKXPUnlockRoot";var output=new StringBuilder("hudBuilder.createTransformNode TopLayerHud "+parent+" 1600 1200 800 600\nhudBuilder.setNodeShowVariable ShowIngameHud\n");
   Picture(output,"CKXPUnlockBG",new Rectangle(element.X,element.Y,element.Width,element.Height),0,0,"Ingame/BF2OECKXP/panel",element.Color,element.Opacity,parent);
   Picture(output,"CKXPUnlockAccent",new Rectangle(element.X,element.Y,Math.Min(3,element.Width),element.Height),0,0,"Ingame/BF2OECKXP/panel",element.AccentColor,element.Opacity,parent);
   UserText(output,"CKXPUnlockCaption",NoticeCaptionRectangle(element),0,0,"Ingame/BF2OECKXP/editor/unlock_caption",element.Text,element.Font,element.Align,element.TextColor,element.TextOpacity,replacements,parent);
   DynamicText(output,"CKXPUnlockName",NoticeNameRectangle(element),0,0,1,element.Align,element.TextColor,element.TextOpacity,parent);
   Picture(output,"CKXPUnlockIcon",NoticeIconRectangle(element),0,0,"Ingame/BF2OECKXP/panel",0xffffff,100,parent);
   var icon=NoticeIconRectangle(element);output.Append("Console.run __ckxp_notice_motion_").Append(icon.X).Append('_').Append(icon.Y).Append('_').Append(icon.Width).Append('_').Append(icon.Height).Append('_').Append(NoticeMotionStrength(element,icon)).Append('\n');
   output.Append("Console.run __ckxp_notice_").Append(element.DurationMs).Append('_').Append(element.Color).Append('_').Append(element.Opacity).Append('_').Append(element.AccentColor).Append('_').Append(element.TextColor).Append('_').Append(element.TextOpacity).Append('_').Append(element.SoundEnabled?1:0).Append('\n');return output.ToString();
  }
  static byte[] RuntimeRules(){using(var input=typeof(CustomKitEditorPack).Assembly.GetManifestResourceStream("bf2oe-progression-runner")){if(input==null)throw new InvalidDataException("内置 Python 规则运行器缺失。");using(var output=new MemoryStream()){input.CopyTo(output);return output.ToArray();}}}
  static string AccessNotice(CustomKitDecoration style,Dictionary<string,byte[]> replacements){
   const string root="CKXPAccessNotice";
   var hud=new StringBuilder("hudBuilder.createTransformNode TopLayerHud CKXPAccessNotice 1600 1200 800 600\nhudBuilder.setNodeShowVariable ShowIngameHud\n");
   // Share the color scheme and anchor. Keep the access strip outside an
   // equipment notification, including when the latter sits at the bottom.
   int width=Math.Min(640,Math.Max(356,style.Width));
   int x=Math.Max(0,Math.Min(800-width,style.X+(style.Width-width)/2));
   int y=style.Y+style.Height+4;
   if(y>568)y=Math.Max(0,style.Y-36);
   Picture(hud,"CKXPAccessBackground",new Rectangle(x,y,width,32),0,0,"Ingame/BF2OECKXP/panel",style.Color,Math.Max(65,style.Opacity),root);
   Picture(hud,"CKXPAccessAccent",new Rectangle(x,y,3,32),0,0,"Ingame/BF2OECKXP/panel",style.AccentColor,100,root);
   UserText(hud,"CKXPAccessText",new Rectangle(x+6,y+4,width-12,24),0,0,"Ingame/BF2OECKXP/editor/access_notice","配装界面已解锁   ·   LOADOUT UNLOCKED",1,1,style.TextColor,100,replacements,root);
   return hud.Append("Console.run __ckxp_access\n").ToString();
  }
  internal static byte[] Prepare(byte[] original,Settings settings){
   var document=CustomKitEditorDocument.Read(settings.CustomKitEditorDocument);string layout=document.Write();var policy=CustomKitUnlockDocument.Read(settings.CustomKitUnlockRules);string unlock=policy.Write();var selected=policy.EffectivePythonRules();var access=selected.FirstOrDefault(r=>r.Kind=="access");var effective=selected.Where(r=>r.Kind!="access").ToList();var unlockRule=effective.FirstOrDefault(r=>r.Kind=="unlock");var travelerRule=effective.FirstOrDefault(r=>r.Kind=="traveler");int unlockStep=unlockRule==null?5:unlockRule.KillsPerLevel,travelerStep=travelerRule==null?2:travelerRule.KillsPerLevel,kind=unlockRule!=null&&travelerRule!=null?2:travelerRule!=null?1:0;bool enabled=effective.Count>0;
   byte[] identity;var replacements=new Dictionary<string,byte[]>(StringComparer.Ordinal);using(var input=new ZipArchive(new MemoryStream(original,false),ZipArchiveMode.Read)){
    identity=Read(input.GetEntry("BF2OECKXP/meta/native.identity"));if(identity.Length!=16)throw new InvalidDataException("内置界面身份长度无效。");string panel=Encoding.UTF8.GetString(Read(input.GetEntry("BF2OECKXP/ui/layout/panel.con")));panel=BrowserLayout(RewritePanel(panel,document,settings,replacements),settings,document.GetNotice(),policy,replacements);if(layout!="")replacements["BF2OECKXP/meta/editor-document.json"]=Encoding.ASCII.GetBytes(layout);string newline=panel.Contains("\r\n")?"\r\n":"\n";var declarations=new StringBuilder();if(access!=null)declarations.Append(AccessNotice(document.GetNotice(),replacements).Replace("\n",newline));declarations.Append("Console.run __ckxp_progress_").Append(enabled?1:0).Append('_').Append(unlockStep).Append('_').Append(kind).Append('_').Append(travelerStep).Append(newline);replacements["BF2OECKXP/rules/progression_custom.py"]=new UTF8Encoding(false,true).GetBytes(access!=null?access.Script:effective.Count==0?CustomKitProgression.DefaultScript:effective[0].Script);replacements["BF2OECKXP/rules/progression_unlock.py"]=new UTF8Encoding(false,true).GetBytes(unlockRule==null?CustomKitProgression.DefaultScript:unlockRule.Script);replacements["BF2OECKXP/rules/progression_traveler.py"]=new UTF8Encoding(false,true).GetBytes(travelerRule==null?CustomKitProgression.TravelerScript:travelerRule.Script);declarations.Append("Console.run __ckxp_unlock_begin_").Append(policy.Rules.Count).Append(newline);foreach(var rule in policy.Rules)declarations.Append("Console.run __ckxp_unlock_").Append(CustomKitUnlockDocument.EffectiveMask(rule)).Append('_').Append(rule.Equipment).Append(newline);int ready=panel.IndexOf("Console.run __ckxp_ready",StringComparison.Ordinal);if(ready<0)throw new InvalidDataException("界面源缺少完成标记。");replacements["BF2OECKXP/ui/layout/panel.con"]=Encoding.ASCII.GetBytes(panel.Insert(ready,declarations.ToString()));
    replacements["BF2OECKXP/rules/progression_runner.py"]=RuntimeRules();
    var configuration=new StringBuilder("enabled = "+(enabled?"True":"False")+"\nkills_per_level = "+unlockStep.ToString(CultureInfo.InvariantCulture)+"\ntraveler_kills_per_level = "+travelerStep.ToString(CultureInfo.InvariantCulture)+"\nrule_mode = '"+(kind==2?"combined":kind==1?"traveler":"unlock")+"'\neffective_rules = [\n");foreach(var rule in effective)configuration.Append("    {'id': '").Append(rule.Id).Append("', 'kind': '").Append(rule.Kind).Append("', 'kills_per_level': ").Append(rule.KillsPerLevel.ToString(CultureInfo.InvariantCulture)).Append("},\n");configuration.Append("]\n");
   if(access!=null){
    bool time,kills,both,notice;
    int flags=CustomKitRulePresets.ReadAccess(access.Script,out time,out kills,out both,out notice)?
        ((time?1:0)|(kills?2:0)|(both?4:0)):0;
    configuration.AppendFormat(CultureInfo.InvariantCulture,"access_minutes = {0}\naccess_kills = {1}\naccess_display = {2}\naccess_duration_ms = {3}\n",access.Minutes,access.KillsPerLevel,flags,document.GetNotice().DurationMs);
   }
   replacements["BF2OECKXP/rules/progression_config.py"]=Encoding.ASCII.GetBytes(configuration.ToString());
    if(unlock!="")replacements["BF2OECKXP/meta/unlock-rules.json"]=Encoding.ASCII.GetBytes(unlock);
    using(var memory=new MemoryStream()){
     using(var output=new ZipArchive(memory,ZipArchiveMode.Create,true)){
      foreach(var entry in input.Entries){byte[] bytes;bool replaced=replacements.TryGetValue(entry.FullName,out bytes);if(!replaced)bytes=Read(entry);var next=output.CreateEntry(entry.FullName,CompressionLevel.Optimal);next.LastWriteTime=entry.LastWriteTime;using(var stream=next.Open())stream.Write(bytes,0,bytes.Length);if(replaced)replacements.Remove(entry.FullName);}
      foreach(var item in replacements.OrderBy(p=>p.Key,StringComparer.Ordinal)){var next=output.CreateEntry(item.Key,CompressionLevel.Optimal);next.LastWriteTime=new DateTimeOffset(2026,10,13,0,0,0,TimeSpan.Zero);using(var stream=next.Open())stream.Write(item.Value,0,item.Value.Length);}
     }
     return Stamp(memory.ToArray(),identity,Fnv(original,-4));
    }
   }
  }
  internal static byte[] Stamp(byte[] zip,byte[] identity,uint baselineFnv){
   if(identity==null||identity.Length!=16||zip==null||zip.Length<22||zip.Length>MaximumPackBytes-MarkerBytes)throw new InvalidDataException("界面包大小或身份无效。");int end=zip.Length-22;if(BitConverter.ToUInt32(zip,end)!=0x06054b50||BitConverter.ToUInt16(zip,end+20)!=0)throw new InvalidDataException("界面包 ZIP 尾部无效。");var result=new byte[zip.Length+MarkerBytes];Buffer.BlockCopy(zip,0,result,0,zip.Length);result[end+20]=MarkerBytes;int marker=zip.Length;Buffer.BlockCopy(MarkerMagic,0,result,marker,16);Buffer.BlockCopy(identity,0,result,marker+16,16);Put(result,marker+32,(uint)result.Length);Put(result,marker+36,1);Put(result,marker+44,baselineFnv);Put(result,marker+40,Fnv(result,marker+40));return result;
  }
  // Match the native owned-pack footer contract before migrating or retiring a
  // personalized package. Arbitrary same-name ZIPs keep the existing refusal.
  internal static bool IsOwnedPersonalized(byte[] zip,byte[] original){
   if(original==null)return false;
   byte[] identity;using(var input=new ZipArchive(new MemoryStream(original,false),ZipArchiveMode.Read))identity=Read(input.GetEntry("BF2OECKXP/meta/native.identity"));
   return IsOwnedPersonalized(zip,identity,Fnv(original,-4));
  }
  internal static bool IsKnownPriorPersonalized(byte[] zip){return IsOwnedPersonalized(zip,Encoding.ASCII.GetBytes("BF2OE.CKXP.P1.01"),1877813446u);}
  internal static bool IsOwnedPersonalized(byte[] zip,byte[] identity,uint baselineFnv){
   if(zip==null||zip.Length<86||zip.Length>MaximumPackBytes||identity==null||identity.Length!=16)return false;
   int end=zip.Length-86,marker=end+22;
   if(BitConverter.ToUInt32(zip,end)!=0x06054b50||BitConverter.ToUInt16(zip,end+4)!=0||BitConverter.ToUInt16(zip,end+6)!=0||BitConverter.ToUInt16(zip,end+20)!=MarkerBytes)return false;
   int entries=BitConverter.ToUInt16(zip,end+8);if(entries==0||entries!=BitConverter.ToUInt16(zip,end+10))return false;
   uint directoryAt=BitConverter.ToUInt32(zip,end+16),directoryBytes=BitConverter.ToUInt32(zip,end+12);
   if(directoryAt>(uint)end||directoryBytes!=(uint)end-directoryAt)return false;

   for(int i=0;i<16;i++)if(zip[marker+i]!=MarkerMagic[i]||zip[marker+16+i]!=identity[i])return false;
   if(BitConverter.ToUInt32(zip,marker+32)!=(uint)zip.Length||BitConverter.ToUInt32(zip,marker+36)!=1||BitConverter.ToUInt32(zip,marker+40)!=Fnv(zip,marker+40)||BitConverter.ToUInt32(zip,marker+44)!=baselineFnv)return false;
   for(int i=48;i<64;i++)if(zip[marker+i]!=0)return false;
   return true;
  }
 }
}
