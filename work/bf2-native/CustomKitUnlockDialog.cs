using System;
using System.IO;
using System.Text;
using System.Drawing;
using System.Linq;
using System.Windows.Forms;
namespace BF2Patcher {
    internal sealed class CustomKitUnlockDialog : Form {
        CustomKitUnlockDocument document;
        internal string GameExecutablePath;
        readonly DataGridView rules = new DataGridView { Dock=DockStyle.Fill, ReadOnly=true, AllowUserToAddRows=false, AllowUserToDeleteRows=false, MultiSelect=false, SelectionMode=DataGridViewSelectionMode.FullRowSelect, RowHeadersVisible=false, AutoGenerateColumns=false, ColumnHeadersHeightSizeMode=DataGridViewColumnHeadersHeightSizeMode.AutoSize };
        readonly TextBox search = new TextBox { Dock=DockStyle.Fill }, equipment = new TextBox { Width=326, MaxLength=63 }, title = new TextBox { Width=326, MaxLength=48 };
        readonly CheckedListBox teams = new CheckedListBox { Width=326, Height=57, CheckOnClick=true, IntegralHeight=false }, classes = new CheckedListBox { Width=326, Height=170, CheckOnClick=true, IntegralHeight=false };
        readonly Label custom = new Label { AutoSize=true, MaximumSize=new Size(326,0) }, summary = new Label { AutoSize=true, MaximumSize=new Size(326,0) };
        readonly Button clearCustom = new Button { Text=L("清除离线条件","Clear offline filter"), Width=326, Height=30 };
        readonly Button progression = new Button { Text="Python 游戏规则…", AutoSize=true };
        string selectedEquipment="", condition=""; int contexts=16383; bool updating, dirty;
        static readonly string[] ClassNames={"特种兵","狙击手","突击兵","补给兵","工程兵","医疗兵","反坦克兵"};
        readonly Label[] cells = new Label[14];
        static string L(string zh,string en){return UiLanguage.IsEnglish?en:zh;}
        static Label Caption(string text){return new Label{Text=text,AutoSize=true,MaximumSize=new Size(326,0),Margin=new Padding(3,8,3,3)};}
        public CustomKitUnlockDialog(Settings settings) {
            document=CustomKitUnlockDocument.Read(settings.CustomKitUnlockRules);
            Text="自定义配装 · 装备解锁条件";Font=new Font("Microsoft YaHei UI",9);ClientSize=new Size(1110,760);MinimumSize=new Size(1000,680);StartPosition=FormStartPosition.CenterParent;AutoScaleMode=AutoScaleMode.Dpi;
            var shell=new TableLayoutPanel{Dock=DockStyle.Fill,ColumnCount=1,RowCount=3,Padding=new Padding(12)};shell.RowStyles.Add(new RowStyle(SizeType.Absolute,54));shell.RowStyles.Add(new RowStyle(SizeType.Percent,100));shell.RowStyles.Add(new RowStyle(SizeType.Absolute,52));Controls.Add(shell);
            shell.Controls.Add(new Label{Dock=DockStyle.Fill,Text=L("在右侧选择允许的阵营和兵种。批量设置可将当前选择应用到多件装备。\n这些条件仅影响配装池和已保存方案，不移除默认装备。确定后请在主界面应用。","Choose allowed teams and kits on the right. Use Batch edit to apply this scope to multiple items.\nConditions affect the loadout pool and saved choices. Default equipment is kept. Click OK, then Apply in the main window.")},0,0);
            var body=new TableLayoutPanel{Dock=DockStyle.Fill,ColumnCount=2};body.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));body.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute,420));shell.Controls.Add(body,0,1);
            var left=new TableLayoutPanel{Dock=DockStyle.Fill,ColumnCount=1,RowCount=4};left.RowStyles.Add(new RowStyle(SizeType.Absolute,32));left.RowStyles.Add(new RowStyle(SizeType.Percent,100));left.RowStyles.Add(new RowStyle(SizeType.Absolute,78));left.RowStyles.Add(new RowStyle(SizeType.Absolute,140));
            body.Controls.Add(left,0,0);
            var filter=new TableLayoutPanel{Dock=DockStyle.Fill,ColumnCount=2,RowCount=1,Margin=Padding.Empty};
            filter.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
            filter.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));
            filter.Controls.Add(new Label{Text=L("搜索代码或说明","Find code or description"),AutoSize=true,Anchor=AnchorStyles.Left},0,0);
            filter.Controls.Add(search,1,0);left.Controls.Add(filter,0,0);left.Controls.Add(rules,0,1);
            left.Controls.Add(BuildPreview(),0,3);
            foreach(var column in new[]{new DataGridViewTextBoxColumn{Name="Equipment",HeaderText=UiLanguage.IsEnglish?"Equipment code":"装备调用代码",DataPropertyName="Equipment",AutoSizeMode=DataGridViewAutoSizeColumnMode.Fill,FillWeight=42},new DataGridViewTextBoxColumn{Name="Title",HeaderText=UiLanguage.IsEnglish?"Description":"说明",AutoSizeMode=DataGridViewAutoSizeColumnMode.Fill,FillWeight=30},new DataGridViewTextBoxColumn{Name="Policy",HeaderText=UiLanguage.IsEnglish?"Allowed":"开放组合",Width=100}})rules.Columns.Add(column);
            var actions=new FlowLayoutPanel{Dock=DockStyle.Fill,WrapContents=true,AutoScroll=true};var add=new Button{Text="新增规则",AutoSize=true};var remove=new Button{Text="删除规则",AutoSize=true};var import=new Button{Text="导入条件结果…",AutoSize=true};var export=new Button{Text="导出规则…",AutoSize=true};var batch=new Button{Name="batchEquipment",Text=L("批量设置…","Batch edit…"),AutoSize=true};
            var catalog=new Button{Name="catalogEquipment",Text=L("装备目录与分类…","Equipment catalog…"),AutoSize=true};
            catalog.Click+=(s,e)=>OpenCatalog();
            batch.Click+=(s,e)=>BatchEdit();
            actions.Controls.AddRange(new Control[]{catalog,add,batch,remove,import,export,progression});left.Controls.Add(actions,0,2);
            var editor=new FlowLayoutPanel{Dock=DockStyle.Fill,FlowDirection=FlowDirection.TopDown,WrapContents=false,AutoScroll=true,Padding=new Padding(12,0,0,0)};body.Controls.Add(editor,1,0);
            editor.Controls.Add(Caption("装备调用代码"));editor.Controls.Add(equipment);editor.Controls.Add(Caption(L("在“装备目录与分类”中勾选，或输入代码（如 usrif_m16a2）。同名代码共用规则。","Select from the catalog or enter a code such as usrif_m16a2. Sources with the same code share one rule.")));editor.Controls.Add(Caption("规则说明"));editor.Controls.Add(title);
            teams.Items.AddRange(UiLanguage.IsEnglish?new object[]{"Team 1","Team 2"}:new object[]{"阵营 1","阵营 2"});classes.Items.AddRange((UiLanguage.IsEnglish?new[]{"Special Forces","Sniper","Assault","Support","Engineer","Medic","Anti-Tank"}:ClassNames).Cast<object>().ToArray());
            AddOptions(editor,teams,L("允许阵营","Teams"));
            AddOptions(editor,classes,L("允许兵种","Kits"));
            editor.Controls.Add(custom);editor.Controls.Add(clearCustom);
            var save=new Button{Text="保存当前装备规则",Width=326,Height=32};editor.Controls.Add(save);
            var footer=new FlowLayoutPanel{Dock=DockStyle.Fill,FlowDirection=FlowDirection.RightToLeft,WrapContents=false,Padding=new Padding(0,10,0,0)};shell.Controls.Add(footer,0,2);var cancel=new Button{Text="取消",DialogResult=DialogResult.Cancel,Width=92,Height=32};var ok=new Button{Text="确定",Width=92,Height=32};footer.Controls.AddRange(new Control[]{cancel,ok});AcceptButton=ok;CancelButton=cancel;
            equipment.TextChanged+=(s,e)=>MarkDirty();title.TextChanged+=(s,e)=>MarkDirty();teams.ItemCheck+=ScopeChanged;classes.ItemCheck+=ScopeChanged;
            save.Click+=(s,e)=>TrySave();ok.Click+=(s,e)=>{if(TrySave()){DialogResult=DialogResult.OK;Close();}};add.Click+=(s,e)=>AddRule();remove.Click+=(s,e)=>DeleteCurrent();import.Click+=(s,e)=>ImportFile();export.Click+=(s,e)=>ExportFile();clearCustom.Click+=(s,e)=>{condition="";contexts=16383;dirty=true;UpdateSummary();};
            progression.Click+=(s,e)=>{if(!TrySave())return;using(var dialog=new CustomKitPythonRulesDialog(document)){if(UiLanguage.ShowDialog(dialog,this)==DialogResult.OK){document=dialog.Result;UpdateProgression();}}};UpdateProgression();
            rules.SelectionChanged+=(s,e)=>{if(updating||rules.SelectedRows.Count==0)return;var name=(string)rules.SelectedRows[0].Cells[0].Value;if(String.Equals(name,selectedEquipment,StringComparison.OrdinalIgnoreCase))return;if(!TrySave()){RebuildList(selectedEquipment);return;}LoadEditor(document.Rules.First(r=>String.Equals(r.Equipment,name,StringComparison.OrdinalIgnoreCase)));RebuildList(name);};
            search.TextChanged+=(s,e)=>{if(!updating&&TrySave())RebuildList(selectedEquipment);};RebuildList("");LoadEditor(null);
        }
        void MarkDirty(){if(!updating)dirty=true;}
        void UpdateProgression(){var effective=document.EffectivePythonRules();progression.Text=UiLanguage.IsEnglish?"Python rules: "+effective.Count+" active types…":"Python 规则管理："+effective.Count+" 类生效…";}
        static int Bits(CheckedListBox list){int mask=0;for(int i=0;i<list.Items.Count;i++)if(list.GetItemChecked(i))mask|=1<<i;return mask;}
        static void Checks(CheckedListBox list,int mask){for(int i=0;i<list.Items.Count;i++)list.SetItemChecked(i,(mask&(1<<i))!=0);}
        void LoadEditor(CustomKitUnlockRule rule){updating=true;selectedEquipment=rule==null?"":rule.Equipment;if(rule==null){rules.ClearSelection();rules.CurrentCell=null;}equipment.Text=selectedEquipment;title.Text=rule==null?"":rule.Title;Checks(teams,rule==null?3:rule.Teams);Checks(classes,rule==null?127:rule.Classes);condition=rule==null?"":rule.Condition;contexts=rule==null?16383:rule.Contexts;dirty=false;updating=false;UpdateSummary();}
        static void AddOptions(FlowLayoutPanel editor,CheckedListBox list,string caption){
            var row=new FlowLayoutPanel{Width=326,Height=34,WrapContents=false,Margin=new Padding(3,5,3,0)};
            row.Controls.Add(Caption(caption));
            var all=new Button{Text=L("全选","All"),Width=64,Height=28};
            var none=new Button{Text=L("清空","None"),Width=64,Height=28};
            var invert=new Button{Text=L("反选","Invert"),Width=64,Height=28};
            all.Click+=(s,e)=>Checks(list,-1);none.Click+=(s,e)=>Checks(list,0);
            invert.Click+=(s,e)=>Checks(list,~Bits(list));
            row.Controls.AddRange(new Control[]{all,none,invert});
            list.Height=list.ItemHeight*list.Items.Count+8;
            editor.Controls.Add(row);editor.Controls.Add(list);
        }
        void ScopeChanged(object sender,ItemCheckEventArgs e){
            if(updating)return;
            dirty=true;
            // ItemCheck runs before the new checkbox state has been committed.
            var list=(CheckedListBox)sender;
            int next=Bits(list)&~(1<<e.Index);
            if(e.NewValue==CheckState.Checked)next|=1<<e.Index;
            UpdateSummary(list==teams?next:Bits(teams),list==classes?next:Bits(classes));
        }
        Control BuildPreview(){
            var table=new TableLayoutPanel{Dock=DockStyle.Fill,ColumnCount=8,RowCount=4,Margin=Padding.Empty};
            for(int col=0;col<8;col++)table.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,12.5f));
            for(int row=0;row<4;row++)table.RowStyles.Add(new RowStyle(SizeType.Percent,25));
            summary.Dock=DockStyle.Fill;summary.AutoSize=false;summary.MaximumSize=Size.Empty;
            summary.TextAlign=ContentAlignment.MiddleLeft;summary.UseMnemonic=false;
            table.Controls.Add(summary,0,0);table.SetColumnSpan(summary,8);
            string[] names=UiLanguage.IsEnglish?new[]{"SF","Sniper","Assault","Support","Eng.","Medic","AT"}:ClassNames;
            for(int col=0;col<7;col++)table.Controls.Add(Cell(names[col]),col+1,1);
            for(int side=0;side<2;side++){
                table.Controls.Add(Cell(L("阵营 ","Team ")+(side+1)),0,side+2);
                for(int col=0;col<7;col++){
                    var cell=Cell("");cells[side*7+col]=cell;
                    table.Controls.Add(cell,col+1,side+2);
                }
            }
            return table;
        }
        static Label Cell(string text){
            return new Label{Text=text,Dock=DockStyle.Fill,TextAlign=ContentAlignment.MiddleCenter,Margin=new Padding(1),Tag=UiLanguage.LiteralText};
        }
        void UpdateSummary(){UpdateSummary(Bits(teams),Bits(classes));}
        void UpdateSummary(int teamMask,int classMask){
            var rule=new CustomKitUnlockRule{Teams=teamMask,Classes=classMask,Condition=condition,Contexts=contexts};
            int mask=CustomKitUnlockDocument.EffectiveMask(rule);
            int count=0;
            for(int i=0;i<cells.Length;i++){
                bool allowed=(mask&(1<<i))!=0;
                bool excluded=(teamMask&(1<<(i/7)))==0||(classMask&(1<<(i%7)))==0;
                var cell=cells[i];
                cell.Text=allowed?L("允许","Yes"):excluded?"—":L("条件","Filter");
                cell.BackColor=allowed?Color.FromArgb(210,238,220):excluded?SystemColors.Control:Color.FromArgb(255,232,186);
                cell.ForeColor=allowed?Color.FromArgb(21,87,51):excluded?SystemColors.GrayText:Color.FromArgb(115,65,0);
                if(allowed)count++;
            }
            summary.Text=L("规则预览  ·  允许组合 ","Rule preview  ·  Allowed combinations: ")+count+" / 14"+(count==0?L("   ·   所有组合均被禁用","   ·   All combinations are blocked"):"");
            summary.ForeColor=count==0?Color.Firebrick:SystemColors.ControlText;
            custom.Text=condition.Length==0?L("未导入离线条件。","No offline filter imported."):
                L("离线条件：","Offline filter: ")+condition+Environment.NewLine+
                L("矩阵中的“条件”表示被导入结果排除，数据改变后需重新导入。","Filter marks combinations blocked by the imported result. Reimport after data changes.");
            custom.UseMnemonic=false;clearCustom.Visible=condition.Length>0;
        }
        void OpenCatalog(){
            if(!TrySave())return;
            using(var picker=new CustomKitCatalogDialog(document,GameExecutablePath,Bits(teams),Bits(classes),
                    CheckedNames(teams)+" · "+CheckedNames(classes))){
                if(UiLanguage.ShowDialog(picker,this)!=DialogResult.OK)return;
                document=picker.Result;
                if(picker.Codes.Length>0)ShowApplied(picker.Codes[0]);
                else RebuildList(selectedEquipment);
            }
        }
        internal void ApplyScope(string[] codes,int teamMask,int classMask){
            var next=document.Clone();
            string first=SetScope(next,codes,teamMask,classMask);
            next.Write();document=next;
            ShowApplied(first);
        }
        internal static string SetScope(CustomKitUnlockDocument next,string[] codes,int teamMask,int classMask){
            var targets=codes.Where(c=>!String.IsNullOrWhiteSpace(c)).Select(c=>c.Trim()).Distinct(StringComparer.OrdinalIgnoreCase).ToArray();
            if(targets.Length==0)throw new InvalidDataException(L("请勾选装备或输入调用代码。","Select equipment or enter at least one code."));
            if(targets.Length>CustomKitUnlockDocument.MaximumRules)
                throw new InvalidDataException(L("解锁规则最多 ","At most ")+CustomKitUnlockDocument.MaximumRules+L(" 条。"," equipment codes are allowed."));
            foreach(var code in targets){
                var rule=next.Rules.FirstOrDefault(r=>String.Equals(r.Equipment,code,StringComparison.OrdinalIgnoreCase));
                if(rule==null){
                    rule=new CustomKitUnlockRule{Equipment=code};
                    next.Rules.Add(rule);
                }
                rule.Teams=teamMask;
                rule.Classes=classMask;
            }
            return targets[0];
        }
        void ShowApplied(string code){
            updating=true;search.Clear();updating=false;
            var first=document.Rules.First(r=>String.Equals(r.Equipment,code,StringComparison.OrdinalIgnoreCase));
            LoadEditor(first);RebuildList(first.Equipment);
        }
        static string CheckedNames(CheckedListBox list){
            return list.CheckedItems.Count==0?L("无","None"):String.Join(", ",list.CheckedItems.Cast<string>().ToArray());
        }
        void BatchEdit(){
            if(!TrySave())return;
            int teamMask=Bits(teams),classMask=Bits(classes);
            using(var dialog=new Form{Text=L("批量设置阵营和兵种","Batch team and kit settings"),Font=Font,ClientSize=new Size(680,570),MinimumSize=new Size(620,500),ShowInTaskbar=false,StartPosition=FormStartPosition.CenterParent,AutoScaleMode=AutoScaleMode.Dpi}){
                var panel=new TableLayoutPanel{Dock=DockStyle.Fill,Padding=new Padding(14),ColumnCount=1,RowCount=6};
                foreach(float height in new float[]{102,34,0,30,96,48})panel.RowStyles.Add(height==0?new RowStyle(SizeType.Percent,100):new RowStyle(SizeType.Absolute,height));
                dialog.Controls.Add(panel);
                var note=new Label{Dock=DockStyle.Fill,UseMnemonic=false,Text=L("将右侧选择应用到勾选或输入的装备，已有说明和离线条件保留。","Apply the current scope to checked or typed codes. Existing descriptions and offline filters are preserved.")+
                    Environment.NewLine+L("阵营：","Teams: ")+CheckedNames(teams)+Environment.NewLine+L("兵种：","Kits: ")+CheckedNames(classes)};
                if(teamMask==0||classMask==0){note.ForeColor=Color.Firebrick;note.Text+=Environment.NewLine+L("当前选择会禁用这些装备的全部组合。","This scope blocks every combination for the selected items.");}
                panel.Controls.Add(note,0,0);
                var actions=new FlowLayoutPanel{Dock=DockStyle.Fill,WrapContents=false,Margin=Padding.Empty};
                var checkAll=new Button{Text=L("全选列表","Check all"),AutoSize=true};
                var clear=new Button{Text=L("取消全选","Uncheck all"),AutoSize=true};
                var count=new Label{Text=L("已选 0 项","0 checked"),AutoSize=true,Margin=new Padding(8,8,0,0)};
                actions.Controls.AddRange(new Control[]{checkAll,clear,count});panel.Controls.Add(actions,0,1);
                var existing=new CheckedListBox{Name="existingEquipment",Dock=DockStyle.Fill,CheckOnClick=true,HorizontalScrollbar=true,IntegralHeight=false};
                foreach(var item in document.Rules)existing.Items.Add(item.Equipment+(item.Title.Length==0?"":"  ·  "+item.Title));
                existing.ItemCheck+=(s,e)=>{
                    int total=existing.CheckedItems.Count+(e.NewValue==CheckState.Checked?1:-1);
                    count.Text=UiLanguage.IsEnglish?total+" checked":"已选 "+total+" 项";
                };
                checkAll.Click+=(s,e)=>{for(int i=0;i<existing.Items.Count;i++)existing.SetItemChecked(i,true);};
                clear.Click+=(s,e)=>{for(int i=0;i<existing.Items.Count;i++)existing.SetItemChecked(i,false);};
                panel.Controls.Add(existing,0,2);
                panel.Controls.Add(new Label{Text=L("粘贴调用代码（换行、空格或逗号分隔）。自动新增缺少的代码。","Paste codes separated by spaces, commas or lines. New codes will be added."),Dock=DockStyle.Fill,TextAlign=ContentAlignment.MiddleLeft},0,3);
                var input=new TextBox{Name="batchCodes",Dock=DockStyle.Fill,Multiline=true,AcceptsReturn=true,ScrollBars=ScrollBars.Vertical};
                panel.Controls.Add(input,0,4);
                var footer=new FlowLayoutPanel{Dock=DockStyle.Fill,FlowDirection=FlowDirection.RightToLeft,WrapContents=false};
                var cancel=new Button{Text="取消",DialogResult=DialogResult.Cancel,Width=95,Height=32};
                var apply=new Button{Name="applyBatch",Text=L("应用到规则列表","Apply to list"),Width=148,Height=32};
                footer.Controls.AddRange(new Control[]{cancel,apply});panel.Controls.Add(footer,0,5);dialog.CancelButton=cancel;
                apply.Click+=(s,e)=>{
                    var typed=input.Text.Split(new[]{'\n','\r',' ','\t',',','，'},StringSplitOptions.RemoveEmptyEntries);
                    var checkedCodes=existing.CheckedIndices.Cast<int>().Select(i=>document.Rules[i].Equipment);
                    try{ApplyScope(checkedCodes.Concat(typed).ToArray(),teamMask,classMask);dialog.DialogResult=DialogResult.OK;dialog.Close();}
                    catch(InvalidDataException ex){UiLanguage.MessageBox(dialog,ex.Message,L("批量设置未保存","Batch not applied"),MessageBoxButtons.OK,MessageBoxIcon.Information);}
                };
                UiLanguage.ShowDialog(dialog,this);
            }
        }
        void AddRule(){
            if(!TrySave())return;
            using(var dialog=new Form{Text="新增装备解锁规则",Font=Font,ClientSize=new Size(460,220),FormBorderStyle=FormBorderStyle.FixedDialog,MaximizeBox=false,MinimizeBox=false,ShowInTaskbar=false,StartPosition=FormStartPosition.CenterParent,AutoScaleMode=AutoScaleMode.Dpi}){
                var shell=new TableLayoutPanel{Dock=DockStyle.Fill,ColumnCount=1,RowCount=4,Padding=new Padding(12)};shell.RowStyles.Add(new RowStyle(SizeType.AutoSize));shell.RowStyles.Add(new RowStyle(SizeType.Absolute,32));shell.RowStyles.Add(new RowStyle(SizeType.Percent,100));shell.RowStyles.Add(new RowStyle(SizeType.Absolute,48));dialog.Controls.Add(shell);
                shell.Controls.Add(new Label{Text="装备调用代码",AutoSize=true},0,0);var code=new TextBox{Name="EquipmentCode",Dock=DockStyle.Fill,MaxLength=63};shell.Controls.Add(code,0,1);shell.Controls.Add(new Label{Dock=DockStyle.Fill,Text="例如 usrif_m16a2。请填写实际装备的调用代码，仅限英文字母、数字、下划线或连字符。\n新增后可在右侧设置阵营、兵种和规则说明。"},0,2);
                var footer=new FlowLayoutPanel{Dock=DockStyle.Fill,FlowDirection=FlowDirection.RightToLeft,WrapContents=false,Padding=new Padding(0,6,0,0)};var cancel=new Button{Text="取消",DialogResult=DialogResult.Cancel,Width=92,Height=30};var create=new Button{Text="新增规则",Width=100,Height=30};footer.Controls.AddRange(new Control[]{cancel,create});shell.Controls.Add(footer,0,3);dialog.AcceptButton=create;dialog.CancelButton=cancel;
                CustomKitUnlockDocument candidate=null;string name="";
                create.Click+=(s,e)=>{try{name=code.Text.Trim();if(name.Length==0)throw new InvalidDataException("请输入装备调用代码。");if(document.Rules.Any(rule=>String.Equals(rule.Equipment,name,StringComparison.OrdinalIgnoreCase)))throw new InvalidDataException("该装备已存在规则，请在列表中选中后编辑。");var next=document.Clone();next.Rules.Add(new CustomKitUnlockRule{Equipment=name});next.Write();candidate=next;dialog.DialogResult=DialogResult.OK;dialog.Close();}catch(InvalidDataException ex){UiLanguage.MessageBox(dialog,ex.Message,"无法新增规则",MessageBoxButtons.OK,MessageBoxIcon.Information);code.Focus();code.SelectAll();}};
                dialog.Shown+=(s,e)=>code.Focus();if(UiLanguage.ShowDialog(dialog,this)!=DialogResult.OK)return;document=candidate;updating=true;search.Clear();updating=false;LoadEditor(document.Rules.First(rule=>rule.Equipment==name));RebuildList(name);
            }
        }
        bool TrySave(){try{SaveCurrent();return true;}catch(InvalidDataException ex){UiLanguage.MessageBox(this,ex.Message,"规则未保存",MessageBoxButtons.OK,MessageBoxIcon.Information);return false;}}
        internal void SaveCurrent(){if(!dirty)return;if(equipment.Text.Length==0&&title.Text.Length==0&&selectedEquipment.Length==0){dirty=false;return;}var next=document.Clone();var rule=new CustomKitUnlockRule{Equipment=equipment.Text.Trim(),Title=title.Text,Teams=Bits(teams),Classes=Bits(classes),Condition=condition,Contexts=contexts};int existing=next.Rules.FindIndex(r=>String.Equals(r.Equipment,selectedEquipment,StringComparison.OrdinalIgnoreCase));if(existing>=0)next.Rules[existing]=rule;else next.Rules.Add(rule);next.Write();document=next;selectedEquipment=rule.Equipment;dirty=false;RebuildList(selectedEquipment);UpdateSummary();}
        void RebuildList(string select){updating=true;rules.Rows.Clear();string filter=search.Text;int target=-1;foreach(var rule in document.Rules.Where(r=>r.Equipment.IndexOf(filter,StringComparison.OrdinalIgnoreCase)>=0||r.Title.IndexOf(filter,StringComparison.OrdinalIgnoreCase)>=0)){int mask=CustomKitUnlockDocument.EffectiveMask(rule),row=rules.Rows.Add(rule.Equipment,rule.Title,Enumerable.Range(0,14).Count(i=>(mask&(1<<i))!=0)+" / 14");if(String.Equals(rule.Equipment,select,StringComparison.OrdinalIgnoreCase))target=row;}rules.ClearSelection();rules.CurrentCell=target<0?null:rules.Rows[target].Cells[0];if(target>=0)rules.Rows[target].Selected=true;updating=false;}
        void DeleteCurrent(){if(selectedEquipment.Length==0)return;document.Rules.RemoveAll(r=>String.Equals(r.Equipment,selectedEquipment,StringComparison.OrdinalIgnoreCase));RebuildList("");LoadEditor(null);}
        internal void ImportDocument(string value){var incoming=CustomKitUnlockDocument.Read(value);SaveCurrent();var next=document.Clone();foreach(var rule in incoming.Rules){next.Rules.RemoveAll(r=>String.Equals(r.Equipment,rule.Equipment,StringComparison.OrdinalIgnoreCase));next.Rules.Add(rule.Clone());}foreach(var entry in incoming.Catalog){next.Catalog.RemoveAll(r=>String.Equals(r.Code,entry.Code,StringComparison.OrdinalIgnoreCase));next.Catalog.Add(entry);}if(incoming.ContainsPythonRules||incoming.ContainsProgression){next.EnsurePythonRules();next.PythonRules.Clear();next.PythonRules.AddRange(incoming.GetPythonRules().Select(r=>r.Clone()));}next.Write();document=next;RebuildList("");LoadEditor(null);UpdateProgression();}
        void ImportFile(){using(var dialog=new OpenFileDialog{Title=UiLanguage.IsEnglish?"Import Python-generated equipment rules":"导入 Python 生成的装备规则",Filter=UiLanguage.IsEnglish?"Rules JSON (*.json)|*.json":"规则 JSON (*.json)|*.json",CheckFileExists=true}){if(UiLanguage.ShowDialog(dialog,this)!=DialogResult.OK)return;try{var info=new FileInfo(dialog.FileName);if(info.Length>CustomKitUnlockDocument.MaximumLength*3)throw new InvalidDataException("规则文件过大。");ImportDocument(File.ReadAllText(dialog.FileName,new UTF8Encoding(false,true)));}catch(Exception ex){if(!(ex is InvalidDataException||ex is IOException||ex is UnauthorizedAccessException||ex is DecoderFallbackException))throw;UiLanguage.MessageBox(this,ex.Message,"无法导入规则",MessageBoxButtons.OK,MessageBoxIcon.Information);}}}
        void ExportFile(){if(!TrySave())return;using(var dialog=new SaveFileDialog{Title=UiLanguage.IsEnglish?"Export equipment rules":"导出当前装备规则",Filter=UiLanguage.IsEnglish?"Rules JSON (*.json)|*.json":"规则 JSON (*.json)|*.json",FileName="bf2oe-unlock-rules.json"}){if(UiLanguage.ShowDialog(dialog,this)!=DialogResult.OK)return;try{string value=document.Write();File.WriteAllText(dialog.FileName,value.Length==0?"{\"schema\":1,\"rules\":[]}":value,new UTF8Encoding(false));}catch(Exception ex){if(!(ex is IOException||ex is UnauthorizedAccessException))throw;UiLanguage.MessageBox(this,ex.Message,"无法导出规则",MessageBoxButtons.OK,MessageBoxIcon.Information);}}}
        public void CopyTo(Settings settings){SaveCurrent();settings.CustomKitUnlockRules=document.Write();}
    }
}
