using System;using System.IO;using System.Text;using System.Linq;using System.Collections.Generic;using System.Text.RegularExpressions;
namespace BF2Patcher {
 internal sealed class CustomKitTextStyle {
  internal int Font=-1,Align=-1;
  internal CustomKitTextStyle Clone(){return new CustomKitTextStyle{Font=Font,Align=Align};}
 }
 internal sealed class CustomKitDecoration {
  internal string Id="",Kind="block",Name="",Text="";
  internal int X=274,Y=165,Width=180,Height=30,Color=0xffffff,Opacity=100,Font=1,Align=0;
  internal int TextColor=0xffffff,TextOpacity=100,Padding=8,Binding=0,Condition=0,ConditionSlot=3;
  internal int DurationMs=3500,IconWidth=160,IconHeight=48,AccentColor=0x88c878;
  internal bool SoundEnabled=true;
  internal CustomKitDecoration Clone(){return (CustomKitDecoration)MemberwiseClone();}
 }
 // Editor definitions are persisted in the host settings table, not the native Config.
 internal sealed class CustomKitEditorDocument {
  internal const int MaximumLength=16384,MaximumElements=32;
  internal static readonly string[] TextKeys={"title","brand","wheel","empty","help","reset"};
  internal static readonly string[] TextDefaults={"LOADOUT","BF2OE","Wheel: 3 items  |  Shift + wheel: 8","No available items in this match.","Click to apply. Changes appear on next deployment.","Restore native"};
  internal readonly List<CustomKitDecoration> Elements=new List<CustomKitDecoration>();
  internal static CustomKitDecoration DefaultNotice(){return new CustomKitDecoration{Id="unlock_notice",Kind="notice",Name="装备解锁提示",Text="",X=190,Y=24,Width=420,Height=100,Color=0x111a20,Opacity=0,TextColor=0xf2f5f2,TextOpacity=100,Padding=8,Font=1,Align=1};}
  internal CustomKitDecoration GetNotice(){return Elements.FirstOrDefault(e=>e.Kind=="notice")??DefaultNotice();}
  internal int DecorationCount{get{return Elements.Count(e=>e.Kind!="notice");}}
  internal void EnsureNotice(){if(Elements.Any(e=>e.Kind=="notice"))return;var item=DefaultNotice();while(Elements.Any(e=>System.String.Equals(e.Id,item.Id,StringComparison.OrdinalIgnoreCase)))item.Id="notice_"+Guid.NewGuid().ToString("N").Substring(0,12);Elements.Add(item);}
  readonly Dictionary<string,string> texts=new Dictionary<string,string>(StringComparer.Ordinal);
  readonly CustomKitTextStyle[] styles=Enumerable.Range(0,6).Select(i=>new CustomKitTextStyle()).ToArray();
  internal CustomKitTextStyle GetStyle(int category){CheckCategory(category);return styles[category].Clone();}
  internal void SetStyle(int category,CustomKitTextStyle value){CheckCategory(category);if(value==null||value.Font< -1||value.Font>2||value.Align< -1||value.Align>2)throw new InvalidDataException("文字样式无效。");styles[category]=value.Clone();}
  internal string GetText(string key){int i=Array.IndexOf(TextKeys,key);if(i<0)throw new InvalidDataException("未知静态文字："+key);string value;return texts.TryGetValue(key,out value)?value:TextDefaults[i];}
  internal void SetText(string key,string value){int i=Array.IndexOf(TextKeys,key);if(i<0)throw new InvalidDataException("未知静态文字："+key);if(value==null){texts.Remove(key);return;}CheckText(value,256,"文字内容");if(value==TextDefaults[i])texts.Remove(key);else texts[key]=value;}
  internal bool HasTextOverride(string key){return texts.ContainsKey(key);}
  internal CustomKitEditorDocument Clone(){return Read(Write());}
  static void CheckCategory(int category){if(category<0||category>=6)throw new ArgumentOutOfRangeException("category");}
  static void CheckText(string value,int limit,string label){if(value==null||value.Length>limit||value.Any(c=>c<32&&c!='\n'))throw new InvalidDataException(label+"无效。");try{new UTF8Encoding(false,true).GetBytes(value);}catch(EncoderFallbackException e){throw new InvalidDataException(label+"含无效 Unicode。",e);}}
  internal void Validate(){
   if(Elements.Any(e=>e==null))throw new InvalidDataException("自建元素无效。");if(DecorationCount>MaximumElements||Elements.Count(e=>e.Kind=="notice")>1)throw new InvalidDataException("最多 32 个自建元素和 1 个解锁提示。");var ids=new HashSet<string>(StringComparer.OrdinalIgnoreCase);
   foreach(var e in Elements){if(!Regex.IsMatch(e.Id??"",@"\A[A-Za-z][A-Za-z0-9_]{0,31}\z")||!ids.Add(e.Id))throw new InvalidDataException("自建元素 ID 无效或重复。");if(e.Kind!="block"&&e.Kind!="text"&&e.Kind!="card"&&e.Kind!="notice")throw new InvalidDataException("自建元素类型无效。");CheckText(e.Name,48,"元素名称");CheckText(e.Text,256,"元素文字");if(e.X<0||e.Y<0||e.Width<1||e.Height<1||e.Width>800||e.Height>600||e.X>800-e.Width||e.Y>600-e.Height||e.Color<0||e.Color>0xffffff||e.Opacity<0||e.Opacity>100||e.TextColor<0||e.TextColor>0xffffff||e.TextOpacity<0||e.TextOpacity>100||e.Font<0||e.Font>2||e.Align<0||e.Align>2||e.Padding<0||e.Padding>32||e.Binding<0||e.Binding>4||e.Condition<0||e.Condition>3||e.ConditionSlot<1||e.ConditionSlot>8)throw new InvalidDataException("自建元素属性超出范围。");if(e.Kind=="notice"&&(e.DurationMs<1000||e.DurationMs>15000||e.IconWidth<1||e.IconWidth>240||e.IconHeight<1||e.IconHeight>120||e.AccentColor<0||e.AccentColor>0xffffff||e.Binding!=0||e.Condition!=0))throw new InvalidDataException("解锁提示属性超出范围。");}
  }
  internal string Write(){
   Validate();var styleValues=new Dictionary<string,object>(StringComparer.Ordinal);for(int i=0;i<6;i++)if(styles[i].Font!= -1||styles[i].Align!= -1)styleValues[i.ToString()]=new Dictionary<string,object>{{"font",styles[i].Font},{"align",styles[i].Align}};
   if(texts.Count==0&&styleValues.Count==0&&Elements.Count==0)return "";
   var list=Elements.Select(e=>{var values=new Dictionary<string,object>{{"id",e.Id},{"kind",e.Kind},{"name",e.Name},{"x",e.X},{"y",e.Y},{"width",e.Width},{"height",e.Height},{"color",e.Color},{"opacity",e.Opacity},{"text",e.Text},{"font",e.Font},{"align",e.Align},{"textColor",e.TextColor},{"textOpacity",e.TextOpacity},{"padding",e.Padding},{"binding",e.Binding},{"condition",e.Condition},{"conditionSlot",e.ConditionSlot}};if(e.Kind=="notice"){values.Add("durationMs",e.DurationMs);values.Add("iconWidth",e.IconWidth);values.Add("iconHeight",e.IconHeight);values.Add("accentColor",e.AccentColor);values.Add("soundEnabled",e.SoundEnabled);}return (object)values;}).ToArray();
   string output=Encoding.ASCII.GetString(StrictJson.Canonical(new Dictionary<string,object>{{"schema",4},{"texts",texts.ToDictionary(p=>p.Key,p=>(object)p.Value,StringComparer.Ordinal)},{"styles",styleValues},{"elements",list}}));if(output.Length>MaximumLength)throw new InvalidDataException("编辑器定义超过保存上限。");return output;
  }
  static Dictionary<string,object> Map(object value,string label){var map=value as Dictionary<string,object>;if(map==null)throw new InvalidDataException(label+"必须为对象。");return map;}
  static void Shape(Dictionary<string,object> map,params string[] names){if(map.Count!=names.Length||names.Any(n=>!map.ContainsKey(n)))throw new InvalidDataException("编辑器定义字段不完整或包含未知字段。");}
  static int Number(Dictionary<string,object> map,string key){object value;if(!map.TryGetValue(key,out value)||!(value is int))throw new InvalidDataException("编辑器整数字段无效："+key);return (int)value;}
  static bool Boolean(Dictionary<string,object> map,string key){object value;if(!map.TryGetValue(key,out value)||!(value is bool))throw new InvalidDataException("编辑器布尔字段无效："+key);return (bool)value;}
  static string String(Dictionary<string,object> map,string key){object value;if(!map.TryGetValue(key,out value)||!(value is string))throw new InvalidDataException("编辑器文字字段无效："+key);return (string)value;}
  internal static CustomKitEditorDocument Read(string value){
   var doc=new CustomKitEditorDocument();if(value=="")return doc;if(value==null||value.Length>MaximumLength)throw new InvalidDataException("编辑器定义长度无效。");
   var root=Map(StrictJson.Parse(new UTF8Encoding(false,true).GetBytes(value),MaximumLength*3,4,true,64,2048),"编辑器定义");Shape(root,"schema","texts","styles","elements");int schema=Number(root,"schema");if(schema<1||schema>4)throw new InvalidDataException("不支持的编辑器定义版本。");
   foreach(var p in Map(root["texts"],"静态文字")){if(!(p.Value is string))throw new InvalidDataException("静态文字无效。");doc.SetText(p.Key,(string)p.Value);}
   foreach(var p in Map(root["styles"],"文字样式")){int category;if(!Int32.TryParse(p.Key,out category)||category<0||category>=6||category.ToString()!=p.Key)throw new InvalidDataException("文字类别无效。");var style=Map(p.Value,"文字样式");Shape(style,"font","align");doc.SetStyle(category,new CustomKitTextStyle{Font=Number(style,"font"),Align=Number(style,"align")});}
   var elements=root["elements"] as object[];if(elements==null)throw new InvalidDataException("自建元素必须为数组。");foreach(object item in elements){var e=Map(item,"自建元素");if(schema==1)Shape(e,"id","kind","name","x","y","width","height","color","opacity","text","font","align");else if(schema==4&&String(e,"kind")=="notice")Shape(e,"id","kind","name","x","y","width","height","color","opacity","text","font","align","textColor","textOpacity","padding","binding","condition","conditionSlot","durationMs","iconWidth","iconHeight","accentColor","soundEnabled");else if(schema==3&&String(e,"kind")=="notice")Shape(e,"id","kind","name","x","y","width","height","color","opacity","text","font","align","textColor","textOpacity","padding","binding","condition","conditionSlot","durationMs","iconWidth","iconHeight","accentColor");else Shape(e,"id","kind","name","x","y","width","height","color","opacity","text","font","align","textColor","textOpacity","padding","binding","condition","conditionSlot");var element=new CustomKitDecoration{Id=String(e,"id"),Kind=String(e,"kind"),Name=String(e,"name"),Text=String(e,"text"),X=Number(e,"x"),Y=Number(e,"y"),Width=Number(e,"width"),Height=Number(e,"height"),Color=Number(e,"color"),Opacity=Number(e,"opacity"),Font=Number(e,"font"),Align=Number(e,"align")};if(schema>=2){element.TextColor=Number(e,"textColor");element.TextOpacity=Number(e,"textOpacity");element.Padding=Number(e,"padding");element.Binding=Number(e,"binding");element.Condition=Number(e,"condition");element.ConditionSlot=Number(e,"conditionSlot");}else{if(element.Kind=="card")throw new InvalidDataException("旧版编辑器不支持信息卡片。");if(element.Kind=="text"){element.TextColor=element.Color;element.TextOpacity=element.Opacity;}}if(element.Kind=="notice"){if(schema<3)throw new InvalidDataException("旧版定义不支持解锁提示。");element.DurationMs=Number(e,"durationMs");element.IconWidth=Number(e,"iconWidth");element.IconHeight=Number(e,"iconHeight");element.AccentColor=Number(e,"accentColor");if(schema>=4)element.SoundEnabled=Boolean(e,"soundEnabled");}doc.Elements.Add(element);}
   doc.Validate();return doc;
  }
  internal static bool IsValid(string value){try{Read(value);return true;}catch(InvalidDataException){return false;}catch(EncoderFallbackException){return false;}}
 }
}
