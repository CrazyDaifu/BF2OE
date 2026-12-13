using System;
using System.Collections;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Text;
using System.Web.Script.Serialization;

namespace BF2Patcher {
 internal sealed class AiAsyncServiceController {
  readonly JavaScriptSerializer json=new JavaScriptSerializer{MaxJsonLength=2*1024*1024};
  long observedGeneration;
  ulong lastSequence;
  string observedTarget;

  Dictionary<string,object> Read(string path,int limit=65536){
   var info=new FileInfo(path);if(!info.Exists)throw new FileNotFoundException("AI status file missing",path);
   if(info.Length<1||info.Length>limit)throw new IOException("AI status file exceeds bounded schema size: "+path);
   return json.Deserialize<Dictionary<string,object>>(File.ReadAllText(path,Encoding.UTF8));
  }
  static string S(Dictionary<string,object> data,string key){object value;return data!=null&&data.TryGetValue(key,out value)&&value!=null?Convert.ToString(value,CultureInfo.InvariantCulture):null;}
  static ulong U(Dictionary<string,object> data,string key,ulong fallback=0){object value;return data!=null&&data.TryGetValue(key,out value)&&value!=null?Convert.ToUInt64(value,CultureInfo.InvariantCulture):fallback;}
  static int I(Dictionary<string,object> data,string key,int fallback=0){object value;return data!=null&&data.TryGetValue(key,out value)&&value!=null?Convert.ToInt32(value,CultureInfo.InvariantCulture):fallback;}
  static bool B(Dictionary<string,object> data,string key){object value;return data!=null&&data.TryGetValue(key,out value)&&value is bool&&(bool)value;}
  static Dictionary<string,object> Object(Dictionary<string,object> data,string key){object value;return data!=null&&data.TryGetValue(key,out value)?value as Dictionary<string,object>:null;}
  static string FormatAffinity(Dictionary<string,object> data){
   var affinity=Object(data,"affinity");return affinity==null?"Controller CPU mask: unknown":"Controller CPU mask: "+(S(affinity,"actualMask")??"unknown")+" ("+(S(affinity,"status")??"unverified")+")";
  }
  static bool IsChildPath(string root,string candidate){
   string fullRoot=Path.GetFullPath(root).TrimEnd(Path.DirectorySeparatorChar,Path.AltDirectorySeparatorChar)+Path.DirectorySeparatorChar;
   string fullCandidate=Path.GetFullPath(candidate);
   return fullCandidate.StartsWith(fullRoot,StringComparison.OrdinalIgnoreCase);
  }
  static string ControllerStatus(Dictionary<string,object> state){
   var identity=Object(state,"controller");if(identity==null)return "controller identity is missing";
   int pid=I(identity,"pid");ulong ticks=U(identity,"creation_ticks");if(pid<=0||ticks==0)return "controller identity is invalid";
   try{using(var process=Process.GetProcessById(pid)){
    ulong actual=checked((ulong)process.StartTime.ToUniversalTime().ToFileTimeUtc());
    bool alive=!process.HasExited&&actual==ticks;
    return "controller PID "+pid.ToString(CultureInfo.InvariantCulture)+" / creation "+ticks.ToString(CultureInfo.InvariantCulture)+" ("+(alive?"alive":"stopped or identity changed")+")";
   }}catch(ArgumentException){return "controller PID "+pid.ToString(CultureInfo.InvariantCulture)+" is not running";}
    catch(InvalidOperationException){return "controller process state is unavailable";}
  }
  static void AppendWorkers(StringBuilder text,string session){
   foreach(string lane in new[]{"local","cluster"}){
    string ready=Path.Combine(session,lane,"READY.json");if(!File.Exists(ready))continue;
    Dictionary<string,object> laneState;
    try{laneState=new JavaScriptSerializer{MaxJsonLength=65536}.Deserialize<Dictionary<string,object>>(File.ReadAllText(ready,Encoding.UTF8));}
    catch(Exception ex){text.AppendLine(lane+" READY unreadable: "+ex.Message);continue;}
    text.AppendLine(lane+" worker threads: "+I(laneState,"worker_threads").ToString(CultureInfo.InvariantCulture)+"; affinity: "+(S(laneState,"affinity_status")??"unknown"));
    object raw;if(laneState.TryGetValue("worker_affinity",out raw)&&raw is IEnumerable&&!(raw is string)){
     foreach(object item in (IEnumerable)raw){var worker=item as Dictionary<string,object>;if(worker!=null)text.AppendLine("  worker PID "+I(worker,"pid")+" mask "+(S(worker,"actualMask")??"unknown")+" ("+(S(worker,"status")??"unverified")+")");}
    }
   }
  }
  static bool ResultAdoptionConfirmed(Dictionary<string,object> watcher){
   var activity=Object(watcher,"activity");var lanes=Object(activity,"lanes");
   foreach(string name in new[]{"local","cluster"}){
    var lane=Object(lanes,name);if(U(lane,"successAdopted")>0||U(lane,"terminalAdopted")>0)return true;
   }
   return false;
  }
  internal static string ProgressStage(Dictionary<string,object> watcher){
   string status=S(watcher,"state")??String.Empty;var activity=Object(watcher,"activity");string stage=S(activity,"stage");
   if(ResultAdoptionConfirmed(watcher))return "Asynchronous result adoption confirmed.";
   var lanes=Object(activity,"lanes");bool dispatched=false;
   foreach(string name in new[]{"local","cluster"})if(U(Object(lanes,name),"dispatched")>0)dispatched=true;
   if(dispatched||stage=="dispatched"||status=="running-awaiting-first-adoption")
    return "Work dispatched; no asynchronous result has been adopted yet.";
   if(stage=="waiting-for-input"||status=="waiting-for-requests"||status=="running-no-work")
    return "Controller is waiting for a path request; no result has been adopted.";
   if(stage=="started"||status=="preparing")return "Controller started; runtime preparation is in progress.";
   if(status=="running")return "Controller reports running; result adoption is not confirmed by counters.";
   return "No asynchronous result adoption is confirmed.";
  }
  static void AppendActivity(StringBuilder text,string session,Dictionary<string,object> watcher){
   text.AppendLine("Async progress: "+ProgressStage(watcher));
   text.AppendLine("Result adoption: "+(ResultAdoptionConfirmed(watcher)?"confirmed by counters":"not confirmed"));
   string path=Path.Combine(session,"telemetry","AI_MONITOR.json");if(!File.Exists(path)){text.AppendLine("Service activity counters: not yet available.");return;}
   try{
    var root=new JavaScriptSerializer{MaxJsonLength=2*1024*1024}.Deserialize<Dictionary<string,object>>(File.ReadAllText(path,Encoding.UTF8));
    text.AppendLine("Service activity: "+(S(root,"state")??"unknown"));var lanes=Object(root,"lanes");
    foreach(string name in new[]{"local","cluster"}){
     var lane=Object(lanes,name);if(lane==null)continue;var counters=Object(lane,"counters");var workers=Object(lane,"workers");
     text.AppendLine(name+" dispatched/published/adopted/released: "+U(counters,"dispatched")+" / "+U(counters,"published")+" / "+U(counters,"successAdopted")+" / "+U(counters,"successReleased"));
     text.AppendLine(name+" workers configured/live/pending: "+U(workers,"configuredThreads")+" / "+U(workers,"liveThreads")+" / "+U(workers,"pendingBatches"));
    }
   }catch(Exception ex){text.AppendLine("Service activity counters unreadable: "+ex.Message);}
  }

  internal string Observe(string gamePath,bool enabled,bool applied,long generation){
   // MainForm serializes reads. Only protocol sequence tracking persists, and
   // a new owner starts with a clean sequence even on an A-to-B-to-A switch.
   if(observedGeneration!=generation){observedGeneration=generation;observedTarget=null;lastSequence=0;}
   try{
    if(!enabled)return "AI async is disabled in the current selection.";
    if(!applied)return "AI async is selected but not applied; the game must start with the applied configuration.";
    if(String.IsNullOrWhiteSpace(gamePath)||!File.Exists(gamePath))return "Select a valid BF2 executable to inspect its AI watcher.";
    string aiRoot=Path.Combine(Path.GetDirectoryName(Path.GetFullPath(gamePath)),"BF2OE","AIService");
    if(!File.Exists(Path.Combine(aiRoot,"PRODUCT_RUNTIME_MANIFEST.json")))return "AIService resources are not installed by Apply.";
    var target=GameProcess.Inspect(gamePath);
    if(target.Unknown.Count!=0)return "BF2 process identity could not be read; AI watcher state is unknown.";
    if(target.Matches.Count!=1)return target.Matches.Count==0?"AI async is applied; waiting for BF2 to start.":"Multiple matching BF2 processes; watcher state is not bound.";
    var match=target.Matches[0];ulong ticks=checked((ulong)new DateTime(match.StartTicks,DateTimeKind.Utc).ToFileTimeUtc());
    string targetKey=match.Id.ToString(CultureInfo.InvariantCulture)+"_"+ticks.ToString(CultureInfo.InvariantCulture);
    string root=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"BF2OE","AIServiceSessions",targetKey);
    string watcher=Path.Combine(root,"WATCHER.json");if(!File.Exists(watcher))return "BF2 is running, but no process-bound AI watcher record exists.";
    if(!String.Equals(observedTarget,targetKey,StringComparison.Ordinal)){observedTarget=targetKey;lastSequence=0;}
    var state=Read(watcher);if(S(state,"schema")!="BF2OE_AI_SERVICE_WATCHER_V2"||I(state,"pid")!=match.Id||U(state,"creation_ticks")!=ticks)throw new IOException("watcher PID/creation identity mismatch");
    ulong sequence=U(state,"sequence");if(sequence<lastSequence)throw new IOException("watcher sequence regressed");lastSequence=sequence;
    string currentSession=S(state,"session");var text=new StringBuilder();text.AppendLine("AI watcher state: "+(S(state,"state")??"unknown"));text.AppendLine(ControllerStatus(state));
    text.AppendLine("Target BF2 PID "+match.Id.ToString(CultureInfo.InvariantCulture)+" / creation "+ticks.ToString(CultureInfo.InvariantCulture));text.AppendLine(FormatAffinity(state));
    if(!String.IsNullOrWhiteSpace(currentSession)){
     string sessions=Path.Combine(root,"sessions");
     if(!IsChildPath(sessions,currentSession)||!Directory.Exists(currentSession))throw new IOException("watcher session path is outside the target's private session root");
     currentSession=Path.GetFullPath(currentSession);text.AppendLine("Session: "+currentSession);
     text.AppendLine(B(state,"target_resource_debt")?"Target session/module debt is retained.":"No target resource debt is currently recorded.");
     AppendWorkers(text,currentSession);AppendActivity(text,currentSession,state);
    }
    string error=S(state,"first_stderr");if(!String.IsNullOrWhiteSpace(error))text.AppendLine("First controller error:\r\n"+error);
    return text.ToString();
   }catch(Exception ex){return "AI watcher status unavailable: "+ex.Message;}
  }
 }
}
