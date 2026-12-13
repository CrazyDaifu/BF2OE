using System;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Runtime.InteropServices;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace BF2Patcher {
    // Explicitly opt-in, independent of the persisted game-feature settings.
    public sealed class RuntimeDiagnosticsDialog : Form {
        const int BeforeHotkey=0x6441,AfterHotkey=0x6442;
        const int HotkeyMessage=0x0312;
        const uint ShiftNoRepeat=0x4004;
        [DllImport("user32.dll",SetLastError=true)] static extern bool RegisterHotKey(IntPtr window,int id,uint modifiers,uint key);
        [DllImport("user32.dll",SetLastError=true)] static extern bool UnregisterHotKey(IntPtr window,int id);
        readonly ExitDiagnosticsController exitController;
        readonly InputFocusDiagnosticsController inputController;
        readonly string directory;
        readonly CheckBox exitEnabled=new CheckBox{Name="exitDiagnosticsEnabled",Text="退出监测",Checked=true,AutoSize=true};
        readonly CheckBox inputEnabled=new CheckBox{Name="inputDiagnosticsEnabled",Text="Alt+Tab 输入诊断",Checked=true,AutoSize=true};
        readonly Button start=new Button{Name="startDiagnostics",Text="开始",AutoSize=true};
        readonly Button stop=new Button{Name="stopDiagnostics",Text="停止",AutoSize=true};
        readonly Button markExit=new Button{Name="markExitDiagnostics",Text="退出标记",AutoSize=true};
        readonly Button export=new Button{Name="exportDiagnostics",Text="导出当前记录",AutoSize=true};
        readonly Button before=new Button{Name="inputBrokenSnapshot",Text="输入失灵快照",AutoSize=true};
        readonly Button after=new Button{Name="inputRecoveredSnapshot",Text="切回恢复快照",AutoSize=true};
        readonly Label status=new Label{Name="runtimeDiagnosticsStatus",Text="尚未开始。",AutoSize=true};
        readonly TextBox log=new TextBox{Multiline=true,ReadOnly=true,Dock=DockStyle.Fill,ScrollBars=ScrollBars.Vertical};
        readonly Timer timer=new Timer{Interval=250};
        bool closing,beforeRegistered,afterRegistered,wasRunning;
        bool closeRequested,closeReady;
        Task stopTask,disposeTask;
        public bool IsMonitoring {get{return exitController.IsRunning||inputController.IsRunning;}}
        public string LogDirectory {get{return directory;}}
        public string TargetPath {get;private set;}
        public RuntimeDiagnosticsDialog(string exePath,string outputRoot){
            TargetPath=Path.GetFullPath(exePath);
            directory=Path.Combine(Path.GetFullPath(outputRoot),DateTime.UtcNow.ToString("yyyyMMdd-HHmmss")+"-"+Guid.NewGuid().ToString("N").Substring(0,8));
            exitController=new ExitDiagnosticsController(TargetPath,directory);
            inputController=new InputFocusDiagnosticsController(TargetPath,directory);
            Text="BF2状态监测 — "+ReleaseInfo.CandidateRevision;
            Font=new Font("Microsoft YaHei UI",10);AutoScaleMode=AutoScaleMode.Dpi;
            ClientSize=new Size(840,500);MinimumSize=new Size(650,400);StartPosition=FormStartPosition.CenterParent;
            var layout=new TableLayoutPanel{Dock=DockStyle.Fill,ColumnCount=1,RowCount=7,Padding=new Padding(12)};
            for(int row=0;row<6;row++)layout.RowStyles.Add(new RowStyle(SizeType.AutoSize));
            layout.RowStyles.Add(new RowStyle(SizeType.Percent,100));Controls.Add(layout);
            var instructions=new Label{AutoSize=true,MaximumSize=new Size(800,0),Text="勾选需要的诊断后点击一次“开始”，连接当前游戏，或等待所选 EXE 启动。请保持修改器打开，可最小化。\r\n输入失灵时先按 Shift+F10 保存快照，再 Alt+Tab；恢复后按 Shift+F11 再保存。\r\n输入记录附带最近一次弹药快照，无游戏模式记录。准备退出游戏时可点击“退出标记”。记录仅用于诊断，不会自动结束游戏或修改功能参数。关闭此窗口会停止监测。"};
            layout.Controls.Add(instructions,0,0);
            layout.Controls.Add(new TextBox{ReadOnly=true,Text=TargetPath,Dock=DockStyle.Fill},0,1);
            var options=new FlowLayoutPanel{Dock=DockStyle.Fill,AutoSize=true};options.Controls.Add(exitEnabled);options.Controls.Add(inputEnabled);layout.Controls.Add(options,0,2);
            var actions=new FlowLayoutPanel{Dock=DockStyle.Fill,AutoSize=true,WrapContents=true};
            foreach(Control control in new Control[]{start,stop,markExit,before,after,export})actions.Controls.Add(control);
            var open=new Button{Text="打开记录目录",AutoSize=true};actions.Controls.Add(open);layout.Controls.Add(actions,0,3);
            layout.Controls.Add(status,0,4);layout.Controls.Add(new TextBox{ReadOnly=true,Text=directory,Dock=DockStyle.Fill},0,5);layout.Controls.Add(log,0,6);
            layout.SizeChanged+=(sender,args)=>instructions.MaximumSize=new Size(Math.Max(200,layout.ClientSize.Width-layout.Padding.Horizontal),0);
            exitController.Status+=message=>OnUi(()=>Append("退出："+message));
            inputController.Status+=message=>OnUi(()=>Append("输入："+message));
            exitController.ReportReady+=path=>OnUi(()=>Append("退出记录已保存："+path));
            inputController.ReportReady+=path=>OnUi(()=>Append("输入记录已保存："+path));
            start.Click+=(sender,args)=>StartMonitoring();stop.Click+=(sender,args)=>StopMonitoring();
            markExit.Click+=(sender,args)=>{exitController.MarkExit();Append("已请求退出标记；这只是时间标记，请自行正常退出游戏。");};
            export.Click+=(sender,args)=>ExportSnapshot("manual");before.Click+=(sender,args)=>ExportSnapshot("input-broken-before-alt-tab");after.Click+=(sender,args)=>ExportSnapshot("input-recovered-after-alt-tab");
            open.Click+=(sender,args)=>{try{if(!Directory.Exists(directory))throw new DirectoryNotFoundException("尚未生成记录，请先开始诊断。");Process.Start(new ProcessStartInfo(directory){UseShellExecute=true});}catch(Exception ex){Append("打开目录失败："+ex.Message);}};
            timer.Tick+=(sender,args)=>UpdateState();timer.Start();UpdateState();
        }
        void OnUi(Action action){
            if(closing||IsDisposed||!IsHandleCreated)return;
            if(InvokeRequired){try{BeginInvoke(new Action(()=>{if(!closing&&!IsDisposed)action();}));}catch(InvalidOperationException){}}
            else action();
        }
        void Append(string message){
            status.Text=message;
            if(log.TextLength>60000)log.Text=log.Text.Substring(log.TextLength-30000);
            log.AppendText(DateTime.Now.ToString("HH:mm:ss")+" "+message+Environment.NewLine);
        }
        void UpdateState(){
            bool stopping=stopTask!=null;
            bool active=IsMonitoring;
            if(stopping){
                start.Enabled=stop.Enabled=exitEnabled.Enabled=inputEnabled.Enabled=false;
                markExit.Enabled=before.Enabled=after.Enabled=export.Enabled=false;
                return;
            }
            start.Enabled=!active&&(exitEnabled.Checked||inputEnabled.Checked);stop.Enabled=active;
            exitEnabled.Enabled=inputEnabled.Enabled=!active;
            markExit.Enabled=exitController.IsRunning;
            before.Enabled=after.Enabled=inputController.IsRunning;
            export.Enabled=active;
            if(wasRunning&&!active){ReleaseHotkeys();Append("监测已停止；已保存的记录保留在目录中。");}
            wasRunning=active;
        }
        public void StartMonitoring(){
            if(closing||stopTask!=null||IsMonitoring)return;
            if(!exitEnabled.Checked&&!inputEnabled.Checked){Append("请至少勾选一项诊断。");return;}
            try{
                if(exitEnabled.Checked)exitController.Start();
                if(inputEnabled.Checked)inputController.Start();
                if(inputController.IsRunning){
                    beforeRegistered=RegisterHotKey(Handle,BeforeHotkey,ShiftNoRepeat,(uint)Keys.F10);
                    afterRegistered=RegisterHotKey(Handle,AfterHotkey,ShiftNoRepeat,(uint)Keys.F11);
                    Append(beforeRegistered&&afterRegistered?"诊断已开始；输入快照热键 Shift+F10 / Shift+F11 可用。":"诊断已开始，但部分热键被占用；请使用本窗口快照按钮。");
                }else Append("退出监测已开始；等待所选游戏进程。");
            }catch(Exception ex){BeginStop("启动失败："+ex.Message);}
            UpdateState();
        }
        public void StopMonitoring(){BeginStop("正在停止监测并保存记录…");}
        void StopAndWait(){
            try{exitController.Stop();}
            finally{
                try{inputController.Stop();}
                finally{
                    exitController.WaitForStop();
                    inputController.WaitForStop();
                }
            }
        }
        void BeginStop(string message){
            if(closing||stopTask!=null)return;
            ReleaseHotkeys();
            Append(message);
            stopTask=Task.Run((Action)StopAndWait);
            stopTask.ContinueWith(finished=>{
                Exception error=finished.Exception;
                OnUi(()=>FinishStop(error));
            },TaskScheduler.Default);
            UpdateState();
        }
        void FinishStop(Exception error){
            if(closeRequested){
                if(error!=null)Append("停止监测失败："+error.GetBaseException().Message);
                QueueControllerDisposal().ContinueWith(finished=>{
                    Exception disposeError=finished.Exception;
                    OnUi(()=>{
                        if(disposeError!=null)Append("释放监测资源失败："+disposeError.GetBaseException().Message);
                        closeReady=true;
                        Close();
                    });
                },TaskScheduler.Default);
                return;
            }
            stopTask=null;
            if(closing||IsDisposed)return;
            UpdateState();
            if(error!=null)Append("停止监测失败："+error.GetBaseException().Message);
        }
        public void ExportSnapshot(string label){
            if(closing||stopTask!=null)return;
            try{exitController.ExportNow();inputController.ExportNow(label);Append("已请求保存快照："+label);}catch(Exception ex){Append("导出失败："+ex.Message);}
        }
        void ReleaseHotkeys(){
            if(beforeRegistered){if(IsHandleCreated)UnregisterHotKey(Handle,BeforeHotkey);beforeRegistered=false;}
            if(afterRegistered){if(IsHandleCreated)UnregisterHotKey(Handle,AfterHotkey);afterRegistered=false;}
        }
        protected override void WndProc(ref Message message){
            if(message.Msg==HotkeyMessage&&!closing&&stopTask==null&&inputController!=null&&inputController.IsRunning){
                int id=message.WParam.ToInt32();
                if(id==BeforeHotkey){ExportSnapshot("input-broken-before-alt-tab");return;}
                if(id==AfterHotkey){ExportSnapshot("input-recovered-after-alt-tab");return;}
            }
            base.WndProc(ref message);
        }
        protected override void OnFormClosing(FormClosingEventArgs e){
            base.OnFormClosing(e);
            if(e.Cancel||e.CloseReason==CloseReason.FormOwnerClosing&&Owner is MainForm)return;
            if(!closeReady&&(e.CloseReason==CloseReason.UserClosing||e.CloseReason==CloseReason.FormOwnerClosing)){
                e.Cancel=true;
                closeRequested=true;
                BeginStop("正在停止监测并保存记录…");
                return;
            }
            closing=true;
            timer.Stop();
        }
        void DisposeControllers(){
            try{exitController.Dispose();}
            finally{inputController.Dispose();}
        }
        Task QueueControllerDisposal(){
            if(disposeTask==null){
                disposeTask=stopTask==null?Task.Run(()=>{
                    try{StopAndWait();}
                    finally{DisposeControllers();}
                }):stopTask.ContinueWith(ignored=>DisposeControllers(),TaskScheduler.Default);
            }
            return disposeTask;
        }
        protected override void Dispose(bool disposing){
            if(disposing&&!IsDisposed){
                closing=true;
                timer.Dispose();
                ReleaseHotkeys();
                QueueControllerDisposal();
            }
            base.Dispose(disposing);
        }
    }
}
