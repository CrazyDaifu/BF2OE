using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Windows.Forms;

namespace BF2Patcher {
    internal sealed class SmokeNamesDialog:Form {
        readonly CheckBox enabled=new CheckBox{Name="smokeEnabled",Text="启用修改器管理的烟雾遮蔽",AutoSize=true};
        readonly DataGridView list=new DataGridView{Name="smokeNamesList",Dock=DockStyle.Fill,AllowUserToAddRows=false,AllowUserToDeleteRows=false,AllowUserToResizeRows=false,ReadOnly=true,RowHeadersVisible=false,MultiSelect=false,SelectionMode=DataGridViewSelectionMode.FullRowSelect,AutoSizeColumnsMode=DataGridViewAutoSizeColumnsMode.Fill};
        readonly TextBox name=new TextBox{Name="smokeNameInput",Dock=DockStyle.Fill,MaxLength=SmokeNamesDocument.MaximumNameLength};
        readonly List<string> custom;
        static NumericUpDown DecimalField(string name,decimal min,decimal max){
            return new ClickToEditNumericUpDown{Name=name,Minimum=min,Maximum=max,DecimalPlaces=3,Increment=0.1m,Width=84};
        }
        readonly NumericUpDown startDelay=DecimalField("smokeStartDelay",0,120);
        readonly NumericUpDown endLead=DecimalField("smokeEndLead",0,120);
        readonly NumericUpDown minLifetime=DecimalField("smokeMinLifetime",0.001m,30);
        readonly NumericUpDown minAxis=DecimalField("smokeMinAxis",0.001m,200);
        internal int ResultStartDelay {get{return (int)(startDelay.Value*1000);}}
        internal int ResultEndLead {get{return (int)(endLead.Value*1000);}}
        internal int ResultMinLifetime {get{return (int)(minLifetime.Value*1000);}}
        internal int ResultMinAxis {get{return (int)(minAxis.Value*1000);}}
        static Control FieldRow(string title,string left,Control a,string right,Control b){
            var row=new FlowLayoutPanel{AutoSize=true,WrapContents=false,Margin=Padding.Empty};
            foreach(var item in new object[]{title,left,a,right,b})row.Controls.Add(item as Control??new Label{Text=(string)item,AutoSize=true,Anchor=AnchorStyles.Left});
            return row;
        }
        readonly NumericUpDown meshRadius=new ClickToEditNumericUpDown{Name="smokeMeshRadius",Minimum=1,Maximum=10000,Value=200,Width=80};
        internal int ResultRadius {get{return (int)meshRadius.Value;}}
        internal bool ResultEnabled{get;private set;}
        internal string ResultMod{get;private set;}
        internal string ResultNames{get;private set;}
        internal SmokeNamesDialog(string gameExe,string selectedMod,string names,bool isEnabled,string appliedEnabledMod=null,int radiusMeters=200,int startDelayMs=1000,int endLeadMs=1000,int minLifetimeMs=4000,int minAxisMm=3000){
            custom=SmokeNamesDocument.Read(names);Text="烟雾遮蔽设置";Font=new Font("Microsoft YaHei UI",9);ClientSize=new Size(760,560);MinimumSize=new Size(650,460);StartPosition=FormStartPosition.CenterParent;AutoScaleMode=AutoScaleMode.Dpi;
            var shell=new TableLayoutPanel{Dock=DockStyle.Fill,ColumnCount=1,RowCount=5,Padding=new Padding(14)};
            shell.RowStyles.Add(new RowStyle(SizeType.AutoSize));shell.RowStyles.Add(new RowStyle(SizeType.Percent,100));shell.RowStyles.Add(new RowStyle(SizeType.Absolute,42));shell.RowStyles.Add(new RowStyle(SizeType.AutoSize));shell.RowStyles.Add(new RowStyle(SizeType.Absolute,50));Controls.Add(shell);
            enabled.Checked=isEnabled;meshRadius.Value=radiusMeters;
            var rangeRow=new FlowLayoutPanel{AutoSize=true,Dock=DockStyle.Fill};
            rangeRow.Controls.Add(enabled);rangeRow.Controls.Add(new Label{AutoSize=true,Text="附加网格距离（米）",Anchor=AnchorStyles.Left});rangeRow.Controls.Add(meshRadius);var settingsRows=new FlowLayoutPanel{AutoSize=true,Dock=DockStyle.Fill,FlowDirection=FlowDirection.TopDown,WrapContents=false};
            startDelay.Value=startDelayMs/1000m;endLead.Value=endLeadMs/1000m;minLifetime.Value=minLifetimeMs/1000m;minAxis.Value=minAxisMm/1000m;
            settingsRows.Controls.Add(rangeRow);
            settingsRows.Controls.Add(FieldRow("生效时间","投放后延迟（秒）",startDelay,"消散前提前关闭（秒）",endLead));
            settingsRows.Controls.Add(FieldRow("生成过滤","预计寿命大于（秒）",minLifetime,"各轴至少（米）",minAxis));
            shell.Controls.Add(settingsRows,0,0);
            // Keep the saved target only as the host's legacy readback anchor.
            ResultMod=SmokeResourceService.NormalizeEnabledTarget(true,selectedMod);
            if(!String.IsNullOrWhiteSpace(gameExe)){
                string root=Path.Combine(Path.GetDirectoryName(Path.GetFullPath(gameExe)),"mods");
                if(Directory.Exists(root)&&!File.Exists(Path.Combine(root,ResultMod,"ServerArchives.con"))){
                    try{ResultMod=Directory.EnumerateDirectories(root).Select(Path.GetFileName)
                        .Where(m=>SmokeResourceService.ValidRuntimeModName(m)&&File.Exists(Path.Combine(root,m,"ServerArchives.con"))&&File.Exists(Path.Combine(root,m,"ClientArchives.con")))
                        .OrderBy(m=>m,StringComparer.OrdinalIgnoreCase).FirstOrDefault()??ResultMod;}
                    catch(IOException){}catch(UnauthorizedAccessException){}
                }
            }
            list.Columns.Add(new DataGridViewTextBoxColumn{Name="template",HeaderText="烟雾效果模板名",FillWeight=75});list.Columns.Add(new DataGridViewTextBoxColumn{Name="origin",HeaderText="来源",FillWeight=25});shell.Controls.Add(list,0,1);
            var input=new TableLayoutPanel{Dock=DockStyle.Fill,ColumnCount=3};input.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));input.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute,90));input.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute,90));input.Controls.Add(name,0,0);var add=new Button{Name="smokeAdd",Text="添加",Dock=DockStyle.Fill};var remove=new Button{Name="smokeRemove",Text="删除选中",Dock=DockStyle.Fill};input.Controls.Add(add,1,0);input.Controls.Add(remove,2,0);shell.Controls.Add(input,0,2);
            var hint=new Label{Name="smokeScopeHint",AutoSize=true,MaximumSize=new Size(700,0)};shell.Controls.Add(hint,0,3);
            hint.Text="名称对所有已安装模组生效，忽略大小写；同名烟效使用各模组自己的定义。默认要求预计寿命大于 4 秒且不超过 30 秒，各轴至少 3 米。公共网格按地图自动匹配。";
            var footer=new FlowLayoutPanel{Dock=DockStyle.Fill,FlowDirection=FlowDirection.RightToLeft,WrapContents=false,Padding=new Padding(0,8,0,0)};var cancel=new Button{Text="取消",AutoSize=true,MinimumSize=new Size(90,30),DialogResult=DialogResult.Cancel};var save=new Button{Name="smokeSave",Text="保存草稿",AutoSize=true,MinimumSize=new Size(110,30)};footer.Controls.Add(cancel);footer.Controls.Add(save);shell.Controls.Add(footer,0,4);AcceptButton=save;CancelButton=cancel;
            add.Click+=(s,e)=>{string text=name.Text.Trim();if(!SmokeNamesDocument.IsValidName(text)){UiLanguage.MessageBox(this,"请输入有效的模板名（字母、数字、下划线、点或连字符）。","无法添加");return;}if(SmokeNamesDocument.IsBuiltin(text)||custom.Any(x=>String.Equals(x,text,StringComparison.OrdinalIgnoreCase))){UiLanguage.MessageBox(this,"该名称已经存在。","无法添加");return;}if(custom.Count>=SmokeNamesDocument.MaximumNames){UiLanguage.MessageBox(this,"名称数量已达上限。","无法添加");return;}custom.Add(text);name.Clear();Rebuild();};
            remove.Click+=(s,e)=>{if(list.CurrentRow==null)return;var value=list.CurrentRow.Tag as string;if(value==null)return;custom.RemoveAll(x=>String.Equals(x,value,StringComparison.OrdinalIgnoreCase));Rebuild();};
            save.Click+=(s,e)=>{try{ResultNames=SmokeNamesDocument.Write(custom);}catch(ArgumentException ex){UiLanguage.MessageBox(this,ex.Message,"无法保存");return;}ResultEnabled=enabled.Checked;DialogResult=DialogResult.OK;Close();};Rebuild();
        }
        void Rebuild(){list.Rows.Clear();foreach(string item in SmokeNamesDocument.BuiltinNames){int i=list.Rows.Add(item,SmokeNamesDocument.HandSmoke.Contains(item)?"默认 · 手持烟":"默认 · 载具烟");list.Rows[i].DefaultCellStyle.ForeColor=SystemColors.GrayText;list.Rows[i].Tag=null;}foreach(string item in custom){int i=list.Rows.Add(item,"自定义");list.Rows[i].Tag=item;}}
    }
}
