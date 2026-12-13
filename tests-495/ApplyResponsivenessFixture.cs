using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using System.Windows.Forms;

namespace BF2Patcher {
    public static class ApplyResponsivenessFixture {
        const BindingFlags PrivateInstance=BindingFlags.Instance|BindingFlags.NonPublic;
        delegate bool EnumWindow(IntPtr hwnd,IntPtr parameter);
        [DllImport("user32.dll")]static extern bool EnumThreadWindows(uint thread,EnumWindow action,IntPtr parameter);
        [DllImport("user32.dll")]static extern IntPtr GetWindow(IntPtr hwnd,uint command);
        [DllImport("user32.dll",CharSet=CharSet.Unicode)]static extern int GetClassName(IntPtr hwnd,StringBuilder value,int capacity);
        [DllImport("user32.dll",CharSet=CharSet.Unicode)]static extern int GetWindowText(IntPtr hwnd,StringBuilder value,int capacity);
        [DllImport("user32.dll")]static extern bool PostMessage(IntPtr hwnd,uint message,IntPtr wparam,IntPtr lparam);
        [DllImport("kernel32.dll")]static extern uint GetCurrentThreadId();

        static object Field(MainForm form,string name){return typeof(MainForm).GetField(name,PrivateInstance).GetValue(form);}
        static void Set(MainForm form,string name,object value){typeof(MainForm).GetField(name,PrivateInstance).SetValue(form,value);}
        static object Invoke(MainForm form,string name,params object[] args){return typeof(MainForm).GetMethod(name,PrivateInstance).Invoke(form,args);}

        static object RunOne(string fixture,string scenario){
            Directory.CreateDirectory(fixture);
            string target=Path.Combine(fixture,"BF2.exe");
            string moved=Path.Combine(fixture,"post-commit.fixture");
            bool replaceAfterCommit=scenario=="post-commit-image-changed";
            bool failReadback=replaceAfterCommit||scenario=="post-commit-readback-failure"||scenario=="close-with-readback-failure";
            bool requestClose=scenario=="close-during-apply"||scenario=="close-with-readback-failure";
            File.WriteAllBytes(target,EmbeddedStock.Read());
            bool confirmDuringApply=false;
            int confirmations=0,uiThread=Thread.CurrentThread.ManagedThreadId;
            var engine=FeatureEngine.Embedded();
            if(scenario=="cancel-confirmation"){
                engine=new FeatureEngine(engine.Catalog,path=>{
                    if(confirmDuringApply)engine.ConfirmResourceOverwrite(new[]{"fixture.bin"});
                });
                engine.ResourceOverwriteConfirmation=paths=>{
                    if(Thread.CurrentThread.ManagedThreadId!=uiThread||paths.Length!=1||paths[0]!="fixture.bin")
                        throw new Exception("Confirmation did not return to the UI dispatcher.");
                    confirmations++;
                    return false;
                };
            }
            var initial=engine.InspectFile(target);
            var configured=initial.Config.Clone();
            configured.HudWidescreenMode=0;configured.AiEnhancementEnabled=false;configured.AudioEnhancementEnabled=false;
            configured.SmokeEnabled=false;
            engine.ChangeFileSettings(target,configured,initial.SHA256);
            string originalHash=PatchEngine.Hash(File.ReadAllBytes(target));
            confirmDuringApply=scenario=="cancel-confirmation";
            var watch=Stopwatch.StartNew();
            long clicked=-1,firstBusyPaint=-1,lastTick=0,maxGap=0,complete=-1;
            bool dismissed=false,deadline=false,attemptedDuringDelay=false,closeDeferred=false;
            string dialogText=null;
            int smokeCalls=0,delayCompleted=0;
            byte[] external=null;
            using(var form=new MainForm(engine,target))
            using(var heartbeat=new System.Windows.Forms.Timer{Interval=25}){
                form.StartPosition=FormStartPosition.Manual;form.Location=Point.Empty;form.ShowInTaskbar=false;form.Opacity=0;
                var apply=(Button)Field(form,"apply");
                Set(form,"smokeEnabledDraft",true);
                Set(form,"smokeResourceApply",new Func<string,string,string,bool,string>((exe,mod,names,on)=>{
                    Interlocked.Increment(ref smokeCalls);
                    Thread.Sleep(2000);
                    if(failReadback)File.Move(target,moved);
                    if(replaceAfterCommit)File.WriteAllBytes(target,EmbeddedStock.Read());
                    Interlocked.Exchange(ref delayCompleted,1);return "fixture";
                }));
                apply.Paint+=(sender,args)=>{if(clicked>=0&&firstBusyPaint<0&&form.UseWaitCursor)firstBusyPaint=watch.ElapsedMilliseconds-clicked;};
                heartbeat.Tick+=(sender,args)=>{
                    long now=watch.ElapsedMilliseconds;
                    if(clicked>=0)maxGap=Math.Max(maxGap,now-lastTick);
                    lastTick=now;
                    if(clicked>=0&&firstBusyPaint<0&&form.UseWaitCursor)apply.Refresh();
                    if(!attemptedDuringDelay&&Volatile.Read(ref smokeCalls)==1&&Volatile.Read(ref delayCompleted)==0){
                        attemptedDuringDelay=true;
                        if(scenario=="double-click")Invoke(form,"Change",false);
                        if(requestClose){form.Close();closeDeferred=!form.IsDisposed&&form.UseWaitCursor;}
                    }
                    EnumThreadWindows(GetCurrentThreadId(),(hwnd,ignored)=>{
                        var name=new StringBuilder(64);
                        if(GetWindow(hwnd,4)==form.Handle&&GetClassName(hwnd,name,name.Capacity)>0&&name.ToString()=="#32770"){
                            GetWindowText(hwnd,name,name.Capacity);dialogText=name.ToString();
                            dismissed=true;PostMessage(hwnd,0x10,IntPtr.Zero,IntPtr.Zero);
                        }
                        return true;
                    },IntPtr.Zero);
                    if(clicked>=0&&(Volatile.Read(ref delayCompleted)==1||scenario=="third-party-change")&&dismissed&&!form.UseWaitCursor){
                        complete=now-clicked;form.Close();
                    }else if(clicked>=0&&scenario=="cancel-confirmation"&&confirmations==1&&!form.UseWaitCursor){
                        complete=now-clicked;form.Close();
                    }else if(clicked>=0&&now-clicked>15000){deadline=true;form.Close();}
                };
                form.Shown+=(sender,args)=>{heartbeat.Start();form.BeginInvoke(new Action(()=>{
                    if(scenario=="third-party-change"){
                        external=File.ReadAllBytes(target).Concat(new byte[]{0x11,0x22,0x33}).ToArray();
                        File.WriteAllBytes(target,external);
                    }
                    clicked=lastTick=watch.ElapsedMilliseconds;
                    Invoke(form,"Change",false);
                }));};
                Application.Run(form);
            }
            if(requestClose)complete=watch.ElapsedMilliseconds-clicked;
            if(deadline||complete<0)throw new Exception("Owned apply fixture did not complete: "+scenario+"; last dialog="+dialogText);
            if(scenario=="third-party-change"){
                if(smokeCalls!=0||!File.ReadAllBytes(target).SequenceEqual(external)||dialogText!="操作未完成")
                    throw new Exception("An external edit was overwritten or misreported.");
            }else if(scenario=="cancel-confirmation"){
                if(confirmations!=1||smokeCalls!=0||dismissed||originalHash!=PatchEngine.Hash(File.ReadAllBytes(target)))
                    throw new Exception("Cancelled confirmation altered the installation or was reported as a failure.");
            }else{
                string actual=failReadback?moved:target;
                if(complete<2000||smokeCalls!=1||!SettingsRecord.Read(File.ReadAllBytes(actual)).Copy().SmokeEnabled)
                    throw new Exception("Committed settings did not survive: "+scenario);
                if(scenario=="double-click"&&!attemptedDuringDelay)throw new Exception("No second click reached the dispatcher.");
                if(requestClose&&(!closeDeferred||dismissed!=failReadback))throw new Exception("A pending commit did not defer close or report failure.");
                if(failReadback&&dialogText!="已提交，状态回读未完成")
                    throw new Exception("Failed refresh was reported as failed application: "+dialogText);
                if(replaceAfterCommit&&PatchEngine.Hash(File.ReadAllBytes(target))!=EmbeddedStock.Sha256)
                    throw new Exception("The valid external replacement was modified.");
            }
            return new {scenario,clickToBusyPaintMs=firstBusyPaint,maxUiIntervalMs=maxGap,totalMs=complete,smokeCalls,dialogText,closeDeferred};
        }

        public static string Run(string root,int trials) {
            HostOperationTiming.VerificationLogDirectory=root;
            var records=new List<object>();
            for(int i=0;i<trials;i++)records.Add(RunOne(Path.Combine(root,i.ToString()),"normal"));
            return PatchEngine.Serializer().Serialize(records);
        }
        public static string ExerciseFailures(string root,string onlyScenario=null){
            HostOperationTiming.VerificationLogDirectory=root;
            var records=new List<object>();
            foreach(string scenario in new[]{"double-click","close-during-apply","post-commit-readback-failure","close-with-readback-failure","post-commit-image-changed","third-party-change","cancel-confirmation"}.Where(x=>onlyScenario==null||x==onlyScenario))
                records.Add(RunOne(Path.Combine(root,scenario),scenario));
            return PatchEngine.Serializer().Serialize(records);
        }
        public static string CheckDiagnosticIsolation(string root){
            Directory.CreateDirectory(root);
            string target=Path.Combine(root,"BF2.exe");
            File.WriteAllBytes(target,EmbeddedStock.Read());
            var engine=FeatureEngine.Embedded();
            var before=engine.InspectFile(target);
            var service=typeof(FeatureEngine).GetField("application",PrivateInstance).GetValue(engine);
            var previews=(Dictionary<string,TargetSnapshot>)service.GetType().GetField("previews",PrivateInstance).GetValue(service);
            AiDiagnostics.Inspect(engine,target);
            if(!Object.ReferenceEquals(before.Snapshot,previews[before.Snapshot.Binding.Target]))
                throw new Exception("Read-only AI diagnostics replaced the Apply preview.");
            return "Read-only AI diagnostics preserve the pending Apply preview.";
        }
        static object RunRestoreOne(string fixture,string scenario){
            Directory.CreateDirectory(fixture);
            string target=Path.Combine(fixture,"BF2.exe");
            var stock=EmbeddedStock.Read();
            File.WriteAllBytes(target,stock);
            int confirmed=0,delaying=0,delayDone=0,afterCommitChange=0;
            int receiptsBefore=0;
            byte[] drift=null;
            var embedded=FeatureEngine.Embedded();
            var engine=new FeatureEngine(embedded.Catalog,path=>{
                if(Volatile.Read(ref confirmed)==0)return;
                if(Interlocked.CompareExchange(ref delaying,1,0)==0){
                    Thread.Sleep(2000);
                    Volatile.Write(ref delayDone,1);
                }
                if(scenario=="post-restore-image-changed"&&afterCommitChange==0&&
                    Directory.GetFiles(fixture,"receipt.json",SearchOption.AllDirectories).Length>receiptsBefore&&
                    PatchEngine.Hash(File.ReadAllBytes(target))==EmbeddedStock.Sha256){
                    File.WriteAllBytes(target,drift);
                    afterCommitChange++;
                }
            });
            var initial=engine.InspectFile(target);
            engine.ChangeFileSettings(target,initial.Config.Clone(),initial.SHA256);
            byte[] installed=File.ReadAllBytes(target);
            if(scenario=="post-restore-image-changed")drift=engine.Configure(stock,new Settings{CustomKitBackgroundOpacity=49});
            receiptsBefore=Directory.GetFiles(fixture,"receipt.json",SearchOption.AllDirectories).Length;
            var watch=Stopwatch.StartNew();
            long start=-1,lastTick=0,maxGap=0;
            bool closedDeferred=false,finished=false;
            string outcome=null;
            using(embedded.Store)
            using(var form=new MainForm(engine,target))
            using(var heartbeat=new System.Windows.Forms.Timer{Interval=25}){
                form.StartPosition=FormStartPosition.Manual;form.Location=Point.Empty;form.ShowInTaskbar=false;form.Opacity=0;
                form.Shown+=(sender,args)=>{
                    heartbeat.Start();
                    form.BeginInvoke(new Action(()=>((Button)Field(form,"restoreStock")).PerformClick()));
                };
                heartbeat.Tick+=(sender,args)=>{
                    long now=watch.ElapsedMilliseconds;
                    if(start>=0)maxGap=Math.Max(maxGap,now-lastTick);
                    lastTick=now;
                    if(!closedDeferred&&scenario=="close-during-restore"&&Volatile.Read(ref delaying)!=0&&Volatile.Read(ref delayDone)==0){
                        form.Close();closedDeferred=!form.IsDisposed&&form.UseWaitCursor;
                    }
                    EnumThreadWindows(GetCurrentThreadId(),(hwnd,ignored)=>{
                        if(GetWindow(hwnd,4)!=form.Handle)return true;
                        var title=new StringBuilder(80);
                        GetWindowText(hwnd,title,title.Capacity);
                        string caption=title.ToString();
                        if(caption=="恢复原版 BF2.exe"&&start<0){
                            if(scenario=="after-confirm-target-changed"){
                                drift=(byte[])installed.Clone();
                                drift[1024]^=1;
                                File.WriteAllBytes(target,drift);
                            }
                            start=lastTick=watch.ElapsedMilliseconds;
                            if(scenario!="cancel")Volatile.Write(ref confirmed,1);
                            PostMessage(hwnd,0x111,new IntPtr(scenario=="cancel"?7:6),IntPtr.Zero);
                        }else if(caption=="恢复完成"||caption=="恢复未完成"||caption=="已提交，状态回读未完成"){
                            outcome=caption;
                            PostMessage(hwnd,0x10,IntPtr.Zero,IntPtr.Zero);
                        }
                        return true;
                    },IntPtr.Zero);
                    if(start>=0&&!form.UseWaitCursor&&(outcome!=null||scenario=="cancel"&&now-start>100)){
                        finished=true;form.Close();
                    }else if(now>20000)form.Close();
                };
                Application.Run(form);
            }
            string final=PatchEngine.Hash(File.ReadAllBytes(target));
            if(scenario=="close-during-restore"){
                if(!closedDeferred||final!=EmbeddedStock.Sha256||outcome!=null)throw new Exception("Restore did not settle before close.");
            }else if(!finished||start<0)throw new Exception("Restore did not finish: "+scenario);
            if(scenario=="normal"&&(final!=EmbeddedStock.Sha256||outcome!="恢复完成"))throw new Exception("Restore did not commit embedded stock.");
            if(scenario=="cancel"&&(final!=PatchEngine.Hash(installed)||delaying!=0))throw new Exception("Cancel changed the target.");
            if(scenario=="after-confirm-target-changed"&&(final!=PatchEngine.Hash(drift)||delaying!=0||outcome!="恢复未完成"))throw new Exception("Restore overwrote drift or misreported failure.");
            if(scenario=="post-restore-image-changed"&&(afterCommitChange!=1||final!=PatchEngine.Hash(drift)||outcome!="已提交，状态回读未完成"))throw new Exception("Restore accepted an external post-commit image.");
            return new{scenario,maxUiIntervalMs=maxGap,totalMs=watch.ElapsedMilliseconds-start,outcome,closedDeferred};
        }
        public static string MeasureRestore(string root,int trials){
            HostOperationTiming.VerificationLogDirectory=root;
            var records=new List<object>();
            for(int i=0;i<trials;i++)records.Add(RunRestoreOne(Path.Combine(root,i.ToString()),"normal"));
            return PatchEngine.Serializer().Serialize(records);
        }
        public static string ExerciseRestore(string root){
            HostOperationTiming.VerificationLogDirectory=root;
            var records=new List<object>();
            foreach(string scenario in new[]{"cancel","close-during-restore","after-confirm-target-changed","post-restore-image-changed"})
                records.Add(RunRestoreOne(Path.Combine(root,scenario),scenario));
            return PatchEngine.Serializer().Serialize(records);
        }
        static object RunTerminationOne(string fixture,string scenario){
            Directory.CreateDirectory(fixture);
            string target=Path.Combine(fixture,"BF2.exe");
            var stock=EmbeddedStock.Read();
            File.WriteAllBytes(target,stock);
            string alternate=Path.Combine(fixture,"other","BF2.exe");
            Directory.CreateDirectory(Path.GetDirectoryName(alternate));
            File.WriteAllBytes(alternate,stock);
            bool changedBefore=scenario=="changed-before-confirmation",changedDuring=scenario=="changed-during-operation";
            bool cancelled=scenario=="cancel",closing=scenario=="close",failure=scenario=="failure";
            var oldEntry=new GameProcessEntry{Id=11123,StartTicks=612341234};
            var engine=FeatureEngine.Embedded();
            int entered=0,finished=0;
            bool busyObserved=false,closedDeferred=false,switched=false,finishedUi=false,offUi=false;
            int uiThread=Thread.CurrentThread.ManagedThreadId;
            string outcome=null;
            long start=-1,lastTick=0,maxGap=0;
            var watch=Stopwatch.StartNew();
            using(engine.Store)
            using(var form=new MainForm(engine,target))
            using(var heartbeat=new System.Windows.Forms.Timer{Interval=25}){
                form.StartPosition=FormStartPosition.Manual;form.Location=Point.Empty;form.ShowInTaskbar=false;form.Opacity=0;
                var selection=(ComboBox)Field(form,"target");
                var running=(Label)Field(form,"running");
                Set(form,"smokeModDraft","fixture-draft");
                Set(form,"processFixture",new Func<string,GameProcessState>(path=>{
                    var state=new GameProcessState();
                    if(TargetPath.Same(Path.GetFullPath(path),Path.GetFullPath(target))&&(failure||Volatile.Read(ref finished)==0))
                        state.Matches.Add(oldEntry);
                    else if(TargetPath.Same(Path.GetFullPath(path),Path.GetFullPath(alternate)))
                        state.Matches.Add(new GameProcessEntry{Id=11124,StartTicks=612341235});
                    return state;
                }));
                Set(form,"terminateFixture",new Action<string,IEnumerable<GameProcessEntry>>((path,entries)=>{
                    var entry=entries.Single();
                    if(!TargetPath.Same(TargetPath.Resolve(path),TargetPath.Resolve(target))||entry.Id!=11123||entry.StartTicks!=612341234)
                        throw new Exception("Termination received a different file or process identity.");
                    offUi=Thread.CurrentThread.ManagedThreadId!=uiThread;
                    Interlocked.Increment(ref entered);
                    try{
                        Thread.Sleep(2000);
                        if(failure)throw new IOException("Injected termination failure.");
                    }finally{Volatile.Write(ref finished,1);}
                }));
                form.Shown+=(s,e)=>{
                    heartbeat.Start();
                    form.BeginInvoke(new Action(()=>Invoke(form,"TerminateGame")));
                };
                heartbeat.Tick+=(s,e)=>{
                    long now=watch.ElapsedMilliseconds;
                    if(start>=0)maxGap=Math.Max(maxGap,now-lastTick);
                    lastTick=now;
                    if(Volatile.Read(ref entered)==1&&Volatile.Read(ref finished)==0&&!busyObserved){
                        busyObserved=!(ButtonEnabled(form,"apply")||ButtonEnabled(form,"terminate")||
                            ButtonEnabled(form,"restoreStock")||selection.Enabled);
                        if(scenario=="duplicate"){Invoke(form,"TerminateGame");Invoke(form,"Change",false);}
                        if(closing){form.Close();closedDeferred=!form.IsDisposed&&form.UseWaitCursor;}
                        if(changedDuring){selection.Text=alternate;switched=true;}
                    }
                    EnumThreadWindows(GetCurrentThreadId(),(window,ignored)=>{
                        if(GetWindow(window,4)!=form.Handle)return true;
                        var title=new StringBuilder(80);
                        GetWindowText(window,title,title.Capacity);
                        string caption=title.ToString();
                        if(start<0&&caption=="强行终止游戏"){
                            if(changedBefore){selection.Text=alternate;switched=true;}
                            start=lastTick=watch.ElapsedMilliseconds;
                            PostMessage(window,0x111,new IntPtr(cancelled?7:6),IntPtr.Zero);
                        }else if(caption=="未能终止游戏"){
                            outcome=caption;PostMessage(window,0x10,IntPtr.Zero,IntPtr.Zero);
                        }
                        return true;
                    },IntPtr.Zero);
                    if(start>=0&&!form.UseWaitCursor&&
                        (failure||changedBefore?outcome!=null:cancelled?now-start>100:Volatile.Read(ref finished)==1&&
                            (changedDuring?selection.Text==alternate&&running.Text.Contains("11124"):running.Text.Contains("未运行")))){
                        if(failure&&(!running.Text.Contains("11123")||!ButtonEnabled(form,"terminate")))
                            throw new Exception("The failed operation did not restore the live process status and retry control.");
                        if(!switched&&(string)Field(form,"smokeModDraft")!="fixture-draft")
                            throw new Exception("Process completion replaced an unrelated settings draft.");
                        finishedUi=true;form.Close();
                    }else if(now>15000)form.Close();
                };
                Application.Run(form);
            }
            if(start<0||!closing&&!finishedUi||closing&&!closedDeferred)
                throw new Exception("Termination did not settle: "+scenario+", confirmation="+start+", entered="+entered+", outcome="+outcome);
            if(entered!=(cancelled||changedBefore?0:1)||switched!=(changedBefore||changedDuring))
                throw new Exception("Unexpected termination entry: "+scenario);
            if(PatchEngine.Hash(File.ReadAllBytes(target))!=EmbeddedStock.Sha256||PatchEngine.Hash(File.ReadAllBytes(alternate))!=EmbeddedStock.Sha256)
                throw new Exception("The termination control changed fixture files.");
            return new{scenario,maxUiIntervalMs=maxGap,workerOffUi=offUi,busyObserved,closedDeferred,didTerminate=entered!=0,outcome};
        }
        static bool ButtonEnabled(MainForm form,string field){return ((Button)Field(form,field)).Enabled;}
        public static string MeasureTermination(string root){
            HostOperationTiming.VerificationLogDirectory=root;
            return PatchEngine.Serializer().Serialize(RunTerminationOne(Path.Combine(root,"normal"),"normal"));
        }
        public static string ExerciseTermination(string root){
            HostOperationTiming.VerificationLogDirectory=root;
            var records=new List<object>();
            foreach(string scenario in new[]{"cancel","duplicate","close","failure","changed-before-confirmation","changed-during-operation"})
                records.Add(RunTerminationOne(Path.Combine(root,scenario),scenario));
            return PatchEngine.Serializer().Serialize(records);
        }
    }
}
