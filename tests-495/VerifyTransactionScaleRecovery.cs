// Scale regression for the real transaction journal and recovery on a disposable install copy.
using System;using System.IO;using System.Linq;using System.Collections;using System.Collections.Generic;using System.Reflection;using System.Text;using System.Diagnostics;
class VerifyTransactionScaleRecovery {
 const BindingFlags F=BindingFlags.Public|BindingFlags.NonPublic|BindingFlags.Instance|BindingFlags.Static;static Assembly A;
 static Type T(string n){return A.GetType("BF2Patcher."+n,true);}
 static object Invoke(object o,string n,params object[] a){try{return o.GetType().GetMethods(F).Single(m=>m.Name==n&&m.GetParameters().Length==a.Length).Invoke(o,a);}catch(TargetInvocationException e){throw e.InnerException;}}
 static object Static(string t,string n){return T(t).GetMethod(n,F).Invoke(null,null);}
 static byte[] Stock(){return (byte[])Static("EmbeddedStock","Read");}
 static string P(string root,string relative){return Path.Combine(root,relative.Replace('/',Path.DirectorySeparatorChar));}
 static object ReadSnapshot(string path,int limit){var m=T("WindowsFileOps").GetMethods(F).Single(x=>x.Name=="Read"&&x.GetParameters().Length==2);return m.Invoke(null,new object[]{path,limit});}
 static object Request(string root,string role,string relative,byte[] after){string path=P(root,relative);object before=ReadSnapshot(path,role=="exe"?128*1024*1024:256*1024*1024);return Activator.CreateInstance(T("ParticipantRequest"),F,null,new object[]{role,relative,before,after,null,null,false},null);}
 static void Write(string root,string relative,byte[] bytes){string path=P(root,relative);Directory.CreateDirectory(Path.GetDirectoryName(path));File.WriteAllBytes(path,bytes);}
 static void MainRun(string[] args){
  A=Assembly.LoadFrom(Path.GetFullPath(args[0]));string root=Path.GetFullPath(args[1]),report=Path.GetFullPath(args[2]);
  if(Directory.Exists(root))throw new IOException("Fixture root already exists; refusing to overwrite: "+root);
  Directory.CreateDirectory(root);bool keep=false;
  try{
   string exe=P(root,"BF2.exe");byte[] stock=Stock();File.WriteAllBytes(exe,stock);
   string[] ai=(string[])T("AiServiceInfo").GetField("Paths",F).GetValue(null);if(ai.Length!=1301)throw new Exception("Expected 1301 AIService paths, got "+ai.Length);
   string[] resources=ai.Concat(new[]{"BF2OE/bin/hud/HudCorrective.dll","BF2OE/bin/ai-async/AIDLL.dll"}).Distinct(StringComparer.OrdinalIgnoreCase).ToArray();if(resources.Length!=1303)throw new Exception("Unexpected unique resource path count: "+resources.Length);
   var before=new Dictionary<string,byte[]>(StringComparer.OrdinalIgnoreCase);var requests=(IList)Activator.CreateInstance(typeof(List<>).MakeGenericType(T("ParticipantRequest")));
   for(int i=0;i<resources.Length;i++){
    string rel=resources[i];byte[] oldBytes=Encoding.ASCII.GetBytes("BEFORE-"+i.ToString("D5")+"-transaction-scale-fixture");byte[] newBytes=Encoding.ASCII.GetBytes("AFTER-"+i.ToString("D5")+"-transaction-scale-fixture");
    Write(root,rel,oldBytes);before.Add(rel,oldBytes);requests.Add(Request(root,"resource",rel,newBytes));
   }
   before.Add("BF2.exe",stock);requests.Add(Request(root,"exe","BF2.exe",stock));if(requests.Count!=1304)throw new Exception("Expected 1304 participants, got "+requests.Count);
   var binding=T("InstallationBinding").GetMethod("Read",F).Invoke(null,new object[]{exe});
   Action<string> fault=point=>{if(point=="after-replace:p1303")throw (Exception)Activator.CreateInstance(T("TransactionTestCrash"),F,null,new object[]{point},null);};
   var coordinator=Activator.CreateInstance(T("TransactionCoordinator"),F,null,new object[]{fault,(Action<string>)(x=>{})},null);
   var timer=Stopwatch.StartNew();bool interrupted=false;
   try{Invoke(coordinator,"Execute",binding,requests,"current",new string('a',64),new string('b',64),null,null);}catch(Exception e){if(e.GetType().Name!="TransactionTestCrash")throw;interrupted=true;}
   if(!interrupted)throw new Exception("Expected injected interruption after the final participant rename.");
   var recoveryCrash=Activator.CreateInstance(T("TransactionCoordinator"),F,null,new object[]{(Action<string>)(point=>{if(point=="after-restore:p1303")throw (Exception)Activator.CreateInstance(T("TransactionTestCrash"),F,null,new object[]{point},null);}),(Action<string>)(x=>{})},null);bool restoreInterrupted=false;
   try{Invoke(recoveryCrash,"RecoverPending",binding,(Action<string>)null);}catch(Exception e){if(e.GetType().Name!="TransactionTestCrash")throw;restoreInterrupted=true;}
   if(!restoreInterrupted)throw new Exception("Expected injected interruption after one restore replacement.");
   var recovery=Activator.CreateInstance(T("TransactionCoordinator"),F,null,new object[]{null,(Action<string>)(x=>{})},null);
   object changed=Invoke(recovery,"RecoverPending",binding,(Action<string>)null);int recovered=(int)changed.GetType().GetProperty("Count",F).GetValue(changed,null);
   if(recovered!=1304)throw new Exception("Expected 1304 recovered participants, got "+recovered);
   foreach(var pair in before)if(!File.ReadAllBytes(P(root,pair.Key)).SequenceEqual(pair.Value))throw new Exception("Recovery did not restore exact BEFORE bytes: "+pair.Key);
   string txRoot=P(root,"BF2-Patcher-Backups/transactions");string[] txs=Directory.GetDirectories(txRoot);if(txs.Length!=1)throw new Exception("Expected one transaction, got "+txs.Length);
   string[] events=Directory.GetFiles(txs[0],"event_*.json").OrderBy(x=>x,StringComparer.Ordinal).ToArray();string last=File.ReadAllText(events[events.Length-1],Encoding.UTF8);if(!last.Contains("ROLLED_BACK"))throw new Exception("Recovery did not publish ROLLED_BACK terminal event.");
   timer.Stop();File.WriteAllText(report,"status=PASS\r\nparticipants=1304\r\nrestored=1304\r\nrecoveryInterruptedOnce=true\r\nevents="+events.Length+"\r\nelapsedMilliseconds="+timer.ElapsedMilliseconds+"\r\nscope=actual TransactionCoordinator full commit interrupted after final rename, recovery interrupted after first restore rename, then full recovery resumed on disposable copy; synthetic fixture only; no game or G drive",new UTF8Encoding(false));
   Console.WriteLine("PASS bulk-1304-transaction-recovery-resumes-after-second-interruption");Console.WriteLine("BULK_RECOVERY_RESULT participants=1304 restored=1304 recoveryInterruptedOnce=true events="+events.Length+" elapsedMs="+timer.ElapsedMilliseconds);keep=true;
  }finally{if(!keep&&Directory.Exists(root))Directory.Delete(root,true);else if(keep&&Directory.Exists(root))Directory.Delete(root,true);}
  VerifyProcessAppearsMidOperation(root+"-process-guard",report);
 }
 static void VerifyProcessAppearsMidOperation(string root,string report){
  if(Directory.Exists(root))throw new IOException("Process-guard fixture root already exists; refusing to overwrite: "+root);Directory.CreateDirectory(root);long guardElapsed=0;bool gameRunning=false;var before=new Dictionary<string,byte[]>(StringComparer.OrdinalIgnoreCase);
  try{
   string exe=P(root,"BF2.exe");byte[] beforeExe=File.ReadAllBytes(Assembly.GetExecutingAssembly().Location);File.WriteAllBytes(exe,beforeExe);byte[] afterExe=(byte[])beforeExe.Clone();afterExe[0]^=1;
   string[] aiPaths=(string[])T("AiServiceInfo").GetField("Paths",F).GetValue(null);string[] resources={"BF2OE/bin/hud/HudCorrective.dll","BF2OE/bin/ai-async/AIDLL.dll",aiPaths[0]};var requests=(IList)Activator.CreateInstance(typeof(List<>).MakeGenericType(T("ParticipantRequest")));
   for(int i=0;i<resources.Length;i++){string rel=resources[i];byte[] oldBytes=Encoding.ASCII.GetBytes("GUARD-BEFORE-"+i),newBytes=Encoding.ASCII.GetBytes("GUARD-AFTER-"+i);Write(root,rel,oldBytes);before.Add(rel,oldBytes);requests.Add(Request(root,"resource",rel,newBytes));}
   before.Add("BF2.exe",beforeExe);requests.Add(Request(root,"exe","BF2.exe",afterExe));object binding=T("InstallationBinding").GetMethod("Read",F).Invoke(null,new object[]{exe});
   Action<string> fault=point=>{if(point=="after-replace:p0000")gameRunning=true;};Action<string> guard=path=>{if(gameRunning)throw new IOException("Synthetic game process detected in the target directory.");};var coordinator=Activator.CreateInstance(T("TransactionCoordinator"),F,null,new object[]{fault,guard},null);var timer=Stopwatch.StartNew();object result=Invoke(coordinator,"Execute",binding,requests,"current",new string('c',64),new string('d',64),null,null);timer.Stop();guardElapsed=timer.ElapsedMilliseconds;
   string status=(string)T("CommitResult").GetField("Status",F).GetValue(result),message=(string)T("CommitResult").GetField("Message",F).GetValue(result);if(status!="RecoveryRequired")throw new Exception("Expected fail-closed pending recovery when the synthetic BF2 process appears mid-operation, got "+status+": "+message);if(guardElapsed>20000)throw new Exception("Mid-operation process guard did not fail quickly; elapsedMs="+guardElapsed);
   string[] txs=Directory.GetDirectories(P(root,"BF2-Patcher-Backups/transactions"));if(txs.Length!=1)throw new Exception("Expected one pending guard transaction.");string[] applied=Directory.GetFiles(txs[0],"failure-apply-*.json"),recovery=Directory.GetFiles(txs[0],"failure-recovery-*.json");if(applied.Length!=1||recovery.Length<1)throw new Exception("Expected durable apply and recovery failure diagnostics.");string diagnostic=File.ReadAllText(applied[0],Encoding.UTF8);if(!diagnostic.Contains("apply-process-guard")||!diagnostic.Contains("IOException")||!diagnostic.Contains("Synthetic game process detected"))throw new Exception("Apply diagnostic did not retain phase and original guard exception.");if(!message.Contains(applied[0]))throw new Exception("Pending-recovery error did not point to the original failure record.");
  }finally{gameRunning=false;}
  var retry=Activator.CreateInstance(T("TransactionCoordinator"),F,null,new object[]{null,(Action<string>)(path=>{if(gameRunning)throw new IOException("Synthetic game process detected in the target directory.");})},null);object bindingAgain=T("InstallationBinding").GetMethod("Read",F).Invoke(null,new object[]{P(root,"BF2.exe")});object changed=Invoke(retry,"RecoverPending",bindingAgain,(Action<string>)null);int count=(int)changed.GetType().GetProperty("Count",F).GetValue(changed,null);if(count!=1)throw new Exception("Expected one changed participant to be recovered after the synthetic game exited, got "+count);foreach(var pair in before)if(!File.ReadAllBytes(P(root,pair.Key)).SequenceEqual(pair.Value))throw new Exception("Mid-operation recovery did not restore exact BEFORE bytes: "+pair.Key);
  File.AppendAllText(report,"\r\nmidOperationGameGuard=PASS\r\noriginalExceptionAndPhasePersisted=true\r\nquickFailElapsedMilliseconds="+guardElapsed+"\r\npendingRecoveryResumedAfterSyntheticProcessExit=true\r\nscope=injected process-guard state only; no game process was started; no G drive");Console.WriteLine("PASS mid-operation-synthetic-game-guard-fast-fail-preserves-original-error elapsedMs="+guardElapsed);Directory.Delete(root,true);
 }
 static int Main(string[] args){Console.OutputEncoding=Encoding.UTF8;try{if(args.Length==4&&args[0]=="--process-only"){A=Assembly.LoadFrom(Path.GetFullPath(args[1]));VerifyProcessAppearsMidOperation(Path.GetFullPath(args[2]),Path.GetFullPath(args[3]));return 0;}MainRun(args);return 0;}catch(Exception e){Console.Error.WriteLine(e);return 1;}}
}

