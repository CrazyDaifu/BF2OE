using System;
using System.IO;
using System.Linq;
using System.Text;
using System.Drawing;
using System.Windows.Forms;

namespace BF2Patcher {
    internal sealed class CustomKitProgressionDialog : Form {
        readonly TextBox ruleName=new TextBox { Dock=DockStyle.Fill, MaxLength=48 };
        readonly TextBox ruleDescription=new TextBox { Dock=DockStyle.Fill, Multiline=true, MaxLength=512, ScrollBars=ScrollBars.Vertical };
        readonly CheckBox enabled=new CheckBox { Text="启用当前 Python 规则", AutoSize=true };
        readonly ComboBox mode=new ClickToEditComboBox { DropDownStyle=ComboBoxStyle.DropDownList, Width=230 };
        readonly Label modeLabel=Caption("规则类型 / 示例");
        readonly Label description=new Label { Dock=DockStyle.Fill, Padding=new Padding(4,12,4,0) };
        readonly NumericUpDown minutes=new ClickToEditNumericUpDown { Name="accessMinutes", Minimum=1, Maximum=1440, Value=3, Width=78 };
        readonly NumericUpDown kills=new ClickToEditNumericUpDown { Minimum=1, Maximum=1000, Value=5, Width=78 };
        readonly CheckBox timeTarget=new CheckBox { Name="accessTime", AutoSize=true };
        readonly CheckBox killTarget=new CheckBox { Name="accessKills", AutoSize=true };
        readonly CheckBox notice=new CheckBox { Name="accessNotice", AutoSize=true };
        readonly ComboBox match=new ClickToEditComboBox { Name="accessMatch", DropDownStyle=ComboBoxStyle.DropDownList, Width=185 };
        readonly Label minutesLabel=Caption(T("分钟","min"));
        readonly Label killsLabel=Caption(T("击杀参数 N","Kill parameter N"));
        readonly Label summary=new Label { AutoSize=true, ForeColor=Color.DarkSlateGray, Margin=new Padding(8,6,0,0) };
        readonly TabControl pages=new TabControl { Dock=DockStyle.Fill };
        readonly TextBox source=new TextBox { Multiline=true, AcceptsTab=true, AcceptsReturn=true, ScrollBars=ScrollBars.Both, WordWrap=false, Dock=DockStyle.Fill, Font=new Font("Consolas",10), MaxLength=8192 };
        readonly Label sourceStatus=new Label { Name="pythonSourceStatus", Dock=DockStyle.Fill, Padding=new Padding(4,4,0,0) };
        readonly NumericUpDown sourceLine=new ClickToEditNumericUpDown { Minimum=1, Maximum=10000, Width=62 };
        internal CustomKitProgression Result;
        int acceptedMode;
        bool changingMode,modeLocked,updating;
        string basicResult="";
        string SelectedMode { get { return mode.SelectedIndex==2?"access":mode.SelectedIndex==1?"traveler":"unlock"; } }
        string Script { get { return source.Text.Replace("\r\n","\n"); } }
        internal string RuleName { get { return ruleName.Text; } }
        internal string RuleDescription { get { return ruleDescription.Text.Replace("\r\n","\n"); } }
        internal void SetMetadata(string name,string description) { ruleName.Text=name;ruleDescription.Text=Lines(description); }
        internal void LockRuleType() { modeLocked=true;mode.Enabled=false;modeLabel.Text="规则类型（固定）"; }
        static string T(string zh,string en) { return UiLanguage.IsEnglish?en:zh; }
        static string Lines(string text) { return text.Replace("\r\n","\n").Replace("\n",Environment.NewLine); }
        static Label Caption(string text) { return new Label{Text=text,AutoSize=true,Margin=new Padding(4,7,6,0)}; }
        static FlowLayoutPanel Row(params Control[] children) {
            var row=new FlowLayoutPanel { Dock=DockStyle.Fill,WrapContents=false,AutoScroll=true };
            row.Controls.AddRange(children);
            return row;
        }
        static Button Command(string text,Action click,string name="") {
            var button=new Button { Name=name,Text=text,AutoSize=true,MinimumSize=new Size(80,30) };
            button.Click+=(s,e)=>click();
            return button;
        }
        static TableLayoutPanel Stack(params int[] sizes) {
            var root=new TableLayoutPanel { Dock=DockStyle.Fill,ColumnCount=1,RowCount=sizes.Length };
            foreach(int n in sizes)root.RowStyles.Add(n==0?new RowStyle(SizeType.Percent,100):new RowStyle(SizeType.Absolute,n));
            return root;
        }

        internal CustomKitProgressionDialog(CustomKitProgression value,Action<CustomKitProgression> validator=null) {
            Text="自定义配装 · Python 游戏规则";
            Font=new Font("Microsoft YaHei UI",9);
            ClientSize=new Size(940,660);
            MinimumSize=new Size(840,580);
            StartPosition=FormStartPosition.CenterParent;
            AutoScaleMode=AutoScaleMode.Dpi;
            var shell=Stack(108,46,0,48);
            shell.Padding=new Padding(14);
            Controls.Add(shell);
            var meta=new TableLayoutPanel { Dock=DockStyle.Fill,ColumnCount=2,RowCount=2 };
            meta.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
            meta.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));
            meta.RowStyles.Add(new RowStyle(SizeType.Absolute,36));
            meta.RowStyles.Add(new RowStyle(SizeType.Percent,100));
            meta.Controls.Add(Caption("规则名称"),0,0);
            meta.Controls.Add(ruleName,1,0);
            meta.Controls.Add(Caption("规则简介"),0,1);
            meta.Controls.Add(ruleDescription,1,1);
            shell.Controls.Add(meta,0,0);
            mode.Items.AddRange(new object[]{T("武器逐级解锁","Weapon progression"),T("旅行者","Traveler"),T("配装界面启用条件","Loadout access")});
            shell.Controls.Add(Row(modeLabel,mode,enabled,summary),0,1);
            shell.Controls.Add(pages,0,2);

            var parameters=new TabPage(T("参数","Parameters")) { Padding=new Padding(10),UseVisualStyleBackColor=true };
            pages.TabPages.Add(parameters);
            var settings=Stack(44,44,0,44);
            parameters.Controls.Add(settings);
            killTarget.Text=T("击杀敌人数","Enemy kills");
            timeTarget.Text=T("对局时间","Playing time");
            notice.Text=T("达标时显示 HUD 提醒","Show a HUD notice on unlock");
            match.Items.AddRange(new object[]{T("满足任意条件","Either target"),T("满足全部条件","Both targets")});
            settings.Controls.Add(Row(killTarget,killsLabel,kills,timeTarget,minutes,minutesLabel),0,0);
            settings.Controls.Add(Row(match,notice),0,1);
            settings.Controls.Add(description,0,2);
            settings.Controls.Add(Row(Command(T("恢复该类型默认示例","Restore default example"),()=>SetExample(false,true))),0,3);

            var advanced=new TabPage(T("高级 · Python 脚本","Advanced · Python")) { Padding=new Padding(6),UseVisualStyleBackColor=true };
            pages.TabPages.Add(advanced);
            var editor=Stack(44,0,66);
            advanced.Controls.Add(editor);
            editor.Controls.Add(Row(Command("导入 .py…",Import),Command("导出 .py…",Export),
                Command("最小示例",()=>SetExample(true,true),"minimalPythonExample"),
                Command(T("脚本预检","Preflight"),()=>CheckBasics(),"checkPythonBasics"),sourceLine,
                Command("转到行",GoToLine)),0,0);
            editor.Controls.Add(source,0,1);
            editor.Controls.Add(sourceStatus,0,2);
            var ok=Command("保存到规则列表",()=>{
                try {
                    var candidate=Read();
                    if(validator!=null)validator(candidate);
                    Result=candidate;DialogResult=DialogResult.OK;Close();
                } catch(InvalidDataException ex) { UiLanguage.MessageBox(this,ex.Message,"规则未保存",MessageBoxButtons.OK,MessageBoxIcon.Information); }
            },"savePythonRule");
            var cancel=new Button { Text="取消",AutoSize=true,MinimumSize=new Size(80,30),DialogResult=DialogResult.Cancel };
            var footer=Row(cancel,ok,Command("接口说明",()=>{using(var dialog=new CustomKitPythonApiDialog())UiLanguage.ShowDialog(dialog,this);}));
            footer.FlowDirection=FlowDirection.RightToLeft;
            shell.Controls.Add(footer,0,3);
            CancelButton=cancel;

            enabled.Checked=value.Enabled;
            minutes.Value=value.Minutes;
            kills.Value=value.KillsPerLevel;
            acceptedMode=value.Mode=="access"?2:value.Mode=="traveler"?1:0;
            mode.SelectedIndex=acceptedMode;
            source.Text=Lines(value.Script);
            UpdateMode();UpdateSourceStatus();
            mode.SelectedIndexChanged+=(s,e)=>ChangeMode();
            timeTarget.CheckedChanged+=ConditionsChanged;
            killTarget.CheckedChanged+=ConditionsChanged;
            match.SelectedIndexChanged+=ConditionsChanged;
            notice.CheckedChanged+=ConditionsChanged;
            kills.ValueChanged+=(s,e)=>UpdateSummary();
            minutes.ValueChanged+=(s,e)=>UpdateSummary();
            source.TextChanged+=(s,e)=>{basicResult="";UpdateSourceStatus();if(!updating)UpdateMode();};
            source.KeyUp+=(s,e)=>UpdateSourceStatus();
            source.MouseUp+=(s,e)=>UpdateSourceStatus();
            source.KeyDown+=(s,e)=>{if(e.KeyCode==Keys.Tab&&!e.Control&&!e.Alt&&!e.Shift){source.SelectedText="    ";e.SuppressKeyPress=true;}};
        }

        void GoToLine(){
            int line=Math.Min((int)sourceLine.Value,source.Lines.Length)-1;
            source.SelectionStart=Math.Max(0,source.GetFirstCharIndexFromLine(Math.Max(0,line)));
            source.SelectionLength=0;
            source.ScrollToCaret();source.Focus();UpdateSourceStatus();
        }
        void UpdateSourceStatus(){
            int line=source.GetLineFromCharIndex(source.SelectionStart)+1;
            sourceStatus.Text=T("第 "+line+" 行","Line "+line)+" · UTF-8 "+Encoding.UTF8.GetByteCount(Script)+" / 8192 bytes\n"+
                (basicResult==""?T("预检只读取脚本，不运行代码。Tab 插入四个空格。","Preflight only reads the script. Tab inserts four spaces."):basicResult);
        }
        internal string CheckBasics(){
            try{basicResult=CustomKitRuleChecks.Check(Read(),UiLanguage.IsEnglish);}
            catch(InvalidDataException ex){basicResult=ex.Message;}
            if(basicResult=="")basicResult=T("静态检查未发现问题。完整语法和执行结果由游戏解释器确认。","No static issues found. Full syntax and results still depend on the game interpreter.");
            UpdateSourceStatus();return basicResult;
        }
        void ChangeMode(){
            if(changingMode||mode.SelectedIndex==acceptedMode)return;
            if(modeLocked||(!CustomKitRulePresets.IsTemplate(Script)&&
                UiLanguage.MessageBox(this,"切换新规则类型须替换当前自定义脚本，恢复对应示例阈值并关闭规则。继续？选择“否”会保留原类型、脚本和参数。","切换规则类型",MessageBoxButtons.YesNo,MessageBoxIcon.Question,MessageBoxDefaultButton.Button2)!=DialogResult.Yes)){
                changingMode=true;mode.SelectedIndex=acceptedMode;changingMode=false;return;
            }
            acceptedMode=mode.SelectedIndex;
            SetExample(false,false);
        }
        void SetExample(bool minimal,bool confirm){
            if(confirm&&UiLanguage.MessageBox(this,T("替换当前脚本、恢复默认参数并关闭规则？","Replace the script, restore default parameters and disable this rule?"),
                "应用示例",MessageBoxButtons.YesNo,MessageBoxIcon.Question,MessageBoxDefaultButton.Button2)!=DialogResult.Yes)return;
            bool access=SelectedMode=="access",traveler=SelectedMode=="traveler";
            var rule=access?CustomKitPythonRule.AccessPreset():CustomKitPythonRule.Builtin(traveler);
            source.Text=Lines(minimal&&!access?(traveler?CustomKitProgression.MinimalTravelerScript:CustomKitProgression.MinimalUnlockScript):rule.Script);
            minutes.Value=rule.Minutes;kills.Value=rule.KillsPerLevel;enabled.Checked=false;
            UpdateMode();UpdateSourceStatus();
        }
        void ConditionsChanged(object sender,EventArgs args){
            if(updating||SelectedMode!="access")return;
            updating=true;
            try{
                bool t,k,b,n;
                string current=Script;
                if(CustomKitRulePresets.ReadAccess(current,out t,out k,out b,out n)){
                    if(!timeTarget.Checked&&!killTarget.Checked){
                        if(sender==timeTarget)killTarget.Checked=true;else timeTarget.Checked=true;
                    }
                    source.Text=Lines(CustomKitRulePresets.Access(timeTarget.Checked,killTarget.Checked,match.SelectedIndex==1,notice.Checked));
                } else if(sender==notice){
                    string body=current.StartsWith(CustomKitRulePresets.Silent,StringComparison.Ordinal)?current.Substring(CustomKitRulePresets.Silent.Length):current;
                    source.Text=Lines((notice.Checked?"":CustomKitRulePresets.Silent)+body);
                }
            } finally { updating=false; }
            UpdateMode();
        }
        void UpdateSummary(){
            summary.Text=CustomKitRulePresets.Summary(new CustomKitPythonRule {Kind=SelectedMode,Script=Script,Minutes=(int)minutes.Value,KillsPerLevel=(int)kills.Value},UiLanguage.IsEnglish);
        }
        void UpdateMode(){
            updating=true;
            bool t,k,b,n;
            bool access=SelectedMode=="access";
            bool visual=CustomKitRulePresets.ReadAccess(Script,out t,out k,out b,out n);
            minutes.Visible=minutesLabel.Visible=notice.Visible=access;
            killTarget.Visible=timeTarget.Visible=match.Visible=access&&visual;
            killsLabel.Visible=!access||!visual;
            killTarget.Checked=k;timeTarget.Checked=t;match.SelectedIndex=b?1:0;notice.Checked=n;
            kills.Enabled=!access||!visual||k;
            minutes.Enabled=!visual||t;
            match.Enabled=k&&t;
            updating=false;
            UpdateSummary();
            if(access){
                timeTarget.Text=visual?T("对局时间","Playing time"):"";
                description.Text=visual?
                    T("选中一项或两项作为启用条件。暂停不计时，死亡和换兵种保留进度，新局重置。\n达标后可以打开配装界面，不会直接解锁武器。","Choose one or both targets. Pauses do not count. Progress survives death and kit changes and resets next round.\nMeeting the target opens LOADOUT without unlocking weapons."):
                    T("自定义脚本控制开放条件。分钟和击杀参数传给 allow_loadout(progress)，请在高级页调整脚本。","The custom script controls access. Minutes and kills are passed to allow_loadout(progress). Use Advanced to edit the script.");
                return;
            }
            if(!CustomKitRulePresets.IsTemplate(Script)){
                description.Text=T("此脚本自行决定如何使用击杀参数 N。请在高级页查看脚本与预检结果。","The script determines how it uses N. See Advanced for the source and preflight checks.");
            }else if(SelectedMode=="traveler"){
                description.Text=T("每累计 N 次敌方击杀，延迟 0.51 秒请求换装。保留兵种与第 4–8 栏。","Every N enemy kills request a loadout change after 0.51 seconds. The kit and slots 4–8 are retained.");
            }else{
                var preset=CustomKitRulePresets.All(UiLanguage.IsEnglish).FirstOrDefault(r=>r.Script==Script&&r.Kind=="unlock"&&r.Id!="builtin_unlock");
                description.Text=preset!=null?preset.Description:T("同队跨兵种共享进度，主、副武器各累计 N 次有效击杀升一级。死亡保留，换队或新局清零。","Primary and secondary weapons advance separately every N eligible kills. Kits on the same team share progress. Death preserves it. A team change or a new round resets it.");
            }
        }
        CustomKitProgression Read(){
            var value=new CustomKitProgression{Enabled=enabled.Checked,Mode=SelectedMode,Minutes=(int)minutes.Value,KillsPerLevel=(int)kills.Value,Script=Script};
            value.Validate();return value;
        }
  void Import(){using(var dialog=new OpenFileDialog{Title=UiLanguage.IsEnglish?"Import custom Python rule":"导入 Python 自定义规则",Filter=UiLanguage.IsEnglish?"Python script (*.py)|*.py":"Python 脚本 (*.py)|*.py",CheckFileExists=true}){if(UiLanguage.ShowDialog(dialog,this)!=DialogResult.OK)return;try{if(new FileInfo(dialog.FileName).Length>8192)throw new InvalidDataException("Python 规则最多 8192 字节。");string text=File.ReadAllText(dialog.FileName,new UTF8Encoding(false,true));var candidate=new CustomKitProgression{Mode=SelectedMode,Script=text};candidate.Validate();source.Text=Lines(text);}catch(Exception ex){if(!(ex is IOException||ex is UnauthorizedAccessException||ex is DecoderFallbackException||ex is InvalidDataException))throw;UiLanguage.MessageBox(this,ex.Message,"无法导入规则",MessageBoxButtons.OK,MessageBoxIcon.Information);}}}
  void Export(){try{var value=Read();using(var dialog=new SaveFileDialog{Title=UiLanguage.IsEnglish?"Export custom Python rule":"导出 Python 自定义规则",Filter=UiLanguage.IsEnglish?"Python script (*.py)|*.py":"Python 脚本 (*.py)|*.py",FileName=value.Mode=="access"?"bf2oe-loadout-access.py":value.Mode=="traveler"?"bf2oe-traveler.py":"bf2oe-weapon-slot-unlocks.py"}){if(UiLanguage.ShowDialog(dialog,this)==DialogResult.OK)File.WriteAllText(dialog.FileName,value.Script,new UTF8Encoding(false));}}catch(Exception ex){if(!(ex is IOException||ex is UnauthorizedAccessException||ex is InvalidDataException))throw;UiLanguage.MessageBox(this,ex.Message,"无法导出规则",MessageBoxButtons.OK,MessageBoxIcon.Information);}}
 }
}
