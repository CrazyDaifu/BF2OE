// Exercises current HUD state and companion transactions in an owned installation.
using System;
using System.Collections;
using System.IO;
using System.Linq;
using System.Reflection;

class VerifyHudBackendApply {
 const BindingFlags F=BindingFlags.Public|BindingFlags.NonPublic|BindingFlags.Instance|BindingFlags.Static;
 static Assembly A;
 static int checks;
 static Type T(string name){return A.GetType("BF2Patcher."+name,true);}
 static object Member(object instance,string name){
  var field=instance.GetType().GetField(name,F);
  return field!=null?field.GetValue(instance):instance.GetType().GetProperty(name,F).GetValue(instance,null);
 }
 static object Invoke(Type type,object instance,string name,object[] args){
  try{return type.GetMethods(F).Single(m=>m.Name==name&&m.GetParameters().Length==args.Length).Invoke(instance,args);}
  catch(TargetInvocationException e){throw e.InnerException;}
 }
 static object Call(object o,string n,params object[] a){return Invoke(o.GetType(),o,n,a);}
 static object Static(string t,string n,params object[] a){return Invoke(T(t),null,n,a);}
 static void Set(object o,string n,object v){o.GetType().GetProperty(n,F).SetValue(o,v,null);}
 static void Check(bool value,string label){
  if(!value)throw new Exception(label);
  checks++;Console.WriteLine("PASS "+label);
 }
 static object Inspect(object engine,string exe){return Call(engine,"InspectFile",exe);}
 static int Mode(object inspection){return (int)Member(Member(inspection,"Config"),"HudWidescreenMode");}
 static bool Pending(object inspection,int mode){return (bool)Static("HudBackendResources","Pending",Member(inspection,"Snapshot"),mode);}
 static object Apply(object engine,string exe,int mode){
  var inspection=Inspect(engine,exe);var settings=Member(inspection,"Config");
  Set(settings,"AiEnhancementEnabled",false);Set(settings,"AiAsyncEnabled",false);
  Set(settings,"HudWidescreenMode",mode);
  return Call(engine,"ChangeFileSettings",exe,settings,Member(inspection,"SHA256"));
 }
 static byte[] Resource(string name){
  using(var input=A.GetManifestResourceStream(name))using(var output=new MemoryStream()){
   input.CopyTo(output);return output.ToArray();
  }
 }
 static int RawOffset(byte[] image,int rva){
  int pe=BitConverter.ToInt32(image,0x3c);
  int sections=BitConverter.ToUInt16(image,pe+6),table=pe+24+BitConverter.ToUInt16(image,pe+20);
  for(int i=0;i<sections;i++){
   int at=table+i*40,start=BitConverter.ToInt32(image,at+12);
   if(rva>=start&&rva-start<BitConverter.ToInt32(image,at+16))return BitConverter.ToInt32(image,at+20)+rva-start;
  }
  throw new InvalidDataException("HUD reference RVA is not file backed");
 }
 static void VerifyStockReferenceCalls(byte[] image,object catalog,byte[] stock){
  var retired=new[]{"hud-widescreen","hud-widescreen-reference"};
  Check(!((IEnumerable)Member(catalog,"Conditional")).Cast<object>().Any(site=>retired.Contains((string)Member(site,"Group"))),
   "retired HUD patch groups are absent");
  foreach(int rva in new[]{0x362054,0x00c519}){
   var original=stock.Skip(RawOffset(stock,rva)).Take(5);
   Check(image.Skip(RawOffset(image,rva)).Take(5).SequenceEqual(original),"native HUD reference instruction untouched "+rva.ToString("x8"));
  }
 }
 static int Main(string[] args){
  string temp=Path.GetFullPath(Path.GetTempPath());
  if(!temp.EndsWith(Path.DirectorySeparatorChar.ToString(),StringComparison.Ordinal))temp+=Path.DirectorySeparatorChar;
  string root=Path.GetFullPath(Path.Combine(temp,"hud-apply-"+Guid.NewGuid().ToString("N").Substring(0,8)));
  if(!root.StartsWith(temp,StringComparison.OrdinalIgnoreCase))throw new IOException("fixture path escaped");
  Directory.CreateDirectory(root);
  try{
   A=Assembly.LoadFile(Path.GetFullPath(args[0]));
   var catalog=Member(Static("FeatureEngine","Embedded"),"Catalog");
   var engine=Activator.CreateInstance(T("FeatureEngine"),F,null,new object[]{catalog,(Action<string>)(x=>{})},null);
   string exe=Path.Combine(root,"BF2.exe");
   string dll=Path.Combine(root,"BF2OE/bin/hud/HudCorrective.dll");
   string loader=Path.Combine(root,"BF2OE/bin/hud/HudCorrectiveLoader.exe");
   string overlay=Path.Combine(root,"BF2OE/resources/BF2OE.HudWidescreen.Shaders.zip");
   var stock=(byte[])Static("EmbeddedStock","Read");
   File.WriteAllBytes(exe,stock);
   Directory.CreateDirectory(Path.GetDirectoryName(overlay));
   File.WriteAllText(overlay,"legacy mod asset");
   var preview=Inspect(engine,exe);
   Check(!(bool)Pending(preview,0),"legacy overlay does not trigger HUD work");
   Check(Pending(preview,2),"current component files missing");
   try{Static("HudBackendResources","Private",1);throw new Exception("legacy mode accepted");}
   catch(InvalidDataException){Check(true,"old HUD mode rejected");}
   Check(Member(Apply(engine,exe,2),"AfterSHA256")!=null&&Mode(Inspect(engine,exe))==2,"enable-and-read-back-mode-2");
   Check(File.ReadAllBytes(dll).SequenceEqual(Resource("BF2OE.HudCorrective.dll"))
      &&File.ReadAllBytes(loader).SequenceEqual(Resource("BF2OE.HudCorrectiveLoader.exe")),"enable-publishes-current-HUD-pair");
   VerifyStockReferenceCalls(File.ReadAllBytes(exe),catalog,stock);
   Check(!Pending(Inspect(engine,exe),2),"current-pair-no-work-pending");
   File.Delete(loader);
   Check(Pending(Inspect(engine,exe),2),"missing-current-loader-prompts-repair");
   Apply(engine,exe,2);
   Check(File.Exists(loader),"reapply-repairs-current-loader");
   Apply(engine,exe,0);
   Check(Mode(Inspect(engine,exe))==0&&!File.Exists(dll)&&!File.Exists(loader),"disable-removes-current-HUD-pair-and-writes-mode-0");
   Check(File.ReadAllText(overlay)=="legacy mod asset"&&!Pending(Inspect(engine,exe),0),"legacy overlay remains after both HUD transactions");
   Console.WriteLine("PASS "+checks+" actual HUD Apply checks; private files only");
   return 0;
  }catch(Exception e){Console.Error.WriteLine(e);return 1;}
  finally{if(Directory.Exists(root))Directory.Delete(root,true);}
 }
}
