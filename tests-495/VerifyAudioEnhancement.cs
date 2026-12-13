// Executes production Host methods on isolated temporary Windows files only.
// Does not load an audio DLL, execute a game binary, or assert gameplay/device readiness.
using System;using System.IO;using System.Linq;using System.Collections;using System.Reflection;using System.Text;
class VerifyAudioEnhancement {
 const BindingFlags F=BindingFlags.Public|BindingFlags.NonPublic|BindingFlags.Instance|BindingFlags.Static;
 static Assembly A;static int count;static byte[][] official;static readonly string[] Names={"BF2Audio.dll","BF2OpenAL.dll","BF2OpenAL_EAXBase.dll"};
 static Type T(string n){return A.GetType("BF2Patcher."+n,true);}static object Get(object o,string n){return o.GetType().GetField(n,F).GetValue(o);}
 static object Call(object o,string n,params object[] a){try{return o.GetType().GetMethods(F).Single(m=>m.Name==n&&m.GetParameters().Length==a.Length).Invoke(o,a);}catch(TargetInvocationException e){throw e.InnerException;}}
 static object S(string t,string n,params object[] a){try{return T(t).GetMethods(F).Single(m=>m.Name==n&&m.GetParameters().Length==a.Length).Invoke(null,a);}catch(TargetInvocationException e){throw e.InnerException;}}
 static void Check(bool b,string n){if(!b)throw new Exception(n);count++;Console.WriteLine("PASS "+n);}static void Reject(Action action,string n){bool rejected=false;try{action();}catch(InvalidDataException){rejected=true;}Check(rejected,n);}
 static string P(string root,string path){return Path.Combine(root,path.Replace('/',Path.DirectorySeparatorChar));}
 static string Audio(string root,int i){return P(root,"BF2OE/bin/audio/"+Names[i]);}
 static string ReceiptPath(){return (string)T("AudioEnhancementComponents").GetField("ReceiptPath",F).GetValue(null);}
 static string Receipt(string root){return P(root,ReceiptPath());}
 static byte[][] Clone(byte[][] b){return b.Select(x=>(byte[])x.Clone()).ToArray();}
 static byte[][] Custom(){return official.Select((b,i)=>b.Concat(Encoding.ASCII.GetBytes("custom-unconfirmed-"+i)).ToArray()).ToArray();}
 static object Setup(string root,byte[][] trio){Directory.CreateDirectory(root);File.WriteAllBytes(P(root,"BF2.exe"),new byte[]{1,2,3});File.WriteAllText(P(root,"Audio.con"),"untouched audio config");File.WriteAllText(P(root,"alsoft.ini"),"hrtf = false\nvolume-adjust = -2");foreach(string name in Names)File.WriteAllText(P(root,name),"untouched root "+name);Directory.CreateDirectory(Path.GetDirectoryName(Audio(root,0)));File.WriteAllText(P(root,"BF2OE/bin/audio/alsoft.ini"),"hrtf = true\nvolume-adjust = -3");if(trio!=null){for(int i=0;i<3;i++)if(trio[i]!=null)File.WriteAllBytes(Audio(root,i),trio[i]);}return S("InstallationBinding","Read",P(root,"BF2.exe"));}
 static object Read(string path){return T("WindowsFileOps").GetMethods(F).Single(m=>m.Name=="Read"&&m.GetParameters().Length==2).Invoke(null,new object[]{path,128*1024*1024});}
 static object Capture(object b){return S("AudioEnhancementCompatibility","Capture",b);}
 static IList Plan(object b,bool on,bool repair){return (IList)S("ResourcePlanner","PlanAudioEnhancement",Capture(b),on,repair);}
 static object Commit(object b,IList requests,Action<string> fault){string root=(string)Get(b,"Root");requests.Add(Activator.CreateInstance(T("ParticipantRequest"),F,null,new object[]{"exe","BF2.exe",Read(P(root,"BF2.exe")),new byte[]{4,5,6}},null));
  Check((string)Get(requests[requests.Count-1],"Role")=="exe","audio-transaction-exe-last");var coordinator=Activator.CreateInstance(T("TransactionCoordinator"),F,null,new object[]{fault,(Action<string>)(x=>{})},null);
  var result=Call(coordinator,"Execute",b,requests,"current",new string('a',64),new string('b',64),(Action<string>)(x=>{}),null);
  if(!(bool)result.GetType().GetProperty("Success",F).GetValue(result,null)){Console.WriteLine("AUDIO_COMMIT_STATUS="+Get(result,"Status"));Console.WriteLine("AUDIO_COMMIT_JOURNAL="+Get(result,"JournalPath"));Console.WriteLine("AUDIO_COMMIT_MESSAGE="+Get(result,"Message"));}
  return result;
 }
 static bool Success(object r){return (bool)r.GetType().GetProperty("Success",F).GetValue(r,null);}
 static void Untouched(string root){Check(File.ReadAllText(P(root,"Audio.con"))=="untouched audio config"&&Names.All(n=>File.ReadAllText(P(root,n))=="untouched root "+n)&&File.ReadAllText(P(root,"alsoft.ini"))=="hrtf = false\nvolume-adjust = -2"&&File.ReadAllText(P(root,"BF2OE/bin/audio/alsoft.ini"))=="hrtf = true\nvolume-adjust = -3","root-audio-and-configuration-unchanged");}
 static int U(byte[] b,int at){return BitConverter.ToInt32(b,at);}static void W(byte[] b,int at,int value){Buffer.BlockCopy(BitConverter.GetBytes(value),0,b,at,4);}static int Align(int n,int a){return (n+a-1)/a*a;}
 static int Raw(byte[] b,int rva){int pe=U(b,60),o=pe+24,table=o+BitConverter.ToUInt16(b,pe+20);for(int i=0;i<BitConverter.ToUInt16(b,pe+6);i++){int at=table+40*i,va=U(b,at+12),size=U(b,at+16);if(rva>=va&&rva<va+size)return U(b,at+20)+rva-va;}throw new Exception("fixture RVA missing");}
 static byte[] ExtraFrontendExport(byte[] input,string extraName="fixtureExtra"){
  byte[] b=(byte[])input.Clone();int pe=U(b,60),o=pe+24,sections=BitConverter.ToUInt16(b,pe+6),table=o+BitConverter.ToUInt16(b,pe+20),at=table+sections*40;
  if(at+40>U(b,o+60))throw new Exception("fixture header has no spare section slot");
  int old=Raw(b,U(b,o+96)),fa=Raw(b,U(b,old+28)),na=Raw(b,U(b,old+32)),oa=Raw(b,U(b,old+36));Check(U(b,old+20)==2&&U(b,old+24)==2,"fixture-original-two-exports");
  int raw=Align(b.Length,U(b,o+36)),va=Align(U(b,o+56),U(b,o+32)),size=Align(81+extraName.Length,U(b,o+36));Array.Resize(ref b,raw+size);Array.Clear(b,at,40);Encoding.ASCII.GetBytes(".extra").CopyTo(b,at);W(b,at+8,size);W(b,at+12,va);W(b,at+16,size);W(b,at+20,raw);W(b,at+36,0x40000040);b[pe+6]=(byte)(sections+1);W(b,o+56,Align(va+size,U(b,o+32)));
  Buffer.BlockCopy(b,old,b,raw,40);W(b,raw+20,3);W(b,raw+24,3);W(b,raw+28,va+40);W(b,raw+32,va+52);W(b,raw+36,va+64);
  Buffer.BlockCopy(b,fa,b,raw+40,8);W(b,raw+48,U(b,fa));W(b,raw+52,va+80);Buffer.BlockCopy(b,na,b,raw+56,8);b[raw+64]=2;Buffer.BlockCopy(b,oa,b,raw+66,4);Encoding.ASCII.GetBytes(extraName+"\0").CopyTo(b,raw+80);W(b,o+96,va);W(b,o+100,81+extraName.Length);return b;
 }
 static void Compatibility(){
  S("AudioEnhancementComponents","VerifyEmbedded");official=Enumerable.Range(0,3).Select(i=>(byte[])S("AudioEnhancementComponents","Read",i)).ToArray();S("AudioEnhancementCompatibility","Check",(object)official);Check(true,"official-trio-basic-interfaces");
  S("AudioEnhancementCompatibility","Check",(object)Custom());Check(true,"unknown-hash-and-size-compatible");
  var b=Clone(official);b[0]=ExtraFrontendExport(b[0]);S("AudioEnhancementCompatibility","Check",(object)b);Check(true,"extra-frontend-export-accepted");
  b=Clone(official);b[0]=ExtraFrontendExport(b[0],new string('f',600));S("AudioEnhancementCompatibility","Check",(object)b);Check(true,"extra-long-export-does-not-impose-version-gate");
  b=Clone(official);b[1][U(b[1],60)+4]=0x64;Reject(()=>S("AudioEnhancementCompatibility","Check",(object)b),"wrong-architecture-rejected");
  b=Clone(official);byte[] name=Encoding.ASCII.GetBytes("getSoundEngine\0");int pos=Enumerable.Range(0,b[0].Length-name.Length+1).First(i=>b[0][i]==name[0]&&Enumerable.Range(1,name.Length-1).All(j=>b[0][i+j]==name[j]));b[0][pos]=(byte)'x';Reject(()=>S("AudioEnhancementCompatibility","Check",(object)b),"missing-original-frontend-interface-rejected");
  b=Clone(official);int pe=U(b[1],60),ex=Raw(b[1],U(b[1],pe+24+96)),funcs=Raw(b[1],U(b[1],ex+28));bool changed=false;for(int i=0;i<U(b[1],ex+20);i++){int code=Raw(b[1],U(b[1],funcs+4*i));int push=b[1][code]==0x6a?2:b[1][code]==0x68?5:0;if(push==0||b[1][code+push]!=0xe8)continue;b[1][code+1]=0x7f;changed=true;break;}Check(changed,"fixture-actual-proxy-ordinal-stub-found");Reject(()=>S("AudioEnhancementCompatibility","Check",(object)b),"actual-ordinal-mismatch-rejected");
  byte[] zip;using(var input=A.GetManifestResourceStream("BF2OE.AudioRedux.1.3.0.zip"))using(var output=new MemoryStream()){input.CopyTo(output);zip=output.ToArray();}zip[zip.Length-1]^=1;Reject(()=>S("AudioEnhancementComponents","Decode",zip),"embedded-archive-tamper-rejected");
  foreach(var version in new[]{new Version(6,1,7601),new Version(6,2,9200),new Version(10,0,19045)})Check((bool)S("AudioEnhancementReadiness","SupportsSystem",version),"audio-os-target-allowed-"+version);
  foreach(var version in new[]{new Version(6,0,6002),new Version(6,1),new Version(6,1,7600)})Check(!(bool)S("AudioEnhancementReadiness","SupportsSystem",version),"audio-os-target-rejected-"+version);
  Check(!(bool)T("Settings").GetProperty("AudioEnhancementEnabled").GetValue(Activator.CreateInstance(T("Settings")),null),"new-settings-default-off");
 }
 static void Managed(string root){
  var b=Setup(root,null);var requests=Plan(b,true,false);
  Check(requests.Count==4&&requests.Cast<object>().Any(r=>(string)Get(r,"RelativePath")==ReceiptPath()),"first-enable-plans-three-DLLs-and-local-receipt");
  Check(Success(Commit(b,requests,null))&&File.Exists(Receipt(root)),"first-install-publishes-trio-and-receipt");
  var preview=Capture(b);
  Check((bool)Get(preview,"Owned")&&(bool)Get(preview,"Official")&&(bool)Get(preview,"Compatible"),"committed-trio-is-owned-from-local-receipt");
  Check(Plan(b,true,false).Count==0,"ordinary-apply-preserves-official-group");
  Check(Success(Commit(b,Plan(b,false,false),null)),"off-retires-owned-trio");
  Check(Enumerable.Range(0,3).All(i=>!File.Exists(Audio(root,i)))&&!File.Exists(Receipt(root)),"owned-trio-and-receipt-removed-on-off");
  Untouched(root);
 }
 static void ReusesObservedSnapshot(string root){
  var binding=Setup(root,official);
  File.WriteAllBytes(Receipt(root),(byte[])S("AudioEnhancementCompatibility","Receipt"));
  var preview=Capture(binding);
  Check((bool)Get(preview,"Compatible")&&(bool)Get(preview,"Owned"),"audio-snapshot-observed-owned-trio");
  var snapshot=Activator.CreateInstance(T("TargetSnapshot"),F,null,new object[]{binding,null,new byte[0]},null);
  snapshot.GetType().GetField("Audio",F).SetValue(snapshot,preview);
  S("AiServiceResources","ObservePaths",snapshot);
  var settings=Activator.CreateInstance(T("Settings"));
  foreach(var name in new[]{"AiEnhancementEnabled","AiAsyncEnabled","CustomKitEnabled","LensRegionRecognitionEnabled","InfantrySwimEnabled",
    "RealEquipmentDropEnabled","AdsReloadEnabled","RadialGesturesEnabled","CrawlEnabled","ModernReload","AimModeSwitch","SlideEnabled","EquipmentLifecycleEnabled","McxChamberEnabled"})
   settings.GetType().GetProperty(name).SetValue(settings,false,null);
  settings.GetType().GetProperty("HudWidescreenMode").SetValue(settings,0,null);
  var locks=new System.Collections.Generic.List<FileStream>();
  IList removal;
  try{
   // Planning must use the preview even while the observed files cannot be read again.
   foreach(var path in Enumerable.Range(0,3).Select(i=>Audio(root,i)).Concat(new[]{Receipt(root)}))
    locks.Add(File.Open(path,FileMode.Open,FileAccess.ReadWrite,FileShare.None));
   settings.GetType().GetProperty("AudioEnhancementEnabled").SetValue(settings,true,null);
   Check(((IList)S("ResourcePlanner","Plan",binding,settings,false,snapshot,null)).Count==0,"reuse-compatible-audio-with-files-unavailable-to-read");
   settings.GetType().GetProperty("AudioEnhancementEnabled").SetValue(settings,false,null);
   removal=(IList)S("ResourcePlanner","Plan",binding,settings,false,snapshot,null);
   Check(removal.Count==4,"reuse-owned-audio-and-receipt-for-removal");
  }finally{foreach(var file in locks)file.Dispose();}
  File.AppendAllText(Audio(root,0),"changed after preview");
  Check(!Success(Commit(binding,removal,null))&&File.Exists(Receipt(root))&&
   Enumerable.Range(0,3).All(i=>File.Exists(Audio(root,i)))&&File.ReadAllBytes(P(root,"BF2.exe")).SequenceEqual(new byte[]{1,2,3}),
   "transaction-rejects-audio-drift-after-preview");
 }
 static void LegacyOfficial(string root){
  var binding=Setup(root,official);var preview=Capture(binding);
  Check((bool)Get(preview,"Compatible")&&(bool)Get(preview,"Official")&&!(bool)Get(preview,"Owned"),"preexisting-official-bytes-are-not-ownership-proof");
  Check(Plan(binding,true,false).Count==0&&Plan(binding,false,false).Count==0,"legacy-official-group-without-receipt-is-preserved");
  Check(!File.Exists(Receipt(root))&&Enumerable.Range(0,3).All(i=>File.ReadAllBytes(Audio(root,i)).SequenceEqual(official[i])),"ordinary-planning-does-not-adopt-old-trio");
 }
 static void Unowned(string root){var bytes=Custom();var b=Setup(root,bytes);var p=Capture(b);Check((bool)Get(p,"Compatible")&&!(bool)Get(p,"Official")&&!(bool)Get(p,"Owned"),"custom-group-identified-unconfirmed-unowned");Check(Plan(b,true,false).Count==0&&Plan(b,false,false).Count==0,"normal-on-and-off-preserve-unowned-custom");Check(Enumerable.Range(0,3).All(i=>File.ReadAllBytes(Audio(root,i)).SequenceEqual(bytes[i])),"custom-bytes-not-rewritten");Check(Success(Commit(b,Plan(b,true,true),null)),"explicit-repair-replaces-custom-full-group");var p2=Capture(b);Check((bool)Get(p2,"Owned")&&(bool)Get(p2,"Official"),"explicit-repair-has-new-complete-ownership-proof");File.AppendAllText(Audio(root,0),"user changed after install");Check(!(bool)Get(Capture(b),"Owned")&&Plan(b,false,false).Count==0,"one-user-edit-preserves-entire-trio-on-off");Check(Plan(b,true,false).Count==0,"ordinary-apply-reuses-modified-compatible-group");Untouched(root);}
 static void Missing(string root){var bytes=Custom();bytes[1]=null;var b=Setup(root,bytes);Reject(()=>Plan(b,true,false),"partial-group-fails-without-silent-mixed-repair");Check(Plan(b,false,false).Count==0,"off-preserves-partial-unowned-group");Check(Success(Commit(b,Plan(b,true,true),null)),"explicit-partial-repair-commits-complete-trio");}
 static void Rollback(string root,int point){var bytes=Custom();var b=Setup(root,bytes);bool injected=false;var result=Commit(b,Plan(b,true,true),where=>{if(where=="after-replace:p"+point.ToString("D4")){injected=true;throw new IOException("audio fixture injected failure");}});Check(injected&&!Success(result)&&(string)Get(result,"Status")=="FailedRolledBack","fault-rollback-after-participant-"+point);Check(Enumerable.Range(0,3).All(i=>File.ReadAllBytes(Audio(root,i)).SequenceEqual(bytes[i]))&&File.ReadAllBytes(P(root,"BF2.exe")).SequenceEqual(new byte[]{1,2,3})&&!File.Exists(Receipt(root)),"trio-exe-and-receipt-state-restored-"+point);Untouched(root);}
 static int Main(string[] args){string root=args.Length>1?Path.GetFullPath(args[1]):Path.Combine(Path.GetTempPath(),"bf2oe-audio-"+Guid.NewGuid().ToString("N").Substring(0,8));bool passed=false;try{A=Assembly.LoadFile(Path.GetFullPath(args[0]));Compatibility();Managed(P(root,"managed"));ReusesObservedSnapshot(P(root,"snapshot"));LegacyOfficial(P(root,"legacy-official"));Unowned(P(root,"custom"));Missing(P(root,"partial"));for(int i=0;i<5;i++)Rollback(P(root,"rollback"+i),i);Console.WriteLine("PASS "+count+" actual Host checks; isolated files; no DLL/game execution");passed=true;return 0;}catch(Exception e){Console.Error.WriteLine(e);Console.Error.WriteLine("AUDIO_FIXTURE_ROOT="+root);return 1;}finally{if(passed&&Directory.Exists(root))Directory.Delete(root,true);}}
}
