using System;using System.IO;using System.Text;using System.Drawing;using System.Linq;using System.Windows.Forms;
namespace BF2Patcher {
 internal sealed class CustomKitPythonRulesDialog:Form {
  CustomKitUnlockDocument document;
  readonly DataGridView list=new DataGridView{Dock=DockStyle.Fill,ReadOnly=false,AllowUserToAddRows=false,AllowUserToDeleteRows=false,AllowUserToResizeRows=false,RowHeadersVisible=false,MultiSelect=false,SelectionMode=DataGridViewSelectionMode.FullRowSelect,AutoSizeColumnsMode=DataGridViewAutoSizeColumnsMode.Fill,ColumnHeadersHeightSizeMode=DataGridViewColumnHeadersHeightSizeMode.AutoSize};
  readonly Label status=new Label{Dock=DockStyle.Top,AutoSize=true,MaximumSize=new Size(390,0)};
  readonly TextBox intro=new TextBox{Dock=DockStyle.Fill,Multiline=true,ReadOnly=true,ScrollBars=ScrollBars.Vertical,BackColor=SystemColors.Window,Tag=UiLanguage.LiteralText};
  readonly Label advisory=new Label{AutoEllipsis=true,AutoSize=false,Width=600,Height=32,Margin=new Padding(12,6,0,0)};
  static string T(string zh,string en){return UiLanguage.IsEnglish?en:zh;}
  bool updating;
  internal CustomKitUnlockDocument Result;
  internal CustomKitPythonRulesDialog(CustomKitUnlockDocument value){
   document=value.Clone();document.EnsurePythonRules();Text="自定义配装 · Python 规则管理";Font=new Font("Microsoft YaHei UI",9);ClientSize=new Size(1120,740);MinimumSize=new Size(980,620);StartPosition=FormStartPosition.CenterParent;AutoScaleMode=AutoScaleMode.Dpi;
   var shell=new TableLayoutPanel{Dock=DockStyle.Fill,ColumnCount=1,RowCount=5,Padding=new Padding(14)};shell.RowStyles.Add(new RowStyle(SizeType.Absolute,56));shell.RowStyles.Add(new RowStyle(SizeType.Percent,100));shell.RowStyles.Add(new RowStyle(SizeType.Absolute,48));shell.RowStyles.Add(new RowStyle(SizeType.Absolute,42));shell.RowStyles.Add(new RowStyle(SizeType.Absolute,56));Controls.Add(shell);shell.Controls.Add(new Label{Dock=DockStyle.Fill,Text="勾选后保存即可返回主界面，再点击应用写入游戏文件。新配置的示例默认关闭。\n逐级解锁关闭时开放配装池内的普通解锁等级；仍遵守装备条件。关闭一条规则不会关闭其它已启用规则。"},0,0);
   var split=new SplitContainer{Dock=DockStyle.Fill,Size=new Size(1092,560),SplitterDistance=730,Panel1MinSize=550,Panel2MinSize=280};shell.Controls.Add(split,0,1);split.Panel1.Controls.Add(list);var details=new TableLayoutPanel{Dock=DockStyle.Fill,ColumnCount=1,RowCount=2,Padding=new Padding(12,0,0,0)};details.RowStyles.Add(new RowStyle(SizeType.AutoSize));details.RowStyles.Add(new RowStyle(SizeType.Percent,100));details.Controls.Add(status,0,0);details.Controls.Add(intro,0,1);split.Panel2.Controls.Add(details);
   list.Columns.Add(new DataGridViewCheckBoxColumn{Name="enabled",HeaderText=UiLanguage.IsEnglish?"On":"启用",FillWeight=35});list.Columns.Add(new DataGridViewTextBoxColumn{Name="name",HeaderText=UiLanguage.IsEnglish?"Name":"名称",FillWeight=108,ReadOnly=true});list.Columns.Add(new DataGridViewTextBoxColumn{Name="kind",HeaderText=UiLanguage.IsEnglish?"Type":"类型",FillWeight=75,ReadOnly=true});list.Columns.Add(new DataGridViewTextBoxColumn{Name="priority",HeaderText=UiLanguage.IsEnglish?"Priority":"优先级",FillWeight=40,ReadOnly=true});list.Columns.Add(new DataGridViewTextBoxColumn{Name="status",HeaderText=UiLanguage.IsEnglish?"Status":"状态",FillWeight=90,ReadOnly=true});
   list.Columns.Add(new DataGridViewTextBoxColumn{Name="parameters",HeaderText=T("当前参数","Parameters"),FillWeight=92,ReadOnly=true});
   list.AutoSizeRowsMode=DataGridViewAutoSizeRowsMode.AllCellsExceptHeaders;
   list.DefaultCellStyle.WrapMode=DataGridViewTriState.True;
   list.RowTemplate.MinimumHeight=34;
   foreach(DataGridViewColumn column in list.Columns)column.SortMode=DataGridViewColumnSortMode.NotSortable;
   var examples=new FlowLayoutPanel{Dock=DockStyle.Fill,WrapContents=false,AutoScroll=true};shell.Controls.Add(examples,0,2);
   var templates=new ContextMenuStrip();
   foreach(var rule in CustomKitRulePresets.All(UiLanguage.IsEnglish)){
    var preset=rule;
    string name=rule.Id=="builtin_unlock"?KindName("unlock"):rule.Id=="builtin_traveler"?KindName("traveler"):rule.Name;
    var item=templates.Items.Add(name+"    "+CustomKitRulePresets.Summary(rule,UiLanguage.IsEnglish));
    item.Click+=(s,e)=>AddPreset(preset);
   }
   var choose=new Button{Name="pythonPresets",Text=T("添加预设 ▾","Add preset ▾"),AutoSize=true,MinimumSize=new Size(114,30)};
   choose.Click+=(s,e)=>templates.Show(choose,0,choose.Height);
   Disposed+=(s,e)=>templates.Dispose();
   examples.Controls.Add(choose);
   Action(examples,T("检查已启用规则","Review enabled rules"),Review);
   examples.Controls.Add(advisory);
   var actions=new FlowLayoutPanel{Dock=DockStyle.Fill,WrapContents=false,AutoScroll=true};shell.Controls.Add(actions,0,3);Button add=Action(actions,"新建",()=>EditRule(true)),edit=Action(actions,"编辑",()=>EditRule(false)),copy=Action(actions,"复制",Duplicate),remove=Action(actions,"删除",DeleteRule),up=Action(actions,"上移",()=>MoveRule(-1)),down=Action(actions,"下移",()=>MoveRule(1)),import=Action(actions,"导入列表…",Import),export=Action(actions,"导出列表…",Export),help=Action(actions,"接口说明",()=>{using(var dialog=new CustomKitPythonApiDialog())UiLanguage.ShowDialog(dialog,this);});
   var footer=new FlowLayoutPanel{Dock=DockStyle.Fill,FlowDirection=FlowDirection.RightToLeft,WrapContents=false,Padding=new Padding(0,8,0,0)};shell.Controls.Add(footer,0,4);var cancel=new Button{Text="取消",AutoSize=true,MinimumSize=new Size(90,32),DialogResult=DialogResult.Cancel};var ok=new Button{Name="savePythonRules",Text="保存并返回",AutoSize=true,MinimumSize=new Size(110,32)};footer.Controls.AddRange(new Control[]{cancel,ok});CancelButton=cancel;ok.Click+=(s,e)=>{try{SaveRules();DialogResult=DialogResult.OK;Close();}catch(InvalidDataException ex){Error(ex);}};
   list.CurrentCellDirtyStateChanged+=(s,e)=>{if(!updating&&list.IsCurrentCellDirty)list.CommitEdit(DataGridViewDataErrorContexts.Commit);};list.CellValueChanged+=(s,e)=>{if(updating||e.RowIndex<0||e.ColumnIndex!=0)return;string id=(string)list.Rows[e.RowIndex].Tag;bool checkedValue=(bool)list.Rows[e.RowIndex].Cells[0].Value;document.PythonRules.First(r=>r.Id==id).Enabled=checkedValue;RefreshRuleStatus();};list.SelectionChanged+=(s,e)=>{if(!updating)Details();};list.CellDoubleClick+=(s,e)=>{if(e.RowIndex>=0&&e.ColumnIndex!=0)EditRule(false);};Rebuild(document.PythonRules.FirstOrDefault()==null?"":document.PythonRules[0].Id);
  }
  // Toggle synchronously; never queue document writes behind the Save click.
  // Updating status cells avoids clearing/rebuilding rows inside a grid event.
  void RefreshRuleStatus(){
   updating=true;
   try{
    var winners=document.EffectivePythonRules().ToDictionary(r=>r.Kind);
    int covered=0;
    foreach(DataGridViewRow row in list.Rows){
     var rule=document.PythonRules[row.Index];
     bool overridden=rule.Enabled&&winners[rule.Kind].Id!=rule.Id;
     if(overridden)covered++;
     string text=!rule.Enabled?T("关闭","Off"):overridden?T("被覆盖","Overridden"):T("已选用","Selected");
     var cell=row.Cells[4];
     cell.Value=text;cell.ToolTipText=RuleStatus(rule);
     cell.Style.ForeColor=overridden?Color.DarkOrange:rule.Enabled?Color.DarkGreen:Color.Empty;
     cell.Style.BackColor=overridden?Color.LemonChiffon:Color.Empty;
    }
    advisory.ForeColor=covered>0?Color.SaddleBrown:SystemColors.ControlText;
    advisory.Text=covered==0?T("同一类型只运行排在最上面的已启用规则。","Only the first enabled rule of each type runs."):
     T(covered+" 条已启用规则被覆盖。上移目标规则或关闭优先项。",covered+" enabled rule(s) overridden. Move the desired rule up or turn off the earlier one.");
   }finally{updating=false;}
   Details();
  }
  void Review(){
   list.EndEdit();
   string issues=CustomKitRuleChecks.Review(document,UiLanguage.IsEnglish);
   if(!document.EffectivePythonRules().Any())issues=T("没有启用的规则。","No rules are enabled.");
   UiLanguage.MessageBox(this,issues.Length>0?issues:T("静态检查未发现问题。脚本未执行。","No static issues found. No script was executed."),
    T("规则预检","Rule preflight"),MessageBoxButtons.OK,MessageBoxIcon.Information);
  }
  internal void SaveRules(){list.EndEdit();document.Write();Result=document.Clone();}
  static Button Action(FlowLayoutPanel parent,string text,System.Action action){var button=new Button{Text=text,AutoSize=true};button.Click+=(s,e)=>action();parent.Controls.Add(button);return button;}
  string SelectedId{get{return list.SelectedRows.Count==0?"":(string)list.SelectedRows[0].Tag;}}
  static string KindName(string kind){if(kind=="access")return UiLanguage.IsEnglish?"Loadout access":"配装界面启用条件";return UiLanguage.IsEnglish?(kind=="traveler"?"Traveler":"Weapon progression"):(kind=="traveler"?"旅行者":"武器逐级解锁");}
  string RuleStatus(CustomKitPythonRule rule){if(!rule.Enabled)return UiLanguage.IsEnglish?"Off":"已关闭";var effective=document.EffectivePythonRules().First(r=>r.Kind==rule.Kind);return effective.Id==rule.Id?(UiLanguage.IsEnglish?"On (highest priority)":"已启用（本类优先）"):(UiLanguage.IsEnglish?"Overridden by "+effective.Name:"被「"+effective.Name+"」覆盖");}
  void Rebuild(string select){
   updating=true;
   list.Rows.Clear();
   int target=-1;
   for(int i=0;i<document.PythonRules.Count;i++){
    var rule=document.PythonRules[i];
    int at=list.Rows.Add(rule.Enabled,rule.Name,KindName(rule.Kind),i+1,"",CustomKitRulePresets.Summary(rule,UiLanguage.IsEnglish));
    list.Rows[at].Tag=rule.Id;
    if(rule.Id==select)target=at;
   }
   list.ClearSelection();
   list.CurrentCell=target<0?null:list.Rows[target].Cells[1];
   if(target>=0)list.Rows[target].Selected=true;
   updating=false;
   RefreshRuleStatus();
  }
  void Details(){
   var rule=document.PythonRules.FirstOrDefault(r=>r.Id==SelectedId);
   if(rule==null){status.Text=T("选择规则查看简介。","Select a rule to see its description.");intro.Clear();return;}
   string kind=CustomKitRulePresets.IsTemplate(rule.Script)?T("预设","Preset"):T("自定义","Custom");
   status.Text=rule.Name+"\n"+kind+" · "+KindName(rule.Kind)+"\n"+
     T("当前参数  ","Parameters  ")+CustomKitRulePresets.Summary(rule,UiLanguage.IsEnglish)+"\n"+
     T("状态  ","Status  ")+RuleStatus(rule)+"\n";
   string issue=CustomKitRuleChecks.Check(rule.ToProgression(),UiLanguage.IsEnglish);
   if(issue!="")status.Text+=T("预检提示  ","Preflight  ")+issue+"\n";
   intro.Text=rule.Description.Replace("\n",Environment.NewLine);
  }
  void Error(InvalidDataException ex){UiLanguage.MessageBox(this,ex.Message,"规则未更新",MessageBoxButtons.OK,MessageBoxIcon.Information);}
  bool Change(System.Action<CustomKitUnlockDocument> action,string select){try{var next=document.Clone();action(next);next.Write();document=next;Rebuild(select);return true;}catch(InvalidDataException ex){Error(ex);Rebuild(select);return false;}}
  void AddPreset(CustomKitPythonRule preset){
   var existing=document.PythonRules.FirstOrDefault(r=>r.Kind==preset.Kind&&r.Script==preset.Script);
   if(existing!=null){Rebuild(existing.Id);return;}
   if(document.PythonRules.Any(r=>String.Equals(r.Id,preset.Id,StringComparison.OrdinalIgnoreCase)))
    preset.Id="r"+Guid.NewGuid().ToString("N");
   Change(next=>next.PythonRules.Insert(preset.Kind=="access"?0:next.PythonRules.Count,preset),preset.Id);
  }
  void EditRule(bool create){var original=create?new CustomKitPythonRule{Id="r"+Guid.NewGuid().ToString("N"),Name=T("自定义规则","Custom rule"),Description=""}:document.PythonRules.FirstOrDefault(r=>r.Id==SelectedId);if(original==null)return;CustomKitProgressionDialog editor=null;using(editor=new CustomKitProgressionDialog(original.ToProgression(),candidate=>{var updated=original.Clone();updated.Apply(candidate);updated.Name=editor.RuleName;updated.Description=editor.RuleDescription;var next=document.Clone();int at=next.PythonRules.FindIndex(r=>r.Id==original.Id);if(at>=0)next.PythonRules[at]=updated;else next.PythonRules.Add(updated);next.Write();})){editor.SetMetadata(original.Name,original.Description);if(!create)editor.LockRuleType();if(UiLanguage.ShowDialog(editor,this)!=DialogResult.OK)return;var rule=original.Clone();rule.Apply(editor.Result);rule.Name=editor.RuleName;rule.Description=editor.RuleDescription;Change(next=>{int at=next.PythonRules.FindIndex(r=>r.Id==rule.Id);if(at>=0)next.PythonRules[at]=rule;else next.PythonRules.Add(rule);},rule.Id);}}
  void Duplicate(){var source=document.PythonRules.FirstOrDefault(r=>r.Id==SelectedId);if(source==null)return;var rule=source.Clone();rule.Id="r"+Guid.NewGuid().ToString("N");rule.Name=rule.Name.Substring(0,Math.Min(UiLanguage.IsEnglish?43:45,rule.Name.Length))+T(" 副本"," copy");rule.Enabled=false;Change(next=>next.PythonRules.Insert(next.PythonRules.FindIndex(r=>r.Id==source.Id)+1,rule),rule.Id);}
  void DeleteRule(){string id=SelectedId;if(id=="")return;int at=document.PythonRules.FindIndex(r=>r.Id==id);Change(next=>next.PythonRules.RemoveAll(r=>r.Id==id),document.PythonRules.Count<=1?"":document.PythonRules[at==0?1:at-1].Id);}
  void MoveRule(int delta){string id=SelectedId;int at=document.PythonRules.FindIndex(r=>r.Id==id);if(at<0||at+delta<0||at+delta>=document.PythonRules.Count)return;Change(next=>{var rule=next.PythonRules[at];next.PythonRules.RemoveAt(at);next.PythonRules.Insert(at+delta,rule);},id);}
  void Import(){using(var dialog=new OpenFileDialog{Title=UiLanguage.IsEnglish?"Import and replace Python rules":"导入并替换 Python 规则列表",Filter=UiLanguage.IsEnglish?"Rules JSON (*.json)|*.json":"规则 JSON (*.json)|*.json",CheckFileExists=true}){if(UiLanguage.ShowDialog(dialog,this)!=DialogResult.OK)return;try{if(new FileInfo(dialog.FileName).Length>CustomKitUnlockDocument.MaximumLength*3)throw new InvalidDataException("规则文件过大。");var incoming=CustomKitUnlockDocument.Read(File.ReadAllText(dialog.FileName,new UTF8Encoding(false,true)));incoming.EnsurePythonRules();var rules=incoming.GetPythonRules();Change(next=>{next.PythonRules.Clear();next.PythonRules.AddRange(rules.Select(r=>r.Clone()));},rules.FirstOrDefault()==null?"":rules[0].Id);}catch(Exception ex){if(!(ex is IOException||ex is UnauthorizedAccessException||ex is DecoderFallbackException||ex is InvalidDataException))throw;UiLanguage.MessageBox(this,ex.Message,"无法导入规则",MessageBoxButtons.OK,MessageBoxIcon.Information);}}}
  void Export(){using(var dialog=new SaveFileDialog{Title=UiLanguage.IsEnglish?"Export Python rules":"导出 Python 规则列表",Filter=UiLanguage.IsEnglish?"Rules JSON (*.json)|*.json":"规则 JSON (*.json)|*.json",FileName="bf2oe-python-rules.json"}){if(UiLanguage.ShowDialog(dialog,this)!=DialogResult.OK)return;try{File.WriteAllText(dialog.FileName,document.Write(),new UTF8Encoding(false));}catch(Exception ex){if(!(ex is IOException||ex is UnauthorizedAccessException||ex is InvalidDataException))throw;UiLanguage.MessageBox(this,ex.Message,"无法导出规则",MessageBoxButtons.OK,MessageBoxIcon.Information);}}}
 }
}
