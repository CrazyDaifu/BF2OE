using System;
using System.Drawing;
using System.Collections.Generic;
using System.IO;
using System.Runtime.ExceptionServices;
using System.Text;
using System.Threading;
using System.Windows.Forms;
namespace BF2Patcher {
    internal sealed class CustomKitParameterDialog : Form {
        readonly Settings layoutDraft;
        internal string GameExecutablePath;
        readonly ComboBox nameMode=new ClickToEditComboBox{DropDownStyle=ComboBoxStyle.DropDownList,Width=440,Margin=new Padding(3,3,3,9)};
        readonly ComboBox botMode=new ClickToEditComboBox{DropDownStyle=ComboBoxStyle.DropDownList,Width=440,Margin=new Padding(3,3,3,9)};
        readonly Label botHint=new Label{AutoSize=false,Width=440,Height=52};
        readonly CheckBox includeEnemy=new CheckBox{Text="包括敌对阵营装备",AutoSize=true};
        readonly CheckBox restrictClass=new CheckBox{Text="仅限当前兵种装备",AutoSize=true};
        public CustomKitParameterDialog(Settings settings){
            layoutDraft=settings.Clone();Text="自定义装备设置";ClientSize=new Size(480,590);Font=new Font("Microsoft YaHei UI",10);
            StartPosition=FormStartPosition.CenterParent;FormBorderStyle=FormBorderStyle.FixedDialog;MaximizeBox=MinimizeBox=false;
            var panel=new FlowLayoutPanel{Dock=DockStyle.Fill,Padding=new Padding(14),FlowDirection=FlowDirection.TopDown,WrapContents=false};Controls.Add(panel);
            includeEnemy.Checked=settings.CustomKitIncludeEnemyEquipment;restrictClass.Checked=settings.CustomKitRestrictClass;
            includeEnemy.Margin=restrictClass.Margin=new Padding(3,3,3,12);panel.Controls.Add(includeEnemy);panel.Controls.Add(restrictClass);
            panel.Controls.Add(new Label{Text="装备名称来源",AutoSize=true});
            nameMode.Items.AddRange(new object[]{"调用代码","HUD 名称（默认，hudName）"});
            nameMode.SelectedIndex=settings.CustomKitNameMode;panel.Controls.Add(nameMode);
            panel.Controls.Add(new Label{Text="仅改变名称显示，装备选择和保存仍使用原调用代码。\n若装备名称出现多语言混合，可切换为“调用代码”显示。",AutoSize=false,Width=440,Height=68});
            panel.Controls.Add(new Label{Text="影响 Bot（两种方案互斥）",AutoSize=true});
            botMode.Items.AddRange(new object[]{"关闭（默认）","跟随我的配装：同阵营、同兵种 Bot","随机主/副武器：双方 Bot 各自兵种的解锁武器"});
            botMode.SelectedIndexChanged+=(sender,e)=>UpdateBotHint();botMode.SelectedIndex=settings.CustomKitBotMode;panel.Controls.Add(botMode);panel.Controls.Add(botHint);
            var layout=new Button{Text="界面编辑器 / 文字与元素…",Width=280,Height=30};panel.Controls.Add(layout);
            layout.Click+=(sender,e)=>OpenLayoutPreview();
            var unlock=new Button{Text="装备条件…",Width=330,Height=30};panel.Controls.Add(unlock);
            unlock.Click+=(sender,e)=>{using(var dialog=new CustomKitUnlockDialog(layoutDraft)){if(UiLanguage.ShowDialog(dialog,this)==DialogResult.OK)dialog.CopyTo(layoutDraft);}};
            var python=new Button{Name="customKitPythonRules",Text="Python 规则…",Width=330,Height=30};panel.Controls.Add(python);
            python.Click+=(sender,e)=>{using(var dialog=new CustomKitPythonRulesDialog(CustomKitUnlockDocument.Read(layoutDraft.CustomKitUnlockRules))){if(UiLanguage.ShowDialog(dialog,this)==DialogResult.OK)layoutDraft.CustomKitUnlockRules=dialog.Result.Write();}};
            var buttons=new FlowLayoutPanel{Width=440,Height=38,Margin=new Padding(0,8,0,0)};panel.Controls.Add(buttons);
            var reset=new Button{Text="恢复默认值",Width=125,Height=30};
            var ok=new Button{Name="saveCustomKitParameters",Text="保存并返回",Width=120,DialogResult=DialogResult.OK,Height=30};
            var cancel=new Button{Text="取消",DialogResult=DialogResult.Cancel,Height=30};
            reset.Click+=(sender,e)=>{var defaults=new Settings();includeEnemy.Checked=defaults.CustomKitIncludeEnemyEquipment;restrictClass.Checked=defaults.CustomKitRestrictClass;botMode.SelectedIndex=defaults.CustomKitBotMode;nameMode.SelectedIndex=defaults.CustomKitNameMode;layoutDraft.CopyCustomKitParameters(defaults);};
            buttons.Controls.AddRange(new Control[]{reset,ok,cancel});AcceptButton=ok;CancelButton=cancel;
        }
        void OpenLayoutPreview(){EditLayout(this,layoutDraft,GameExecutablePath);}
        internal static bool EditLayout(Control owner,Settings draft,string executable){
            using(var diagnostics=new CustomKitLayoutDiagnostics(owner)){
                CustomKitLayoutDialog dialog=null;
                try{
                    diagnostics.Stage="construct-preview";dialog=new CustomKitLayoutDialog(draft,executable);diagnostics.Watch(dialog);
                    diagnostics.Stage="show-modal-preview";var result=UiLanguage.ShowDialog(dialog,owner);
                    diagnostics.Stage="copy-preview-settings";if(result==DialogResult.OK)dialog.CopyTo(draft);return result==DialogResult.OK;
                }catch(Exception ex){diagnostics.RecordFailure(ex);throw;}
                finally{
                    diagnostics.Stage="dispose-preview";
                    if(dialog!=null)try{dialog.Dispose();}catch(Exception ex){diagnostics.RecordFailure(ex);throw;}
                    diagnostics.Stage="finished";
                }
            }
        }
        void UpdateBotHint(){botHint.Text=botMode.SelectedIndex==1?"之后复活的同阵营 Bot 使用你为其兵种保存的装配。\n已在场 Bot 保持当前装备。":botMode.SelectedIndex==2?"之后复活的 Bot 分别随机主/副武器（3/2 栏），其他栏保持原装。\n不受本地玩家逐级进度限制；无合法候选的栏位保留默认装备。":"Bot 沿用模组默认装配。";}
        public void CopyTo(Settings settings){settings.CopyCustomKitParameters(layoutDraft);settings.CustomKitIncludeEnemyEquipment=includeEnemy.Checked;settings.CustomKitRestrictClass=restrictClass.Checked;settings.CustomKitBotMode=botMode.SelectedIndex;settings.CustomKitNameMode=nameMode.SelectedIndex;}
    }
    // Fault-only report for the modal preview lifetime. The first-chance observer
    // preserves the creating/disposal state before WinForms unwinds the stack.
    internal sealed class CustomKitLayoutDiagnostics : IDisposable {
        readonly Control owner;readonly int threadId;readonly List<Control> controls=new List<Control>();
        readonly List<string> events=new List<string>();readonly List<string> failures=new List<string>();
        readonly string dpi,reportPath;bool reporting;internal string Stage="open-preview";
        internal static string ReportPath {get{return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"BF2OE","Diagnostics","CustomKitLayoutError.txt");}}
        internal CustomKitLayoutDiagnostics(Control parent):this(parent,ReportPath){}
        internal CustomKitLayoutDiagnostics(Control parent,string path){
            owner=parent;reportPath=path;threadId=Thread.CurrentThread.ManagedThreadId;
            if(parent.IsHandleCreated)using(var graphics=Graphics.FromHwnd(parent.Handle))dpi=graphics.DpiX+" x "+graphics.DpiY;
            else dpi="owner handle not created";
            Watch(parent);AppDomain.CurrentDomain.FirstChanceException+=FirstChance;
        }
        internal void Watch(Control control){
            if(controls.Contains(control))return;controls.Add(control);
            control.HandleCreated+=HandleCreated;control.HandleDestroyed+=HandleDestroyed;control.Disposed+=ControlDisposed;
            foreach(Control child in control.Controls)Watch(child);
        }
        void Remember(string operation,Control control){
            if(events.Count==128)events.RemoveAt(0);
            events.Add(DateTime.Now.ToString("HH:mm:ss.fff")+" "+Stage+" "+operation+" "+Describe(control));
        }
        static string Describe(Control control){return control.GetType().Name+" name="+control.Name+(control is Label?" text="+control.Text.Replace("\r"," ").Replace("\n"," "):"")+" thread="+Thread.CurrentThread.ManagedThreadId+" created="+control.IsHandleCreated+" disposing="+control.Disposing+" disposed="+control.IsDisposed+" bounds="+control.Bounds;}
        void HandleCreated(object sender,EventArgs e){Remember("HandleCreated",(Control)sender);}
        void HandleDestroyed(object sender,EventArgs e){Remember("HandleDestroyed",(Control)sender);}
        void ControlDisposed(object sender,EventArgs e){Remember("Disposed",(Control)sender);}
        void FirstChance(object sender,FirstChanceExceptionEventArgs e){
            if(reporting||Thread.CurrentThread.ManagedThreadId!=threadId)return;
            var invalid=e.Exception as InvalidOperationException;
            if(invalid!=null&&invalid.Message.IndexOf("CreateHandle",StringComparison.OrdinalIgnoreCase)>=0)RecordFailure(invalid);
        }
        internal void RecordFailure(Exception error){
            if(reporting)return;reporting=true;
            try{
                var state=new StringBuilder();state.AppendLine("Phase: "+Stage);state.AppendLine(error.ToString());
                state.AppendLine("Reporting call stack:");state.AppendLine(Environment.StackTrace);
                state.AppendLine("Controls at failure:");foreach(var control in controls)state.AppendLine(Describe(control));failures.Add(state.ToString());
                var report=new StringBuilder();report.AppendLine("BF2OE CustomKit modal preview failure");report.AppendLine("Time: "+DateTime.Now.ToString("O"));
                using(var process=System.Diagnostics.Process.GetCurrentProcess())report.AppendLine("Process: "+process.Id+"; UI thread: "+threadId+"; failure thread: "+Thread.CurrentThread.ManagedThreadId+"; apartment: "+Thread.CurrentThread.GetApartmentState());
                report.AppendLine("Owner: "+Describe(owner));report.AppendLine("Owner DPI: "+dpi);report.AppendLine("Framework: "+Environment.Version+"; OS: "+Environment.OSVersion);
                report.AppendLine("Handle events (latest 128):");foreach(var item in events)report.AppendLine(item);
                report.AppendLine("Failures:");foreach(var item in failures)report.AppendLine(item);
                Directory.CreateDirectory(Path.GetDirectoryName(reportPath));File.WriteAllText(reportPath,report.ToString(),new UTF8Encoding(false));
                error.Data["BF2OE.CustomKitLayoutReport"]=reportPath;
            }catch(Exception logError){System.Diagnostics.Debug.WriteLine("CustomKit fault report failed: "+logError);}
            finally{reporting=false;}
        }
        public void Dispose(){
            AppDomain.CurrentDomain.FirstChanceException-=FirstChance;
            foreach(var control in controls){control.HandleCreated-=HandleCreated;control.HandleDestroyed-=HandleDestroyed;control.Disposed-=ControlDisposed;}
        }
    }
}
