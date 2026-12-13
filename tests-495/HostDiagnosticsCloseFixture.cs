using System;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Windows.Forms;

namespace BF2Patcher {
    public static class HostDiagnosticsCloseFixture {
        const BindingFlags Private=BindingFlags.Instance|BindingFlags.NonPublic;
        static void HideFromDesktop(Form window){
            window.StartPosition=FormStartPosition.Manual;
            window.Location=Point.Empty;
            window.ShowInTaskbar=false;
            window.Opacity=0;
        }
        static void Check(bool condition,string message){if(!condition)throw new InvalidOperationException(message);}

        static object Exercise(string root,bool fileOperation){
            Directory.CreateDirectory(root);
            string target=Path.Combine(root,"BF2.exe");
            File.WriteAllBytes(target,EmbeddedStock.Read());
            var engine=FeatureEngine.Embedded();
            var watch=Stopwatch.StartNew();
            int heartbeatCount=0,activeHeartbeatCount=0,mainClosed=0;
            int[] requests={0,0},closed={0,0};
            string errorLog=null;
            long[] releaseAt={0,0},closedAt={0,0};
            bool[] released={false,false};
            long firstDispatch=-1,mainClosedAt=-1,fileSettledAt=-1,firstCloseAt=-1;
            bool repeatSent=false;
            using(engine.Store)
            using(var main=new MainForm(engine,target))
            using(var errors=new FullscreenErrorForm(target,Path.Combine(root,"errors")))
            using(var state=new RuntimeDiagnosticsDialog(target,Path.Combine(root,"runtime")))
            using(var heartbeat=new Timer{Interval=25}){
                Form[] children={errors,state};
                typeof(MainForm).GetField("fullscreenErrorForm",Private).SetValue(main,errors);
                typeof(MainForm).GetField("runtimeDiagnosticsDialog",Private).SetValue(main,state);
                var setBusy=typeof(MainForm).GetMethod("SetApplyBusy",Private);
                HideFromDesktop(main);
                for(int i=0;i<children.Length;i++){
                    int index=i;
                    HideFromDesktop(children[i]);
                    children[i].FormClosing+=(s,e)=>{
                        if(e.CloseReason!=CloseReason.UserClosing)return;
                        requests[index]++;
                        if(!released[index]){
                            Check(requests[index]==1,"The host repeated a diagnostic close while it was pending.");
                            e.Cancel=true;
                            if(releaseAt[index]==0)releaseAt[index]=watch.ElapsedMilliseconds+(index==0?450:1100);
                        }
                    };
                    children[i].FormClosed+=(s,e)=>{closed[index]++;closedAt[index]=watch.ElapsedMilliseconds;};
                }
                main.Shown+=(s,e)=>{
                    foreach(var child in children)child.Show(main);
                    errors.StartMonitoring();
                    Check(errors.IsMonitoring,"The isolated error monitor did not start.");
                    ((CheckBox)typeof(RuntimeDiagnosticsDialog).GetField("inputEnabled",Private).GetValue(state)).Checked=false;
                    state.StartMonitoring();
                    Check(state.IsMonitoring,"The isolated exit monitor did not start.");
                    errorLog=Path.Combine(errors.LogDirectory,"events.jsonl");
                    if(fileOperation)setBusy.Invoke(main,new object[]{true,"文件操作夹具"});
                    heartbeat.Start();
                    main.BeginInvoke(new Action(()=>{
                        firstCloseAt=watch.ElapsedMilliseconds;
                        var dispatch=Stopwatch.StartNew();
                        main.Close();
                        firstDispatch=dispatch.ElapsedMilliseconds;
                    }));
                };
                main.FormClosed+=(s,e)=>{
                    Check(errorLog!=null&&File.ReadLines(errorLog).Count(line=>line.Contains("\"Kind\":\"monitor_stop\""))==1,
                        "The main window closed before the error monitor's final record was written.");
                    Check(!state.IsMonitoring,"The main window closed while the exit monitor was still active.");
                    mainClosed++;mainClosedAt=watch.ElapsedMilliseconds;heartbeat.Stop();
                };
                heartbeat.Tick+=(s,e)=>{
                    long now=watch.ElapsedMilliseconds;
                    if(firstCloseAt<0)return;
                    if(fileOperation&&fileSettledAt<0){
                        Check(requests[0]==0&&requests[1]==0,"An owned window started closing before the file transaction settled.");
                        Check(errors.IsMonitoring&&state.IsMonitoring,"An owned monitor stopped before the file transaction settled.");
                        activeHeartbeatCount++;
                        if(now-firstCloseAt>=325){
                            fileSettledAt=now;
                            setBusy.Invoke(main,new object[]{false,""});
                            main.Close();
                        }
                    }else{
                        heartbeatCount++;
                        if(releaseAt[0]!=0&&!repeatSent){repeatSent=true;main.Close();}
                    }
                    for(int i=0;i<children.Length;i++)
                        if(!released[i]&&releaseAt[i]!=0&&now>=releaseAt[i]){
                            released[i]=true;
                            children[i].Close();
                        }
                    if(now-firstCloseAt>6000)throw new TimeoutException("The host did not finish closing both diagnostic windows.");
                };
                Application.Run(main);
            }
            Check(firstDispatch>=0&&firstDispatch<500&&heartbeatCount>=15,"The host message loop stopped during diagnostic shutdown.");
            Check(requests[0]>=2&&requests[1]>=2&&closed[0]==1&&closed[1]==1&&mainClosed==1,
                "A diagnostic close or the final host close was dropped or delivered more than once.");
            Check(mainClosedAt>=closedAt[0]&&mainClosedAt>=closedAt[1],"The host closed before the last diagnostic window.");
            if(fileOperation)Check(activeHeartbeatCount>=5&&fileSettledAt>firstCloseAt,"The existing file-operation close deferral was lost.");
            return new{fileOperation,firstDispatchMs=firstDispatch,callbacksWhileWaiting=heartbeatCount,
                callbacksWhileFileBusy=activeHeartbeatCount,allClosedAfterMs=mainClosedAt-firstCloseAt};
        }
        public static string Run(string root){
            return PatchEngine.Serializer().Serialize(new[]{Exercise(Path.Combine(root,"owned"),false),Exercise(Path.Combine(root,"file-then-owned"),true)});
        }
    }
}
