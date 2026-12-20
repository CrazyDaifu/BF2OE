using System;
using System.ComponentModel;
using System.Drawing;
using System.Windows.Forms;
namespace BF2Patcher {
    internal sealed class PythonRuntimeUpgradeDialog : Form {
        internal const string CompatibilityWarning =
            "升级兼容风险\r\n"+
            "同一 BF2.exe 启动的所有模组都会使用 Python 2.7。旧模组可能在进图、换图或触发游戏事件时遇到脚本错误。\r\n"+
            "只有 Python 2.3 字节码（.pyc 或 .pyo）的模组需要源码或重新编译的 2.7 文件。原生 .pyd 需匹配 BF2-CPython 的 x86 接口，随包运行时缺少 _multiprocessing、_ssl 等扩展。\r\n"+
            "建议仅在模组明确需要 2.7 时启用。遇到兼容问题可在此切回游戏自带的 Python 2.3.4。";
        internal const string InstallExplanation =
            "请先正常退出游戏。运行时安装在 BF2OE.CPython27 目录，游戏根目录的运行时文件保留。";
        readonly string executable;
        string physicalExecutable;
        readonly Func<byte[],byte[]> rebuildWithoutPython;
        readonly Func<byte[],byte[]> rebuildWithPython;
        readonly bool? requestedInstall;
        readonly Label status=new Label{AutoSize=true,MaximumSize=new Size(720,0)};
        readonly Label root=new Label{AutoSize=true,MaximumSize=new Size(720,0),ForeColor=Color.DimGray};
        readonly Button install=new Button{Name="pythonInstall",Text="Install optional CPython 2.7",Width=220,Height=34};
        readonly Button restore=new Button{Name="pythonRestore",Text="切回 Python 2.3",Width=190,Height=34};
        readonly Button refresh=new Button{Text="Refresh status",Width=130,Height=34};
        readonly Button cancel=new Button{Text="Cancel check",Width=130,Height=34,Enabled=false};
        readonly Timer statusTimer=new Timer{Interval=1000};
        BackgroundWorker inspectionWorker;
        DateTime inspectionStartedUtc;
        string inspectionStage="starting";
        PythonRuntimeStatus current;
        bool inspectionBusy,changeBusy,closeAfterChange;
        internal bool WriteAttempted {get;private set;}
        internal string ResultMessage {get;private set;}
        internal bool ResultFailed {get;private set;}

        internal PythonRuntimeUpgradeDialog(string gameExecutable,Func<byte[],byte[]> routeDisableBuild=null,Func<byte[],byte[]> routeEnableBuild=null,bool? installChoice=null){
            executable=gameExecutable;rebuildWithoutPython=routeDisableBuild;rebuildWithPython=routeEnableBuild;Text="BF2 game Python runtime";ClientSize=new Size(780,570);StartPosition=FormStartPosition.CenterParent;FormBorderStyle=FormBorderStyle.FixedDialog;MinimizeBox=false;MaximizeBox=false;Font=new Font("Microsoft YaHei UI",9.5f);
            Name="pythonRuntimeUpgradeDialog";
            requestedInstall=installChoice;
            string heading="Optional private Python 2.7 • Manual install • Stock Python 2.3 by default";
            string explanation="The private CPython runtime is stored in the assembly-named BF2OE.CPython27 folder. If enabled, BF2.exe and every mod loaded in that BF2 process share the new interpreter. Other BF2.exe copies are unaffected. The game's root dice_py.dll and sqlite3.dll are preserved. The x86 VC90 runtime is checked in WinSxS and is never copied.";
            if(requestedInstall.HasValue){
                Text=heading=requestedInstall.Value?"安装私有 Python 2.7":"切回游戏自带的 Python 2.3.4";
                install.Visible=requestedInstall.Value;restore.Visible=!requestedInstall.Value;
                install.Text="确认安装 Python 2.7";restore.Text="确认切回 Python 2.3.4";
                refresh.Text="重新检查";cancel.Text="取消检查";
                explanation=requestedInstall.Value
                    ?InstallExplanation
                    :"请先正常退出游戏。BF2.exe 将按当前设置重建。清单中识别到的 BF2OE 2.7 依赖将停用，其他内容保留。私有 2.7 缓存和游戏根目录的运行时文件保留。";
            }
            var layout=new TableLayoutPanel{Dock=DockStyle.Fill,Padding=new Padding(18),ColumnCount=1,RowCount=6,AutoSize=false};
            layout.RowStyles.Add(new RowStyle(SizeType.AutoSize));layout.RowStyles.Add(new RowStyle(SizeType.AutoSize));layout.RowStyles.Add(new RowStyle(SizeType.Percent,100));layout.RowStyles.Add(new RowStyle(SizeType.AutoSize));layout.RowStyles.Add(new RowStyle(SizeType.AutoSize));layout.RowStyles.Add(new RowStyle(SizeType.AutoSize));
            layout.Controls.Add(new Label{Text=heading,AutoSize=true,Font=new Font(Font,FontStyle.Bold)},0,0);
            layout.Controls.Add(root,0,1);
            var statusPanel=new Panel{Dock=DockStyle.Fill,AutoScroll=true,BorderStyle=BorderStyle.FixedSingle,Padding=new Padding(10)};
            status.Dock=DockStyle.Top;statusPanel.Controls.Add(status);layout.Controls.Add(statusPanel,0,2);
            layout.Controls.Add(new Label{AutoSize=true,MaximumSize=new Size(720,0),Text=explanation},0,3);
            if(requestedInstall!=false)
                layout.Controls.Add(new Label{Name="pythonCompatibilityWarning",AutoSize=true,MaximumSize=new Size(720,0),
                    ForeColor=Color.DarkRed,Text=CompatibilityWarning,Margin=new Padding(3,8,3,6)},0,4);
            var buttons=new FlowLayoutPanel{AutoSize=true,FlowDirection=FlowDirection.LeftToRight,WrapContents=true};buttons.Controls.Add(install);buttons.Controls.Add(restore);buttons.Controls.Add(refresh);buttons.Controls.Add(cancel);layout.Controls.Add(buttons,0,5);Controls.Add(layout);
            install.Click+=(s,e)=>InstallRuntime();restore.Click+=(s,e)=>RestoreRuntime();refresh.Click+=(s,e)=>RefreshStatus();cancel.Click+=(s,e)=>CancelInspection();
            statusTimer.Tick+=(s,e)=>RefreshElapsedStatus();statusTimer.Start();
            RefreshStatus();
        }
        void RefreshStatus(){
            if(inspectionBusy||changeBusy||IsDisposed||Disposing)return;
            current=null;inspectionBusy=true;install.Enabled=false;restore.Enabled=false;refresh.Enabled=false;cancel.Enabled=true;inspectionStartedUtc=DateTime.UtcNow;inspectionStage="resolving BF2.exe";
            string selected=physicalExecutable??executable;
            root.Text="Game folder: "+System.IO.Path.GetDirectoryName(selected);status.ForeColor=Color.DimGray;status.Text="Checking game Python status…\r\nStage: "+inspectionStage;
            var worker=new BackgroundWorker{WorkerSupportsCancellation=true,WorkerReportsProgress=true};inspectionWorker=worker;
            worker.DoWork+=(sender,args)=>{
                var currentWorker=(BackgroundWorker)sender;
                var context=new PythonRuntimeInspectionContext(()=>currentWorker.CancellationPending,stage=>currentWorker.ReportProgress(0,stage));
                args.Result=PythonRuntimeUpgradeService.Inspect(selected,context,rebuildWithPython);
            };
            worker.ProgressChanged+=(sender,args)=>{
                if(IsDisposed||Disposing||inspectionWorker!=worker)return;
                inspectionStage=Convert.ToString(args.UserState);
                status.Text="Checking game Python status…\r\nStage: "+inspectionStage;
            };
            worker.RunWorkerCompleted+=(sender,args)=>{
                worker.Dispose();inspectionBusy=false;inspectionWorker=null;
                if(IsDisposed||Disposing)return;
                refresh.Enabled=true;cancel.Enabled=false;
                if(args.Error!=null){status.ForeColor=args.Error is TimeoutException?Color.DarkOrange:args.Error is OperationCanceledException?Color.DimGray:Color.Firebrick;status.Text=(args.Error is OperationCanceledException?"Check cancelled.":"Status check failed: "+args.Error.GetType().Name+" — "+args.Error.Message)+"\r\nLast stage: "+inspectionStage;install.Enabled=false;restore.Enabled=false;}
                else{
                    current=args.Result as PythonRuntimeStatus;
                    if(current==null){status.ForeColor=Color.Firebrick;status.Text="Status check returned no result.";install.Enabled=false;restore.Enabled=false;}
                    else{
                        physicalExecutable=System.IO.Path.Combine(current.Root,"BF2.exe");
                        root.Text="Game folder: "+current.Root;
                        status.Text=current.State+Environment.NewLine+Environment.NewLine+current.Details+Environment.NewLine+Environment.NewLine+
                            "VC90 x86 redirect: "+(current.CrtReady?current.CrtRedirect:current.IsInstalled?"回退无需此运行库":"未确认");
                        if(current.CanRestore&&rebuildWithoutPython==null)status.Text+=Environment.NewLine+Environment.NewLine+"当前窗口缺少按设置重建 BF2.exe 的入口。";
                        status.ForeColor=current.IsInstalled?Color.DarkGreen:current.UnmanagedRuntimeAssets||!current.CanInstall?Color.DarkOrange:Color.DimGray;
                        install.Enabled=requestedInstall!=false&&current.CanInstall&&!current.IsInstalled&&rebuildWithPython!=null;restore.Enabled=requestedInstall!=true&&current.CanRestore&&rebuildWithoutPython!=null;
                    }
                }
            };
            worker.RunWorkerAsync();
        }
        void RefreshElapsedStatus(){
            if(!inspectionBusy||IsDisposed)return;
            double seconds=(DateTime.UtcNow-inspectionStartedUtc).TotalSeconds;
            if(seconds>=20)status.Text="Status check has exceeded 20 seconds; waiting for the current filesystem operation to return.\r\nLast stage: "+inspectionStage+"\r\nCancel requests cooperative cancellation; a blocked file operation cannot be interrupted safely.";
        }
        void CancelInspection(){if(inspectionWorker!=null&&inspectionWorker.IsBusy){cancel.Enabled=false;status.Text="Cancellation requested; finishing the current status check safely…\r\nLast stage: "+inspectionStage;inspectionWorker.CancelAsync();}}
        void InstallRuntime(){
            if(inspectionBusy||changeBusy||current==null||!current.CanInstall||current.IsInstalled||rebuildWithPython==null)return;
            string physicalPath=physicalExecutable;
            string expectedHash=current.ExecutableSha256;
            string warning=UiLanguage.Translate(InstallExplanation)+Environment.NewLine+Environment.NewLine+
                UiLanguage.Translate(CompatibilityWarning)+Environment.NewLine+Environment.NewLine+physicalPath;
            if(!requestedInstall.HasValue&&UiLanguage.MessageBox(this,warning,"确认安装 Python 2.7",MessageBoxButtons.YesNo,MessageBoxIcon.Warning,MessageBoxDefaultButton.Button2)!=DialogResult.Yes)return;
            StartRuntimeChange("python-install","Installing the private Python runtime…","CPython 2.7","CPython upgrade not completed",
                ()=>PythonRuntimeUpgradeService.Install(physicalPath,true,expectedHash,rebuildWithPython));
        }
        void RestoreRuntime(){
            if(inspectionBusy||changeBusy||current==null||!current.CanRestore||rebuildWithoutPython==null)return;
            string physicalPath=physicalExecutable;
            string expectedHash=current.ExecutableSha256;
            string warning="切回游戏自带的 Python 2.3.4？\r\n\r\n目标："+physicalPath+
                "\r\n\r\nBF2.exe 将按当前设置重建。若清单包含 BF2OE 的 2.7 依赖，恢复事务会停用此依赖并保留其他内容。"+
                "\r\n私有 2.7 缓存和游戏根目录的运行时文件都会保留。请先正常退出游戏。";
            if(!requestedInstall.HasValue&&UiLanguage.MessageBox(this,warning,"Disable private Python route",MessageBoxButtons.YesNo,MessageBoxIcon.Warning,MessageBoxDefaultButton.Button2)!=DialogResult.Yes)return;
            StartRuntimeChange("python-disable","Disabling the private Python route…","Python runtime disabled","Python restore not completed",
                ()=>PythonRuntimeUpgradeService.DisablePrivateRoute(physicalPath,rebuildWithoutPython,expectedHash));
        }
        void StartRuntimeChange(string operation,string progress,string successTitle,string errorTitle,Func<string> run){
            if(changeBusy||inspectionBusy||IsDisposed||Disposing)return;
            changeBusy=true;WriteAttempted=true;UseWaitCursor=true;
            install.Enabled=restore.Enabled=refresh.Enabled=cancel.Enabled=false;
            status.ForeColor=Color.DimGray;status.Text=progress;
            var worker=new BackgroundWorker{WorkerReportsProgress=true};
            var timing=new HostOperationTiming(operation,(phase,index,count)=>{
                string stage;
                switch(phase){
                    case "staging":stage="Staging new files";break;
                    case "publish-and-verify":stage="Writing and verifying files";break;
                    case "rollback":stage="Rolling back files";break;
                    default:return;
                }
                worker.ReportProgress(0,count>0?stage+" ("+index+"/"+count+")":stage);
            });
            worker.DoWork+=(sender,args)=>{
                using(timing.EnterWorker())args.Result=run();
            };
            worker.ProgressChanged+=(sender,args)=>{
                if(!IsDisposed&&!Disposing&&changeBusy)status.Text=progress+Environment.NewLine+Convert.ToString(args.UserState);
            };
            Action<string,Exception> complete=(result,error)=>{
                worker.Dispose();
                changeBusy=false;
                System.Threading.ThreadPool.QueueUserWorkItem(ignored=>timing.Write(error==null?"succeeded":"failed"));
                if(IsDisposed||Disposing)return;
                UseWaitCursor=false;current=null;
                if(requestedInstall.HasValue){
                    ResultFailed=error!=null;
                    ResultMessage=ResultFailed?error.Message:result;
                    Close();
                    return;
                }
                if(error!=null)
                    UiLanguage.MessageBox(this,error.Message,errorTitle,MessageBoxButtons.OK,MessageBoxIcon.Error);
                else if(!closeAfterChange)
                    UiLanguage.MessageBox(this,result,successTitle,MessageBoxButtons.OK,MessageBoxIcon.Information);
                if(closeAfterChange)Close();
                else RefreshStatus();
            };
            worker.RunWorkerCompleted+=(sender,args)=>complete(args.Error==null?(string)args.Result:null,args.Error);
            try{worker.RunWorkerAsync();}
            catch(Exception ex){complete(null,ex);}
        }
        protected override void OnFormClosing(FormClosingEventArgs e){
            base.OnFormClosing(e);
            if(changeBusy&&(e.CloseReason==CloseReason.UserClosing||e.CloseReason==CloseReason.FormOwnerClosing)){
                closeAfterChange=true;e.Cancel=true;
            }
        }
        protected override void OnFormClosed(FormClosedEventArgs e){
            statusTimer.Stop();
            if(inspectionWorker!=null&&inspectionWorker.IsBusy)inspectionWorker.CancelAsync();
            base.OnFormClosed(e);
        }
        protected override void Dispose(bool disposing){
            if(disposing)statusTimer.Dispose();
            base.Dispose(disposing);
        }
    }
}
