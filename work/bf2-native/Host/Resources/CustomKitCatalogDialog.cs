using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Text;
using System.Windows.Forms;

namespace BF2Patcher {
    // The last observed catalog is a picker, never a permission source. Keep
    // source tuples intact so a team/kit pair must exist on the same row.
    internal sealed class CustomKitCatalogDialog : Form {
        sealed class Source {
            internal int Team, Kit, Slot, Level, Category;
            internal string Hud;
        }
        sealed class Item {
            internal string Code, Alias="";
            internal int Category;
            internal bool Selected;
            internal readonly List<Source> Sources=new List<Source>();
        }
        readonly Dictionary<string,Item> items=new Dictionary<string,Item>(StringComparer.OrdinalIgnoreCase);
        readonly CustomKitUnlockDocument original;
        readonly int teamMask,classMask;
        internal CustomKitUnlockDocument Result;
        internal string[] Codes;
        readonly DataGridView table=new DataGridView {
            Name="catalogRows",Dock=DockStyle.Fill,RowHeadersVisible=false,AllowUserToAddRows=false,
            AllowUserToDeleteRows=false,AllowUserToResizeRows=false,MultiSelect=false,
            SelectionMode=DataGridViewSelectionMode.CellSelect,EditMode=DataGridViewEditMode.EditOnKeystrokeOrF2,
            AutoSizeColumnsMode=DataGridViewAutoSizeColumnsMode.Fill
        };
        readonly TextBox search=new TextBox{Name="catalogSearch",Width=210,Tag=UiLanguage.LiteralText};
        readonly ComboBox team=Choice(105),kit=Choice(140),slot=Choice(115),category=Choice(145);
        readonly Label count=new Label{AutoSize=true,Margin=new Padding(10,8,0,0)};
        readonly Label status=new Label{Dock=DockStyle.Fill,AutoEllipsis=true,UseMnemonic=false};
        readonly Button apply=new Button{Name="applyCatalogScope",AutoSize=true,Height=32};
        readonly string[] groups=UiLanguage.IsEnglish?
            new[]{"Auto","Rifle","SMG","Sniper","Machine gun","Shotgun","Pistol","Launcher","Other"}:
            new[]{"自动","步枪","冲锋枪","狙击枪","机枪","霰弹枪","手枪","发射器","其他"};
        bool updating;
        static string T(string zh,string en){return UiLanguage.IsEnglish?en:zh;}
        static ComboBox Choice(int width){return new ComboBox{DropDownStyle=ComboBoxStyle.DropDownList,Width=width};}
        static FlowLayoutPanel Row(params Control[] controls){
            var row=new FlowLayoutPanel{Dock=DockStyle.Fill,WrapContents=false,AutoScroll=true};
            row.Controls.AddRange(controls);return row;
        }
        static Button Command(string text,Action action){
            var button=new Button{Text=text,AutoSize=true,MinimumSize=new Size(76,30)};
            button.Click+=(s,e)=>action();return button;
        }

        internal CustomKitCatalogDialog(CustomKitUnlockDocument document,string executable,int teams,int classes,string scope){
            original=document;teamMask=teams;classMask=classes;
            Text=T("装备目录 · 选择与分类","Equipment catalog · Selection and categories");
            Font=new Font("Microsoft YaHei UI",9);ClientSize=new Size(1080,700);MinimumSize=new Size(980,600);
            StartPosition=FormStartPosition.CenterParent;ShowInTaskbar=false;AutoScaleMode=AutoScaleMode.Dpi;
            var root=new TableLayoutPanel{Dock=DockStyle.Fill,Padding=new Padding(12),RowCount=7,ColumnCount=1};
            foreach(int height in new[]{48,42,0,48,55,46,50})
                root.RowStyles.Add(height==0?new RowStyle(SizeType.Percent,100):new RowStyle(SizeType.Absolute,height));
            Controls.Add(root);root.Controls.Add(status,0,0);
            team.Items.AddRange(UiLanguage.IsEnglish?new[]{"All teams","Team 1","Team 2"}:new[]{"全部阵营","阵营 1","阵营 2"});
            kit.Items.AddRange(UiLanguage.IsEnglish?new[]{"All kits","Special Forces","Sniper","Assault","Support","Engineer","Medic","Anti-Tank"}:
                new[]{"全部兵种","特种兵","狙击手","突击兵","补给兵","工程兵","医疗兵","反坦克兵"});
            slot.Items.Add(T("全部栏位","All slots"));
            for(int i=1;i<=8;i++)slot.Items.Add(T("栏位 ","Slot ")+i);
            category.Items.Add(T("全部分类","All categories"));category.Items.AddRange(groups.Skip(1).ToArray());
            var filters=new[]{team,kit,slot,category};
            foreach(var box in filters)box.SelectedIndex=0;
            root.Controls.Add(Row(new Label{AutoSize=true,Margin=new Padding(0,7,5,0),Text=T("搜索","Search")},search,team,kit,slot,category,
                Command(T("重置筛选","Clear filters"),()=>{
                    updating=true;search.Clear();foreach(var box in filters)box.SelectedIndex=0;updating=false;Rebuild();
                })),0,1);
            table.Columns.Add(new DataGridViewCheckBoxColumn{Name="include",HeaderText=T("选","Use"),FillWeight=6});
            table.Columns.Add(new DataGridViewTextBoxColumn{Name="code",HeaderText=T("调用代码","Code"),ReadOnly=true,FillWeight=22});
            table.Columns.Add(new DataGridViewTextBoxColumn{Name="hud",HeaderText=T("HUD 名称键","HUD key"),ReadOnly=true,FillWeight=20});
            table.Columns.Add(new DataGridViewTextBoxColumn{Name="alias",HeaderText=T("自定义别名","Alias"),MaxInputLength=24,FillWeight=18});
            var group=new DataGridViewComboBoxColumn{Name="group",HeaderText=T("指定分类","Category"),FillWeight=14,FlatStyle=FlatStyle.Flat};
            group.Items.AddRange(groups);table.Columns.Add(group);
            table.Columns.Add(new DataGridViewTextBoxColumn{Name="auto",HeaderText=T("自动分类","Detected"),ReadOnly=true,FillWeight=11});
            table.Columns.Add(new DataGridViewTextBoxColumn{Name="slots",HeaderText=T("栏位","Slots"),ReadOnly=true,FillWeight=9});
            foreach(DataGridViewColumn column in table.Columns)column.SortMode=DataGridViewColumnSortMode.NotSortable;
            table.Columns["alias"].DefaultCellStyle.BackColor=Color.FromArgb(243,249,255);
            table.Columns["group"].DefaultCellStyle.BackColor=Color.FromArgb(243,249,255);
            root.Controls.Add(table,0,2);
            var bulk=Choice(144);bulk.Items.AddRange(groups);bulk.SelectedIndex=0;
            root.Controls.Add(Row(Command(T("勾选当前结果","Check visible"),()=>SelectRows(true)),
                Command(T("清空勾选","Uncheck all"),()=>SelectRows(false)),bulk,
                Command(T("为勾选项指定分类","Categorize checked"),()=>{
                    table.EndEdit();foreach(var item in items.Values.Where(i=>i.Selected))item.Category=bulk.SelectedIndex;Rebuild();
                }),count),0,3);
            root.Controls.Add(new Label{Dock=DockStyle.Fill,Text=T(
                "双击浅蓝色单元格可修改别名或分类，清空别名并设为“自动”可恢复原样。最多自定义 128 项。勾选在切换筛选后保留。\n来源筛选只帮助查找。应用条件会覆盖勾选项的阵营和兵种，保留说明和离线条件。",
                "Edit the blue cells to set aliases or categories for up to 128 items. Clear the alias and choose Auto to reset. Checked items stay checked across filters.\nSource filters only narrow the list. Applying a scope replaces teams and kits for all checked codes and keeps descriptions and offline filters.")},0,4);
            var note=new Label{Dock=DockStyle.Fill,UseMnemonic=false,Text=T("当前条件  ","Current scope  ")+scope};
            if(teams==0||classes==0){note.ForeColor=Color.Firebrick;note.Text=T("当前条件会禁用勾选装备的全部组合。","This scope blocks all combinations for checked equipment.");}
            root.Controls.Add(note,0,5);
            var cancel=new Button{Text=T("取消","Cancel"),DialogResult=DialogResult.Cancel,AutoSize=true,Height=32};
            apply.Text=T("保存并应用条件到勾选项","Save and apply scope to checked");apply.Click+=(s,e)=>Finish(true);
            var footer=Row(cancel,apply,Command(T("仅保存分类和别名","Save categories and aliases only"),()=>Finish(false)));
            footer.FlowDirection=FlowDirection.RightToLeft;root.Controls.Add(footer,0,6);CancelButton=cancel;
            table.CurrentCellDirtyStateChanged+=(s,e)=>{
                if(!updating&&table.IsCurrentCellDirty&&!(table.CurrentCell is DataGridViewTextBoxCell))
                    table.CommitEdit(DataGridViewDataErrorContexts.Commit);
            };
            table.CellValueChanged+=(s,e)=>{
                if(updating||e.RowIndex<0)return;
                var row=table.Rows[e.RowIndex];var item=(Item)row.Tag;
                if(e.ColumnIndex==0){item.Selected=(bool)row.Cells[0].Value;UpdateCount();}
                if(e.ColumnIndex==3)item.Alias=Convert.ToString(row.Cells[3].Value).Trim();
                if(e.ColumnIndex==4)item.Category=Array.IndexOf(groups,row.Cells[4].Value);
            };
            search.TextChanged+=(s,e)=>Rebuild();
            foreach(var box in filters)box.SelectedIndexChanged+=(s,e)=>Rebuild();
            LoadItems(executable);
            Rebuild();
        }

        Item FindItem(string code){
            Item item;
            if(!items.TryGetValue(code,out item)){item=new Item{Code=code};items.Add(code,item);}
            return item;
        }
        void LoadItems(string executable){
            string file=String.IsNullOrEmpty(executable)?"":Path.Combine(Path.GetDirectoryName(executable),"BF2OE","logs","loadout-catalog.tsv");
            const string header="code\tteam\tkit\tslot\tlevel\tcategory\thud";
            if(!File.Exists(file))status.Text=T(
                "尚无游戏目录。启用并应用配装，进入地图后重新打开此窗口。当前只列出已有规则和自定义项。",
                "No catalog yet. Enable and apply loadouts, enter a map, then reopen this window. Showing saved rules and custom entries only.");
            else try{
                using(var stream=new FileStream(file,FileMode.Open,FileAccess.Read,FileShare.Read|FileShare.Delete))
                using(var reader=new StreamReader(stream,new UTF8Encoding(false,true))){
                    if(reader.ReadLine()!=header)throw new InvalidDataException();
                    string line;
                    while((line=reader.ReadLine())!=null){
                        if(line.Length==0)continue;
                        var f=line.Split('\t');var src=new Source();
                        if(f.Length!=7||!CustomKitCatalogOverride.ValidCode(f[0])||
                            !Int32.TryParse(f[1],out src.Team)||src.Team<1||src.Team>2||
                            !Int32.TryParse(f[2],out src.Kit)||src.Kit<0||src.Kit>6||
                            !Int32.TryParse(f[3],out src.Slot)||src.Slot<1||src.Slot>8||
                            !Int32.TryParse(f[4],out src.Level)||src.Level<0||src.Level>64||
                            !Int32.TryParse(f[5],out src.Category)||src.Category<1||src.Category>8)
                            throw new InvalidDataException();
                        src.Hud=f[6];FindItem(f[0]).Sources.Add(src);
                    }
                }
                status.Text=T("上次加载的装备目录  ","Last loaded equipment catalog  ")+File.GetLastWriteTime(file).ToString("g")+
                    T("   ·   仅供选取，不代表当前地图可用。悬停查看来源。","   ·   Availability depends on the current map. Hover to view sources.")+Environment.NewLine+file;
            }catch(Exception ex){
                if(!(ex is IOException||ex is InvalidDataException||ex is UnauthorizedAccessException||ex is DecoderFallbackException))throw;
                items.Clear();status.ForeColor=Color.Firebrick;
                status.Text=T("装备目录无法读取或格式有误。可继续编辑已有条件，重新进入地图后再试。","Unreadable or invalid catalog. Saved items can still be edited. Enter a map and try again.")+Environment.NewLine+file;
            }
            foreach(var rule in original.Rules)FindItem(rule.Equipment);
            foreach(var entry in original.Catalog){
                var item=FindItem(entry.Code);item.Alias=entry.Alias;item.Category=entry.Category;
            }
        }
        void UpdateCount(){
            int n=items.Values.Count(i=>i.Selected);
            count.Text=T("显示 ","Visible ")+table.Rows.Count+" / "+items.Count+T("   勾选 ","   Checked ")+n;
            apply.Enabled=n>0;
        }
        void SelectRows(bool select){
            table.EndEdit();updating=true;
            if(!select)foreach(var item in items.Values)item.Selected=false;
            foreach(DataGridViewRow row in table.Rows){((Item)row.Tag).Selected=select;row.Cells[0].Value=select;}
            updating=false;UpdateCount();
        }
        void Rebuild(){
            if(updating)return;
            table.EndEdit();updating=true;
            try{
                table.Rows.Clear();
                string term=search.Text.Trim();
                Func<string,bool> match=s=>s.IndexOf(term,StringComparison.OrdinalIgnoreCase)>=0;
                foreach(var item in items.Values.OrderBy(i=>i.Code,StringComparer.OrdinalIgnoreCase)){
                    bool savedOnly=item.Sources.Count==0;
                    if(!match(item.Code)&&!match(item.Alias)&&!item.Sources.Any(r=>match(r.Hud)))continue;
                    if(savedOnly){
                        if(team.SelectedIndex>0||kit.SelectedIndex>0||slot.SelectedIndex>0||
                           (category.SelectedIndex>0&&item.Category!=category.SelectedIndex))continue;
                    }else if(!item.Sources.Any(r=>(team.SelectedIndex==0||team.SelectedIndex==r.Team)&&
                       (kit.SelectedIndex==0||kit.SelectedIndex==r.Kit+1)&&(slot.SelectedIndex==0||slot.SelectedIndex==r.Slot)&&
                       (category.SelectedIndex==0||category.SelectedIndex==(item.Category>0?item.Category:r.Category))))continue;
                    var sources=item.Sources;
                    string hud=String.Join(", ",sources.Select(r=>r.Hud).Where(v=>v!="").Distinct());
                    string slots=String.Join(", ",sources.Select(r=>r.Slot).Distinct().OrderBy(n=>n));
                    string group=savedOnly?"—":groups[sources[0].Category];
                    int at=table.Rows.Add(item.Selected,item.Code,hud,item.Alias,groups[item.Category],group,slots);
                    var row=table.Rows[at];row.Tag=item;
                    string hint=savedOnly?T("只在已有规则或自定义项中出现","Saved only"):
                        String.Join(Environment.NewLine,sources.Select(r=>team.Items[r.Team]+" · "+kit.Items[r.Kit+1]+" · "+slot.Items[r.Slot]+T(" · 等级 "," · Level ")+r.Level).Distinct());
                    foreach(DataGridViewCell cell in row.Cells)cell.ToolTipText=hint;
                }
            }finally{updating=false;}
            UpdateCount();
        }
        void Finish(bool withScope){
            if(!table.EndEdit())return;
            try{
                var next=original.Clone();next.Catalog.Clear();
                foreach(var item in items.Values.Where(i=>i.Category!=0||i.Alias.Length!=0).OrderBy(i=>i.Code,StringComparer.OrdinalIgnoreCase))
                    next.Catalog.Add(new CustomKitCatalogOverride{Code=item.Code,Alias=item.Alias,Category=item.Category});
                var codes=withScope?items.Values.Where(i=>i.Selected).Select(i=>i.Code).ToArray():new string[0];
                if(withScope)CustomKitUnlockDialog.SetScope(next,codes,teamMask,classMask);
                next.Write();Codes=codes;Result=next;DialogResult=DialogResult.OK;Close();
            }catch(InvalidDataException ex){
                UiLanguage.MessageBox(this,ex.Message,T("装备设置未保存","Equipment settings not saved"),MessageBoxButtons.OK,MessageBoxIcon.Information);
            }
        }
    }
}
