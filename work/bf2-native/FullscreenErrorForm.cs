using System;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace BF2Patcher {
    public sealed class FullscreenErrorForm : Form {
        readonly FullscreenErrorController controller;
        readonly Label status=new Label{AutoSize=true,Text="已停止；点击开始监视。"};
        readonly TextBox log=new TextBox{Multiline=true,ReadOnly=true,Dock=DockStyle.Fill,ScrollBars=ScrollBars.Vertical};
        readonly TextBox logPath=new TextBox{ReadOnly=true,Dock=DockStyle.Fill};
        readonly Timer uiTimer=new Timer{Interval=250};
        readonly Button start=new Button{Text="开始监视",AutoSize=true},stop=new Button{Text="停止监视",AutoSize=true};
        volatile bool closing;
        public bool IsMonitoring {get{return controller.IsRunning;}}
        public string TargetPath {get{return controller.TargetPath;}}
        public string LogDirectory {get{return controller.LogDirectory;}}
        public string StatusText {get{return status.Text;}}
        public FullscreenErrorForm(string exePath,string outputRoot) {
            Text="BF2OE 错误诊断 — "+ReleaseInfo.CandidateRevision;Font=new Font("Microsoft YaHei UI",10);AutoScaleMode=AutoScaleMode.Dpi;
            ClientSize=new Size(720,430);MinimumSize=new Size(600,360);StartPosition=FormStartPosition.CenterScreen;
            controller=new FullscreenErrorController(exePath,outputRoot);
            var layout=new TableLayoutPanel{Dock=DockStyle.Fill,ColumnCount=1,RowCount=6,Padding=new Padding(12)};
            for(int i=0;i<5;i++)layout.RowStyles.Add(new RowStyle(SizeType.AutoSize));layout.RowStyles.Add(new RowStyle(SizeType.Percent,100));Controls.Add(layout);
            layout.Controls.Add(new Label{Text="这是可选的错误采集工具。全屏原生报错开关在主界面设置，应用后无需保持修改器运行。\r\n监视期间可保存错误资料，并尝试让游戏让出屏幕。关闭此窗口只停止采集，不改变已应用的功能。",AutoSize=true,MaximumSize=new Size(680,0)},0,0);
            layout.Controls.Add(new TextBox{Text=controller.TargetPath,ReadOnly=true,Dock=DockStyle.Fill},0,1);
            layout.Controls.Add(status,0,2);
            logPath.Text=controller.LogDirectory;layout.Controls.Add(logPath,0,3);
            var actions=new FlowLayoutPanel{Dock=DockStyle.Fill,AutoSize=true};var records=new Button{Text="打开记录目录",AutoSize=true};
            actions.Controls.Add(start);actions.Controls.Add(stop);actions.Controls.Add(records);layout.Controls.Add(actions,0,4);layout.Controls.Add(log,0,5);
            start.Click+=(s,e)=>StartMonitoring();stop.Click+=(s,e)=>StopMonitoring();records.Click+=(s,e)=>OpenRecords();
            controller.Status+=message=>OnUi(()=>{status.Text=message;log.AppendText(DateTime.Now.ToString("HH:mm:ss")+" "+message+Environment.NewLine);UpdateButtons();});
            controller.Notice+=notice=>OnUi(()=>DisplayNotice(notice));
            uiTimer.Tick+=(s,e)=>UpdateButtons();uiTimer.Start();
            UpdateButtons();
        }
        void OnUi(Action action){
            if(closing||IsDisposed||!IsHandleCreated)return;
            if(InvokeRequired){try{BeginInvoke(new Action(()=>{if(!closing&&!IsDisposed)action();}));}catch(InvalidOperationException){if(!closing&&!IsDisposed)throw;}}
            else action();
        }
        void UpdateButtons(){bool running=controller.IsRunning;start.Enabled=!closing&&!running;stop.Enabled=!closing&&running;}
        public void StartMonitoring(){if(closing||IsDisposed)return;try{controller.Start();logPath.Text=controller.LogDirectory;UpdateButtons();}catch(Exception ex){status.Text="启动失败："+ex.Message;log.AppendText(ex+Environment.NewLine);UpdateButtons();}}
        public void StopMonitoring(){if(closing||IsDisposed)return;controller.Stop();UpdateButtons();status.Text=controller.IsRunning?"正在停止监视…":"已停止。";}
        void OpenRecords(){try{if(!Directory.Exists(controller.LogDirectory))throw new DirectoryNotFoundException("尚未生成记录目录，请先开始监视。");Process.Start(new ProcessStartInfo(controller.LogDirectory){UseShellExecute=true});}catch(Exception ex){UiLanguage.MessageBox(this,ex.Message,"打开记录失败",MessageBoxButtons.OK,MessageBoxIcon.Error);}}
        public void DisplayNotice(FullscreenErrorNotice notice){
            if(notice==null)throw new ArgumentNullException("notice");
            var report=new FullscreenErrorNoticeForm(notice);report.Show();report.Activate();
        }
        protected override void OnFormClosing(FormClosingEventArgs e){
            base.OnFormClosing(e);
            // MainForm first defers its own close, then closes its monitored children explicitly.
            if(e.Cancel||(e.CloseReason==CloseReason.FormOwnerClosing&&Owner is MainForm))return;
            bool closingAlready=closing;
            closing=true;uiTimer.Stop();UpdateButtons();
            var completion=controller.CloseAsync();
            if(completion.IsCompleted||(e.CloseReason!=CloseReason.UserClosing&&e.CloseReason!=CloseReason.FormOwnerClosing))return;
            e.Cancel=true;
            if(closingAlready)return;
            status.Text="正在结束监视并保存记录…";
            completion.ContinueWith(_=>{
                try{BeginInvoke(new Action(()=>{if(!IsDisposed&&!Disposing)Close();}));}
                catch(InvalidOperationException){}
            },TaskScheduler.Default);
        }
        protected override void Dispose(bool disposing){if(disposing){closing=true;uiTimer.Dispose();controller.Dispose();}base.Dispose(disposing);}
    }
    public sealed class FullscreenErrorNoticeForm : Form {
        readonly string reportPath;readonly TextBox body;
        public string NoticeText {get{return body.Text;}}
        public FullscreenErrorNoticeForm(FullscreenErrorNotice notice){
            if(notice==null)throw new ArgumentNullException("notice");
            reportPath=notice.ReportPath;Text="BF2OE 错误资料 — "+notice.Title;TopMost=true;ShowInTaskbar=true;
            Font=new Font("Microsoft YaHei UI",10);AutoScaleMode=AutoScaleMode.Dpi;ClientSize=new Size(760,500);MinimumSize=new Size(560,340);StartPosition=FormStartPosition.CenterScreen;
            var layout=new TableLayoutPanel{Dock=DockStyle.Fill,Padding=new Padding(12),ColumnCount=1,RowCount=3};layout.RowStyles.Add(new RowStyle(SizeType.AutoSize));layout.RowStyles.Add(new RowStyle(SizeType.Percent,100));layout.RowStyles.Add(new RowStyle(SizeType.AutoSize));Controls.Add(layout);
            layout.Controls.Add(new Label{Text="这是修改器记录的错误资料。原游戏错误窗口仍由游戏处理。",AutoSize=true},0,0);
            body=new TextBox{Multiline=true,ReadOnly=true,Dock=DockStyle.Fill,ScrollBars=ScrollBars.Both,WordWrap=false,Text=notice.Body+Environment.NewLine+Environment.NewLine+"类型："+notice.Kind+"    PID："+notice.ProcessId+Environment.NewLine+"原窗口：0x"+notice.OriginalDialogHandle.ToString("X")+Environment.NewLine+"记录："+reportPath};layout.Controls.Add(body,0,1);
            var actions=new FlowLayoutPanel{Dock=DockStyle.Fill,AutoSize=true};var copy=new Button{Text="复制正文",AutoSize=true};var open=new Button{Text="打开记录",AutoSize=true};var close=new Button{Text="关闭资料窗",AutoSize=true};
            copy.Click+=(s,e)=>{try{Clipboard.SetText(body.Text);}catch(Exception ex){UiLanguage.MessageBox(this,ex.Message,"复制失败");}};
            open.Click+=(s,e)=>{try{if(String.IsNullOrEmpty(reportPath)||!File.Exists(reportPath))throw new FileNotFoundException("记录文件不存在。",reportPath);Process.Start(new ProcessStartInfo(reportPath){UseShellExecute=true});}catch(Exception ex){UiLanguage.MessageBox(this,ex.Message,"打开记录失败");}};
            close.Click+=(s,e)=>Close();actions.Controls.Add(copy);actions.Controls.Add(open);actions.Controls.Add(close);layout.Controls.Add(actions,0,2);
        }
    }
}
