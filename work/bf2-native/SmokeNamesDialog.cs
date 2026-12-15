using System;
using System.Collections.Generic;
using System.Drawing;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Windows.Forms;

namespace BF2Patcher {
    internal sealed class SmokeNamesDialog:Form {
        readonly CheckBox enabled=new CheckBox{Name="smokeEnabled",Text="启用修改器管理的烟雾遮蔽",AutoSize=true};
        readonly DataGridView list=new DataGridView{Name="smokeNamesList",Dock=DockStyle.Fill,AllowUserToAddRows=false,AllowUserToDeleteRows=false,AllowUserToResizeRows=false,ReadOnly=false,RowHeadersVisible=false,MultiSelect=false,SelectionMode=DataGridViewSelectionMode.CellSelect,AutoSizeColumnsMode=DataGridViewAutoSizeColumnsMode.Fill};
        readonly TextBox name=new TextBox{Name="smokeNameInput",Dock=DockStyle.Fill,MaxLength=SmokeNamesDocument.MaximumNameLength};
        readonly List<string> custom;
        static NumericUpDown DecimalField(string name,decimal min,decimal max){
            return new ClickToEditNumericUpDown{Name=name,Minimum=min,Maximum=max,DecimalPlaces=3,Increment=0.1m,Width=84};
        }
        readonly NumericUpDown maxTime=DecimalField("smokeMaxTime",0.001m,600);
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
            var doc=SmokeNamesDocument.Parse(names);custom=doc.Custom;maxTime.Value=doc.MaxMs/1000m;Text="烟雾遮蔽设置";Font=new Font("Microsoft YaHei UI",9);ClientSize=new Size(880,600);MinimumSize=new Size(780,520);StartPosition=FormStartPosition.CenterParent;AutoScaleMode=AutoScaleMode.Dpi;
            var shell=new TableLayoutPanel{Dock=DockStyle.Fill,ColumnCount=1,RowCount=5,Padding=new Padding(14)};
            shell.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));
            shell.RowStyles.Add(new RowStyle(SizeType.AutoSize));shell.RowStyles.Add(new RowStyle(SizeType.Percent,100));shell.RowStyles.Add(new RowStyle(SizeType.Absolute,42));shell.RowStyles.Add(new RowStyle(SizeType.AutoSize));shell.RowStyles.Add(new RowStyle(SizeType.Absolute,50));Controls.Add(shell);
            enabled.Checked=isEnabled;meshRadius.Value=radiusMeters;
            var rangeRow=new FlowLayoutPanel{AutoSize=true,Dock=DockStyle.Fill};
            rangeRow.Controls.Add(enabled);rangeRow.Controls.Add(new Label{AutoSize=true,Text="附加网格距离（米）",Anchor=AnchorStyles.Left});rangeRow.Controls.Add(meshRadius);
            rangeRow.Controls.Add(new Label{Text=L("最大遮蔽时长（秒）","Max duration (s)"),AutoSize=true,Anchor=AnchorStyles.Left});rangeRow.Controls.Add(maxTime);
            var settingsRows=new FlowLayoutPanel{AutoSize=true,Dock=DockStyle.Fill,FlowDirection=FlowDirection.TopDown,WrapContents=false};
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
            list.EditMode=DataGridViewEditMode.EditOnEnter;
            AddColumn("template",L("模板名称","Template"),29,true);
            AddColumn("origin",L("来源","Source"),17,true);
            AddColumn("x",L("宽 X (m)","Width X (m)"),10,false);
            AddColumn("y",L("高 Y (m)","Height Y (m)"),10,false);
            AddColumn("z",L("长 Z (m)","Length Z (m)"),10,false);
            AddColumn("lifetime",L("寿命 (s)","Lifetime (s)"),11,false);
            AddColumn("offset",L("垂直偏移 (m)","Y offset (m)"),13,false);
            shell.Controls.Add(list,0,1);
            var input=new TableLayoutPanel{Dock=DockStyle.Fill,ColumnCount=4};
            input.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));
            foreach(int width in new[]{86,110,140})input.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute,width));
            var add=new Button{Name="smokeAdd",Text=L("添加","Add"),Dock=DockStyle.Fill};
            var remove=new Button{Name="smokeRemove",Text=L("删除选中","Remove"),Dock=DockStyle.Fill};
            var reset=new Button{Name="smokeReset",Text=L("本行恢复自动","Reset row"),Dock=DockStyle.Fill};
            input.Controls.Add(name,0,0);input.Controls.Add(add,1,0);input.Controls.Add(remove,2,0);input.Controls.Add(reset,3,0);
            shell.Controls.Add(input,0,2);
            var hint=new Label{Name="smokeScopeHint",AutoSize=true,MaximumSize=new Size(710,0)};
            hint.Text=L("所有已安装模组共用名称和手动参数。可输入效果、投射物（GenericProjectile）或武器（GenericFireArm）模板名，应用或重试时解析别名。\r\n单击数字列可编辑，留空自动。尺寸须填写三轴，正偏移向上，0 表示不偏移。最大持续时间只限制遮蔽时长。",
                "Names and overrides apply to all mods. Enter an effect, GenericProjectile or GenericFireArm template. Aliases resolve on Apply or Retry.\r\nClick a value to edit. Leave blank for automatic settings. Set all three dimensions together. Positive Y moves up, 0 disables the offset. The cap limits occlusion time only.");
            shell.Controls.Add(hint,0,3);
            var footer=new FlowLayoutPanel{Dock=DockStyle.Fill,FlowDirection=FlowDirection.RightToLeft,WrapContents=false,Padding=new Padding(0,8,0,0)};
            var cancel=new Button{Text="取消",AutoSize=true,MinimumSize=new Size(90,30),DialogResult=DialogResult.Cancel};
            var save=new Button{Name="smokeSave",Text="保存草稿",AutoSize=true,MinimumSize=new Size(110,30)};
            var status=new Button{Name="smokeRuntimeStatus",Text=L("运行状态","Runtime status"),AutoSize=true,MinimumSize=new Size(110,30)};
            footer.Controls.Add(cancel);footer.Controls.Add(save);footer.Controls.Add(status);
            shell.Controls.Add(footer,0,4);CancelButton=cancel;
            foreach(string item in SmokeNamesDocument.BuiltinNames.Concat(custom))AddRow(item,doc.For(item));
            list.CurrentCellChanged+=(s,e)=>remove.Enabled=list.CurrentRow!=null&&list.CurrentRow.Tag!=null;
            remove.Enabled=false;
            add.Click+=(s,e)=>{
                string text=name.Text.Trim();
                if(!SmokeNamesDocument.IsValidName(text)){UiLanguage.MessageBox(this,"请输入有效的模板名（字母、数字、下划线、点或连字符）。","无法添加");return;}
                if(SmokeNamesDocument.IsBuiltin(text)||custom.Any(x=>String.Equals(x,text,StringComparison.OrdinalIgnoreCase))){UiLanguage.MessageBox(this,"该名称已经存在。","无法添加");return;}
                if(custom.Count>=SmokeNamesDocument.MaximumNames){UiLanguage.MessageBox(this,"名称数量已达上限。","无法添加");return;}
                custom.Add(text);name.Clear();
                int i=AddRow(text,new SmokeNamesDocument.Entry{OffsetMm=SmokeNamesDocument.AutoOffset});
                list.CurrentCell=list.Rows[i].Cells[0];
            };
            name.KeyDown+=(s,e)=>{if(e.KeyCode==Keys.Enter){e.SuppressKeyPress=true;add.PerformClick();}};
            remove.Click+=(s,e)=>{
                var row=list.CurrentRow;
                if(row==null||row.Tag==null)return;
                custom.Remove((string)row.Tag);list.Rows.Remove(row);
            };
            reset.Click+=(s,e)=>{
                var row=list.CurrentRow;
                if(row==null)return;
                list.CancelEdit();
                for(int i=2;i<list.ColumnCount;i++)row.Cells[i].Value=null;
            };
            status.Click+=(s,e)=>ShowStatus(gameExe);
            save.Click+=(s,e)=>{
                try{
                    if(!list.EndEdit())return;
                    ResultNames=ReadGrid();
                }catch(ArgumentException ex){UiLanguage.MessageBox(this,ex.Message,"无法保存");return;}
                ResultEnabled=enabled.Checked;DialogResult=DialogResult.OK;Close();
            };
        }
        static string L(string zh,string en){return UiLanguage.IsEnglish?en:zh;}
        void AddColumn(string key,string title,int weight,bool locked){
            var col=new DataGridViewTextBoxColumn{Name=key,HeaderText=title,FillWeight=weight,ReadOnly=locked,SortMode=DataGridViewColumnSortMode.NotSortable};
            if(!locked){
                col.DefaultCellStyle.NullValue=L("自动","Auto");
                col.DefaultCellStyle.Alignment=DataGridViewContentAlignment.MiddleRight;
                col.MaxInputLength=12;
            }
            list.Columns.Add(col);
        }
        static string ShowValue(int n,int auto=0){return n==auto?null:(n/1000m).ToString("0.###");}
        int AddRow(string item,SmokeNamesDocument.Entry e){
            bool builtin=SmokeNamesDocument.IsBuiltin(item);
            string source=builtin?(SmokeNamesDocument.HandSmoke.Contains(item)?L("默认 · 手持烟","Handheld"):L("默认 · 载具烟","Vehicle")):L("自定义","Custom");
            int i=list.Rows.Add(item,source,ShowValue(e.Xmm),ShowValue(e.Ymm),ShowValue(e.Zmm),ShowValue(e.LifeMs),ShowValue(e.OffsetMm,SmokeNamesDocument.AutoOffset));
            list.Rows[i].Tag=builtin?null:item;
            return i;
        }
        int Number(DataGridViewRow row,int index,int min,int max,int auto=0) {
            DataGridViewCell cell=row.Cells[index];
            string input=Convert.ToString(cell.Value).Trim();
            if(input==""||input==L("自动","Auto"))return auto;
            decimal value;
            var format=NumberStyles.AllowDecimalPoint|NumberStyles.AllowLeadingSign;
            if((Decimal.TryParse(input,format,CultureInfo.CurrentCulture,out value)||Decimal.TryParse(input,format,CultureInfo.InvariantCulture,out value)) &&
               value>=min/1000m && value<=max/1000m && Decimal.Truncate(value*1000m)==value*1000m)return (int)(value*1000m);
            list.CurrentCell=cell;
            throw new ArgumentException(String.Format(L("{0} 的{1}应为 {2} 至 {3}，最多三位小数。","{0} · {1} must be between {2} and {3}, with up to three decimal places."),row.Cells[0].Value,cell.OwningColumn.HeaderText,min/1000m,max/1000m));
        }
        string ReadGrid(){
            var doc=new SmokeNamesDocument.Document{MaxMs=(int)(maxTime.Value*1000m)};
            doc.Custom.AddRange(custom);
            foreach(DataGridViewRow row in list.Rows){
                var entry=new SmokeNamesDocument.Entry{
                    Xmm=Number(row,2,1,200000),Ymm=Number(row,3,1,200000),Zmm=Number(row,4,1,200000),
                    LifeMs=Number(row,5,1,SmokeNamesDocument.MaximumMs),OffsetMm=Number(row,6,-100000,100000,SmokeNamesDocument.AutoOffset)};
                if(!entry.Valid){
                    list.CurrentCell=row.Cells[entry.Xmm==0?2:entry.Ymm==0?3:4];
                    throw new ArgumentException(L("请同时填写三轴尺寸，或全部留空。","Enter all three dimensions or leave all three blank."));
                }
                if(!entry.Automatic)doc.Overrides.Add((string)row.Cells[0].Value,entry);
            }
            try{return SmokeNamesDocument.Save(doc);}
            catch(ArgumentException){throw new ArgumentException(L("模板名称和参数过长，请减少项目。","The template list and overrides are too long. Remove some entries."));}
        }
        internal static string LatestMap(string path){
            const string marker="--- simulation world started ---";
            using(var stream=new FileStream(path,FileMode.Open,FileAccess.Read,FileShare.ReadWrite|FileShare.Delete)){
                if(stream.Length>1048576)stream.Seek(-1048576,SeekOrigin.End);
                using(var reader=new StreamReader(stream)){
                    string log=reader.ReadToEnd();
                    int index=log.LastIndexOf(marker,StringComparison.Ordinal);
                    return index<0?"":log.Substring(index).Trim().Replace("\r\n","\n").Replace("\n",Environment.NewLine);
                }
            }
        }
        static string Metric(string values){
            if(String.IsNullOrEmpty(values))return "—";
            var parts=values.Split('x');
            for(int i=0;i<parts.Length;i++){
                int n;
                if(!Int32.TryParse(parts[i],NumberStyles.None,CultureInfo.InvariantCulture,out n))return "—";
                parts[i]=(n/1000m).ToString("0.###",CultureInfo.CurrentCulture);
            }
            return String.Join(" × ",parts);
        }
        internal static DataGridView StatusTable(string log){
            var grid=new DataGridView{Name="smokeStatusTable",Dock=DockStyle.Fill,
                ReadOnly=true,AllowUserToAddRows=false,AllowUserToDeleteRows=false,
                AllowUserToResizeRows=false,RowHeadersVisible=false,MultiSelect=false,
                BackgroundColor=SystemColors.Window,SelectionMode=DataGridViewSelectionMode.FullRowSelect,
                AutoSizeColumnsMode=DataGridViewAutoSizeColumnsMode.Fill};
            var titles=new[]{L("模板名称","Template"),L("烟雾尺寸 (m)","Smoke size (m)"),
                L("寿命 (s)","Lifetime (s)"),L("匹配网格 (m)","Grid size (m)"),L("预计有效 (s)","Expected (s)")};
            int[] widths={210,165,95,155,120};
            for(int i=0;i<titles.Length;i++){
                grid.Columns.Add(new DataGridViewTextBoxColumn{HeaderText=titles[i],
                    MinimumWidth=widths[i],FillWeight=widths[i],SortMode=DataGridViewColumnSortMode.NotSortable});
            }
            var pattern=new System.Text.RegularExpressions.Regex(
                @"^template ([\w.-]+): (?:bound|manual) (\d+) ms, mm (\d+x\d+x\d+), grid ([\w.-]+)(?:, grid mm (\d+x\d+x\d+), active (\d+) ms)?$");
            var rows=new Dictionary<string,int>(StringComparer.OrdinalIgnoreCase);
            foreach(string line in log.Split('\n')){
                var match=pattern.Match(line.TrimEnd('\r'));
                if(!match.Success)continue;
                var g=match.Groups;
                int row;
                if(!rows.TryGetValue(g[1].Value,out row))rows[g[1].Value]=row=grid.Rows.Add();
                grid.Rows[row].SetValues(g[1].Value,Metric(g[3].Value),Metric(g[2].Value),
                    g[5].Success?Metric(g[5].Value):g[4].Value,Metric(g[6].Value));
                grid.Rows[row].Cells[3].ToolTipText=g[4].Value;
            }
            return grid;
        }
        void ShowStatus(string gameExe){
            string log="",summary;
            try{
                if(String.IsNullOrEmpty(gameExe))throw new FileNotFoundException();
                string path=Path.Combine(Path.GetDirectoryName(Path.GetFullPath(gameExe)),"BF2OE","logs","BF2OE.Smoke.log");
                log=LatestMap(path);
                if(log.Length==0)summary=L("未找到地图记录。","No map record found.");
                else {
                    string result=log.Contains("proxy: created")?
                        L("至少创建过一个遮蔽对象，实际效果需在游戏中确认。","At least one occluder was created. Verify visibility in game."):
                        log.Contains("effect: accepted")?L("已接收烟雾，未见遮蔽对象创建成功记录。","Smoke accepted. No successful creation recorded."):
                        L("尚未记录已接收的烟雾，请查看下方日志。","No accepted smoke recorded. Check the log below.");
                    summary=L("最后记录的地图，日志更新于 ","Last recorded map. Log updated ")+File.GetLastWriteTime(path).ToString("g")+Environment.NewLine+result;
                }
            }catch(Exception ex){
                if(!(ex is IOException||ex is UnauthorizedAccessException||ex is ArgumentException||ex is NotSupportedException))throw;
                summary=L("未能读取烟雾日志。请核对游戏路径，应用设置后进入地图并投烟。","Cannot read the smoke log. Check the game path, apply settings, load a map and deploy smoke.");
            }
            using(var view=new Form{Text=L("烟雾遮蔽运行状态","Smoke occlusion status"),StartPosition=FormStartPosition.CenterParent,
                       Font=Font,ClientSize=new Size(880,450),MinimumSize=new Size(610,340),Padding=new Padding(12),AutoScaleMode=AutoScaleMode.Dpi}){
                var tabs=new TabControl{Dock=DockStyle.Fill};
                var table=StatusTable(log);
                if(table.Rows.Count>0){
                    var page=new TabPage(L("已匹配模板","Matched templates"));
                    page.Controls.Add(table);
                    page.Controls.Add(new Label{Dock=DockStyle.Bottom,Height=50,TextAlign=ContentAlignment.MiddleLeft,
                        Text=L("尺寸按 X × Y × Z 排列。预计有效时长已扣除延迟和提前关闭，并受最大时长限制。离开范围会缩短实际时长。旧日志缺失的值显示为 —。",
                        "Dimensions are X × Y × Z. Expected time accounts for delay, early shutdown and the cap. Leaving range may shorten it. Missing values in older logs show as —.")});
                    tabs.TabPages.Add(page);
                }else table.Dispose();
                var raw=new TabPage(L("原始日志","Raw log"));
                raw.Controls.Add(new TextBox{Dock=DockStyle.Fill,ReadOnly=true,Multiline=true,ScrollBars=ScrollBars.Both,
                    WordWrap=false,Tag=UiLanguage.LiteralText,Text=log});
                tabs.TabPages.Add(raw);
                view.Controls.Add(tabs);
                view.Controls.Add(new Label{Dock=DockStyle.Top,Height=62,Text=summary,Tag=UiLanguage.LiteralText});
                UiLanguage.ShowDialog(view,this);
            }
        }
    }
}
