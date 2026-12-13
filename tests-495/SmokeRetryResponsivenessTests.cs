using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using System.Windows.Forms;

namespace BF2Patcher {
    public static class SmokeRetryResponsivenessTests {
        const BindingFlags Private=BindingFlags.NonPublic|BindingFlags.Instance;
        delegate bool EnumWindow(IntPtr window,IntPtr parameter);
        [DllImport("user32.dll")]static extern bool EnumThreadWindows(uint thread,EnumWindow action,IntPtr parameter);
        [DllImport("user32.dll")]static extern IntPtr GetWindow(IntPtr window,uint command);
        [DllImport("user32.dll",CharSet=CharSet.Unicode)]static extern int GetClassName(IntPtr window,StringBuilder text,int capacity);
        [DllImport("user32.dll",CharSet=CharSet.Unicode)]static extern int GetWindowText(IntPtr window,StringBuilder text,int capacity);
        [DllImport("user32.dll")]static extern bool PostMessage(IntPtr window,uint message,IntPtr wParam,IntPtr lParam);
        [DllImport("kernel32.dll")]static extern uint GetCurrentThreadId();

        static T Field<T>(MainForm form,string field){return (T)typeof(MainForm).GetField(field,Private).GetValue(form);}
        static void Set(MainForm form,string field,object value){typeof(MainForm).GetField(field,Private).SetValue(form,value);}
        static void Invoke(MainForm form,string method,params object[] args){typeof(MainForm).GetMethod(method,Private).Invoke(form,args);}
        static void Require(bool condition,string detail){if(!condition)throw new InvalidOperationException(detail);}
        static string CreateTarget(FeatureEngine engine,string root,Settings settings){
            Directory.CreateDirectory(root);
            string exe=Path.Combine(root,"BF2.exe");
            File.WriteAllBytes(exe,engine.Configure(EmbeddedStock.Read(),settings));
            return exe;
        }
        static string Archive(string game,string mod){
            return Path.Combine(Path.GetDirectoryName(game),"BF2OE","resources","smoke",mod+".zip");
        }
        static object Exercise(string root,string scenario,bool baseline){
            bool failure=scenario=="failure"||scenario=="close-after-failure";
            bool close=scenario=="close"||scenario=="close-after-failure";
            bool switchTarget=scenario=="target-changed";
            var engine=FeatureEngine.Embedded();
            using(engine.Store){
                var saved=new Settings{SmokeEnabled=false,SmokeTargetMod="saved-mod",
                    SmokeUserNames=SmokeNamesDocument.Write(new[]{"fixture_saved"}),HudWidescreenMode=0,
                    AiEnhancementEnabled=false,AudioEnhancementEnabled=false};
                string target=CreateTarget(engine,Path.Combine(root,"a"),saved);
                string alternate=switchTarget?CreateTarget(engine,Path.Combine(root,"b"),
                    new Settings{SmokeEnabled=true,SmokeTargetMod="other-mod",HudWidescreenMode=0,
                        AiEnhancementEnabled=false,AudioEnhancementEnabled=false}):null;
                string archive=Archive(target,saved.SmokeTargetMod),original=PatchEngine.Hash(File.ReadAllBytes(target));
                string alternateHash=switchTarget?PatchEngine.Hash(File.ReadAllBytes(alternate)):null;
                Directory.CreateDirectory(Path.GetDirectoryName(archive));
                File.WriteAllBytes(archive,new byte[]{1});
                int uiThread=Thread.CurrentThread.ManagedThreadId,resourceThread=0,calls=0,finished=0;
                string calledPath=null,calledMod=null,calledNames=null;
                bool calledEnabled=true,attempted=false,closeDeferred=false,expired=false,checkedB=false;
                long clicked=-1,firstPaint=-1,lastTick=0,maxGap=0,completed=0;
                string dialog=null;
                var watch=Stopwatch.StartNew();
                using(var form=new MainForm(engine,target))
                using(var heartbeat=new System.Windows.Forms.Timer{Interval=25}){
                    form.ShowInTaskbar=false;form.Opacity=0;form.Location=Point.Empty;form.StartPosition=FormStartPosition.Manual;
                    var apply=Field<Button>(form,"apply");var selected=Field<ComboBox>(form,"target");
                    var retry=Field<Button>(form,"smokeRetry");var restore=Field<Button>(form,"restoreStock");
                    Set(form,"smokeEnabledDraft",true);Set(form,"smokeModDraft","draft-mod");
                    Invoke(form,"UpdateActions");
                    Set(form,"smokeResourceApply",new Func<string,string,string,bool,string>((path,mod,names,enabled)=>{
                        resourceThread=Thread.CurrentThread.ManagedThreadId;
                        calledPath=path;calledMod=mod;calledNames=names;calledEnabled=enabled;
                        Interlocked.Increment(ref calls);
                        try{
                            Thread.Sleep(2000);
                            if(failure)throw new IOException("fixture retry failed");
                            File.Delete(archive);
                            return "fixture retry completed";
                        }finally{Interlocked.Exchange(ref finished,1);}
                    }));
                    apply.Paint+=(s,e)=>{if(clicked>=0&&firstPaint<0&&form.UseWaitCursor)firstPaint=watch.ElapsedMilliseconds-clicked;};
                    heartbeat.Tick+=(s,e)=>{
                        if(clicked<0)return;
                        long now=watch.ElapsedMilliseconds;
                        maxGap=Math.Max(maxGap,now-lastTick);lastTick=now;
                        if(now-clicked>12000){expired=true;form.Close();return;}
                        if(form.UseWaitCursor&&firstPaint<0)apply.Refresh();
                        if(!baseline&&!attempted&&Volatile.Read(ref calls)==1&&Volatile.Read(ref finished)==0){
                            attempted=true;
                            Require(!selected.Enabled&&!apply.Enabled&&!retry.Enabled&&!restore.Enabled,"busy-retry-mutual-exclusion");
                            if(scenario=="duplicate"){
                                Invoke(form,"RetrySmokeResources");Invoke(form,"Change",false);Invoke(form,"RestoreStock");
                            }
                            if(close){form.Close();closeDeferred=!form.IsDisposed&&form.UseWaitCursor;}
                            if(switchTarget){selected.Text=alternate;Invoke(form,"RefreshState");}
                        }
                        EnumThreadWindows(GetCurrentThreadId(),(window,ignored)=>{
                            var caption=new StringBuilder(96);
                            if(GetWindow(window,4)==form.Handle&&GetClassName(window,caption,caption.Capacity)>0&&caption.ToString()=="#32770"){
                                GetWindowText(window,caption,caption.Capacity);dialog=caption.ToString();
                                PostMessage(window,0x10,IntPtr.Zero,IntPtr.Zero);
                            }
                            return true;
                        },IntPtr.Zero);
                        if(Volatile.Read(ref finished)==1&&!form.UseWaitCursor){
                            if(close)return;
                            if(switchTarget){
                                Require(Field<FeatureInspection>(form,"inspection")==null&&Field<string>(form,"observedSmokeStatus").Contains("选择游戏文件")&&
                                    !apply.Enabled&&!apply.Text.Contains("重试"),"stale-retry-published-to-new-target");
                                Invoke(form,"RefreshState");
                                checkedB=selected.Text==alternate&&Field<string>(form,"observedSmokeStatus").Contains("尚未准备");
                            }else{
                                bool observed=Field<bool>(form,"observedSmokePending");
                                if(Field<bool>(form,"smokeObservationBusy")||observed!=failure||dialog==null)return;
                                Require(Field<bool>(form,"smokeEnabledDraft")&&Field<string>(form,"smokeModDraft")=="draft-mod","retry-reset-unapplied-draft");
                            }
                            completed=now-clicked;form.Close();
                        }
                    };
                    form.Shown+=(s,e)=>{
                        heartbeat.Start();
                        form.BeginInvoke(new Action(()=>{clicked=lastTick=watch.ElapsedMilliseconds;Invoke(form,"RetrySmokeResources");}));
                    };
                    Application.Run(form);
                }
                if(close)completed=watch.ElapsedMilliseconds-clicked;
                Require(!expired&&completed>=2000&&calls==1&&Volatile.Read(ref finished)==1,"retry-did-not-complete-once: "+scenario);
                Require(TargetPath.Same(calledPath,TargetPath.Resolve(target))&&calledMod==saved.SmokeTargetMod&&
                    calledNames==saved.SmokeUserNames&&calledEnabled==saved.SmokeEnabled,"retry-did-not-use-saved-configuration");
                Require(File.Exists(archive)==failure&&PatchEngine.Hash(File.ReadAllBytes(target))==original,"unexpected-owned-target-state");
                if(baseline)Require(resourceThread==uiThread&&maxGap>=1900,"synchronous-baseline-did-not-block");
                else Require(resourceThread!=uiThread&&attempted&&firstPaint>=0&&maxGap<1000,"background-candidate-blocked-ui");
                if(close)Require(closeDeferred,"retry-did-not-defer-close");
                if(switchTarget)Require(checkedB&&dialog==null&&PatchEngine.Hash(File.ReadAllBytes(alternate))==alternateHash,"target-switch-mixed-retry-state");
                else Require(dialog==(failure?"烟雾资源未完成":close?null:"烟雾资源"),"unexpected-dialog: "+dialog);
                return new{scenario,clickToBusyPaintMs=firstPaint,maxUiIntervalMs=maxGap,totalMs=completed,calls,closeDeferred};
            }
        }

        public static string Run(string emptyFixtureRoot,bool baseline){
            if(Directory.Exists(emptyFixtureRoot)&&Directory.GetFileSystemEntries(emptyFixtureRoot).Length!=0)
                throw new ArgumentException("Provide an empty, owned fixture directory.");
            Directory.CreateDirectory(emptyFixtureRoot);
            HostOperationTiming.VerificationLogDirectory=emptyFixtureRoot;
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            var results=new List<object>();
            var scenarios=baseline?new[]{"normal"}:new[]{"normal","duplicate","failure","target-changed","close","close-after-failure"};
            foreach(string scenario in scenarios)results.Add(Exercise(Path.Combine(emptyFixtureRoot,scenario),scenario,baseline));
            return PatchEngine.Serializer().Serialize(results);
        }
    }
}
