using System;
using System.Collections.Generic;
using System.Drawing;
using System.Linq;
using System.Windows.Forms;

namespace BF2Patcher {
    public sealed partial class MainForm {
        enum WorkspaceGroup { Weapon, Movement, Kit, Hud, Ai, Resource, Prerequisites, Observe, Install }

        static readonly string[] WorkspaceGroupTitles={
            "武器动作","移动与操控","兵种与装备","HUD 与镜片","AI增强","资源与环境","前置特性","游戏实时观测","安装与恢复"
        };
        static readonly string[] WorkspaceGroupIcons={
            "⌖","↗","▦","◉","◎","▤","≡","◷","↶"
        };
        static readonly string[] WorkspaceGroupDescriptions={
            "调整瞄准、开火、换弹和装备切换。",
            "调整移动姿态和输入方式。",
            "调整配装、弹药计数和局内恢复规则。",
            "调整宽屏布局、准星和镜片效果。",
            "管理 AI 计算、Bot 行为和独立烟雾遮蔽。",
            "管理资源、游戏运行时和兼容设置。",
            "查看大内存声明、共用机制和渲染兼容说明。",
            "读取所选安装的游戏进程与组件状态。",
            "选择安装、重读磁盘或恢复内置原版。"
        };
        static readonly string[][] WorkspaceFeatureKeys={
            new[]{"aim",WeaponActionModule.Key,"ads-fov-timing","ads-speed","direct-switch","two-weapon",QuickEquipmentDialog.Key},
            new[]{"mouse-fix","ads-mouse","radial-gestures","sprint","crouch","direction","infinite-sprint-stamina","first-person-transition","slide","prone-dive","crawl","infantry-vault","infantry-swim"},
            new[]{"weapon-unlock","custom-kit","handheld-ammo-counting","real-equipment-drop","health-regen","jetpack"},
            new[]{"hud-widescreen","dynamic-crosshair","persistent-weapon-crosshair",WorkspaceLensRegionKey,WorkspaceLensMagnificationKey,WorkspaceLensPostProcessKey},
            new[]{"ai-enhancement","ai-commander","vehicle-ai-spawn","smoke"},
            new[]{"fullscreen-native-error","audio-enhancement"},
            new[]{"large-address","coop-bot-cap"},new string[0],new string[0]
        };

        const int FirstPrerequisiteRow=-3;
        const int WorkspaceLensRegionRow=-101;
        const int WorkspaceLensPostProcessRow=-105;
        const int WorkspaceQuickEquipmentRow=-104;
        const string WorkspaceQuickEquipmentName="快捷装备";
        const string WorkspaceLensRegionKey="lens-region-recognition";
        const string WorkspaceLensRegionName="镜片区域识别";
        const string WorkspaceLensMagnificationKey="lens-magnification-prototype";
        const string WorkspaceLensPostProcessKey="lens-thermal-appearance";
        const string WorkspaceLensPostProcessName="镜内效果-后处理";
        bool LensRegionPending {get{return Ready&&(!settingsDraft.LensRegionParametersEqual(inspection.Config)||LensComponentPending(false));}}
        bool LensPostProcessPending {get{return Ready&&(!settingsDraft.LensThermalParametersEqual(inspection.Config)||
            settingsDraft.LensEnemyHighlightColor!=inspection.Config.LensEnemyHighlightColor);}}
        const int WorkspaceAiFlashbangRow=-102;
        const string WorkspaceAiFlashbangName="闪光弹名称兼容";

        static string WorkspaceVisibleFeatureKey(string key){
            if(QuickEquipmentDialog.IsQuickAction(key))return QuickEquipmentDialog.Key;
            switch(key){
                case "lens.enemy-highlight-color":return WorkspaceLensPostProcessKey;
                case "bot-affinity":return "ai-enhancement";
                case "missing-texture-fallback":return "fullscreen-native-error";
                default:return WeaponActionModule.Contains(key)&&!WorkspaceFeatureKeys.Any(group=>group.Contains(key))
                    ?WeaponActionModule.Key:key;
            }
        }

        static int WorkspaceSettingsRow(string key){
            switch(key){
                case WorkspaceLensRegionKey:return WorkspaceLensRegionRow;
                case WorkspaceLensPostProcessKey:return WorkspaceLensPostProcessRow;
                case QuickEquipmentDialog.Key:return WorkspaceQuickEquipmentRow;
                default:return -1;
            }
        }

        static bool IsWorkspaceLensFeature(string key){
            return key==WorkspaceLensRegionKey||key==WorkspaceLensMagnificationKey||key==WorkspaceLensPostProcessKey;
        }

        static string WorkspaceLensFeatureAt(int index){
            if(index==WorkspaceLensRegionRow)return WorkspaceLensRegionKey;
            if(index==WorkspaceLensPostProcessRow)return WorkspaceLensPostProcessKey;
            return index==FeatureUiRows.Index(WorkspaceLensMagnificationKey)?WorkspaceLensMagnificationKey:null;
        }

        static WorkspaceGroup WorkspaceGroupForFeature(string key){
            key=WorkspaceVisibleFeatureKey(key);
            if(key==WorkspaceDebugHotkeysKey)return WorkspaceGroup.Observe;
            for(int i=0;i<WorkspaceFeatureKeys.Length;i++)
                if(Array.IndexOf(WorkspaceFeatureKeys[i],key)>=0)return (WorkspaceGroup)i;
            return WorkspaceGroup.Resource;
        }

        WorkspaceGroup workspaceGroup=WorkspaceGroup.Weapon;
        Control workspaceNavigation;
        Panel workspaceStandaloneTools;
        TableLayoutPanel workspaceFeatureDetail;
        Control workspaceFeatureSplit;
        DataGridView workspaceFeatureGrid;
        Label workspaceTaskTitle,workspaceTaskDescription,workspaceFeatureTitle,workspaceDiskChoice,workspaceDraftChoice;
        Label workspaceProductSubtitle,workspaceFeaturesHeading,workspaceToolsHeading;
        readonly Button[] workspaceTaskButtons=new Button[WorkspaceGroupTitles.Length];
        readonly int[] workspaceTaskSelection=Enumerable.Repeat(-1,WorkspaceGroupTitles.Length).ToArray();
        readonly Dictionary<WorkspaceGroup,Control> workspaceTaskTools=new Dictionary<WorkspaceGroup,Control>();
        bool syncingWorkspaceCatalog;
        sealed class WorkspaceChoiceOption {
            public string Value {get;private set;}
            public string Text {get;private set;}
            internal WorkspaceChoiceOption(string value){Value=value;Text=UiLanguage.Translate(value);}
            public override string ToString(){return Text;}
        }
#if VERIFICATION
        int workspaceCatalogFullSyncs;
#endif

        static readonly Color WorkspaceCatalogNav=Color.FromArgb(24,48,41);
        static readonly Color WorkspaceCatalogPaper=Color.FromArgb(249,248,243);
        static readonly Color WorkspaceCatalogLine=Color.FromArgb(224,229,219);
        static readonly Color WorkspaceCatalogInk=Color.FromArgb(33,57,47);
        static readonly Color WorkspaceCatalogMuted=Color.FromArgb(91,108,95);
        static readonly Color WorkspaceCatalogSelection=Color.FromArgb(226,237,221);
        static readonly Color WorkspaceCatalogDraft=Color.FromArgb(250,239,214);
        static readonly Color WorkspaceCatalogAmber=Color.FromArgb(128,84,22);
        static readonly Color WorkspaceStatusEnabled=Color.FromArgb(32,100,61);
        static readonly Color WorkspaceStatusDisabled=Color.FromArgb(72,79,75);
        static readonly Color WorkspaceStatusBlocked=Color.FromArgb(162,38,37);

        Control BuildWorkspaceCatalog(Control detailsArea,Control parameters){
            workspaceNavigation=BuildWorkspaceTaskNavigation();
            var page=new TableLayoutPanel{Name="workspaceCatalog",Dock=DockStyle.Fill,Margin=Padding.Empty,Padding=new Padding(14,8,14,10),
                BackColor=WorkspaceCatalogPaper,ColumnCount=1,RowCount=2};
            page.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));
            page.RowStyles.Add(new RowStyle(SizeType.AutoSize));
            page.RowStyles.Add(new RowStyle(SizeType.Percent,100));
            var heading=new TableLayoutPanel{Dock=DockStyle.Fill,Margin=new Padding(0,0,0,8),AutoSize=true,ColumnCount=1,RowCount=2};
            workspaceTaskTitle=new Label{AutoSize=true,Margin=new Padding(0,0,0,2),ForeColor=WorkspaceCatalogInk,UseMnemonic=false,
                Font=new Font(Font.FontFamily,19,FontStyle.Bold)};
            workspaceTaskDescription=new Label{AutoSize=true,Margin=Padding.Empty,ForeColor=WorkspaceCatalogMuted,UseMnemonic=false};
            heading.Controls.Add(workspaceTaskTitle,0,0);
            heading.Controls.Add(workspaceTaskDescription,0,1);
            page.Controls.Add(heading,0,0);

            var body=new Panel{Dock=DockStyle.Fill,Margin=Padding.Empty};
            workspaceStandaloneTools=new Panel{Name="workspaceStandaloneTools",Dock=DockStyle.Fill,Margin=Padding.Empty};
            workspaceFeatureSplit=BuildWorkspaceFeatureSplit(detailsArea,parameters);
            body.Controls.Add(workspaceStandaloneTools);
            body.Controls.Add(workspaceFeatureSplit);
            page.Controls.Add(body,0,1);
            ChooseWorkspaceTask(WorkspaceGroup.Weapon,FeatureUiRows.Index("hold-reload-idle"));
            return page;
        }

        Control BuildWorkspaceTaskNavigation(){
            var navigation=new TableLayoutPanel{Name="workspaceNavigation",Dock=DockStyle.Fill,Margin=Padding.Empty,
                BackColor=WorkspaceCatalogNav,ColumnCount=1,RowCount=1};
            navigation.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));
            navigation.RowStyles.Add(new RowStyle(SizeType.Percent,100));
            var links=new TableLayoutPanel{Dock=DockStyle.Top,AutoSize=true,AutoSizeMode=AutoSizeMode.GrowAndShrink,
                Margin=Padding.Empty,Padding=new Padding(8,8,8,10),ColumnCount=1,RowCount=0,BackColor=WorkspaceCatalogNav};
            links.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));
            links.Controls.Add(new Label{Text="BF2OE",AutoSize=true,ForeColor=Color.FromArgb(211,232,175),
                Font=new Font("Arial",23,FontStyle.Bold|FontStyle.Italic),Margin=new Padding(7,4,0,1)},0,links.RowCount++);
            workspaceProductSubtitle=new Label{Text=UiLanguage.Translate("原生修改器 · ")+ReleaseInfo.CandidateRevision,AutoSize=true,ForeColor=Color.FromArgb(193,210,196),
                Margin=new Padding(8,0,0,9)};
            links.Controls.Add(workspaceProductSubtitle,0,links.RowCount++);
            var iconFont=new Font("Segoe UI Symbol",11);
            navigation.Disposed+=(s,e)=>iconFont.Dispose();
            for(int i=0;i<workspaceTaskButtons.Length;i++){
                if(i==0||i==(int)WorkspaceGroup.Observe){
                    var section=new Label{AutoSize=true,Text=i==0?UiLanguage.Translate("功能配置"):UiLanguage.Translate("安装工具"),
                        ForeColor=Color.FromArgb(193,210,196),Margin=new Padding(8,i==0?2:11,0,3)};
                    if(i==0)workspaceFeaturesHeading=section;else workspaceToolsHeading=section;
                    links.Controls.Add(section,0,links.RowCount++);
                }
                var group=(WorkspaceGroup)i;
                var button=new Button{Name="workspaceTask"+group,TabIndex=i,Height=34,Dock=DockStyle.Top,Margin=new Padding(0,1,0,1),
                    Padding=new Padding(30,0,4,0),FlatStyle=FlatStyle.Flat,TextAlign=ContentAlignment.MiddleLeft,UseVisualStyleBackColor=false,UseMnemonic=false};
                button.FlatAppearance.BorderSize=0;
                button.Paint+=(s,e)=>{
                    int inset=button.Padding.Left/5;
                    var bounds=new Rectangle(inset,0,button.Padding.Left-2*inset,button.ClientSize.Height);
                    TextRenderer.DrawText(e.Graphics,WorkspaceGroupIcons[(int)group],iconFont,bounds,
                        button.Enabled?button.ForeColor:SystemColors.GrayText,
                        TextFormatFlags.HorizontalCenter|TextFormatFlags.VerticalCenter|TextFormatFlags.SingleLine|TextFormatFlags.NoPrefix|TextFormatFlags.NoPadding);
                };
                button.Click+=(s,e)=>{ReturnToWorkspaceEditor();ChooseWorkspaceTask(group);};
                workspaceTaskButtons[i]=button;
                links.Controls.Add(button,0,links.RowCount++);
            }
            var scroll=new Panel{Dock=DockStyle.Fill,AutoScroll=true,BackColor=WorkspaceCatalogNav,Margin=Padding.Empty};
            scroll.Controls.Add(links);
            navigation.Controls.Add(scroll,0,0);
            return navigation;
        }

        Control BuildWorkspaceFeatureSplit(Control detailsArea,Control parameters){
            var split=new TableLayoutPanel{Dock=DockStyle.Fill,Margin=Padding.Empty,ColumnCount=2,RowCount=1};
            split.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,55));
            split.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,45));
            split.RowStyles.Add(new RowStyle(SizeType.Percent,100));
            workspaceFeatureGrid=BuildWorkspaceFeatureGrid();
            split.Controls.Add(workspaceFeatureGrid,0,0);

            var detail=workspaceFeatureDetail=new TableLayoutPanel{Name="workspaceFeatureDetails",Dock=DockStyle.Fill,Margin=new Padding(10,0,0,0),
                Padding=new Padding(9,6,9,6),ColumnCount=1,RowCount=3,BackColor=Color.White};
            detail.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));
            detail.RowStyles.Add(new RowStyle(SizeType.AutoSize));
            detail.RowStyles.Add(new RowStyle(SizeType.Absolute,0));
            detail.RowStyles.Add(new RowStyle(SizeType.Percent,100));

            var header=new TableLayoutPanel{Dock=DockStyle.Fill,AutoSize=true,Margin=new Padding(0,0,0,5),ColumnCount=1,RowCount=3};
            header.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));
            foreach(int height in new[]{27,23,23})header.RowStyles.Add(new RowStyle(SizeType.Absolute,height));
            workspaceFeatureTitle=new Label{Dock=DockStyle.Fill,AutoEllipsis=true,ForeColor=WorkspaceCatalogInk,UseMnemonic=false,
                Font=new Font(Font.FontFamily,11,FontStyle.Bold),TextAlign=ContentAlignment.MiddleLeft,Margin=Padding.Empty};
            workspaceDiskChoice=new Label{Dock=DockStyle.Fill,AutoEllipsis=true,TextAlign=ContentAlignment.MiddleLeft,
                ForeColor=WorkspaceCatalogMuted,Margin=Padding.Empty};
            workspaceDraftChoice=new Label{Dock=DockStyle.Fill,AutoEllipsis=true,TextAlign=ContentAlignment.MiddleLeft,Margin=Padding.Empty};
            header.Controls.Add(workspaceFeatureTitle,0,0);
            header.Controls.Add(workspaceDiskChoice,0,1);
            header.Controls.Add(workspaceDraftChoice,0,2);
            detail.Controls.Add(header,0,0);

            parameters.Dock=DockStyle.Fill;
            parameters.Margin=new Padding(0,1,0,5);
            detail.Controls.Add(parameters,0,1);
            detailsArea.Dock=DockStyle.Fill;
            detail.Controls.Add(detailsArea,0,2);
            detail.SizeChanged+=(s,e)=>SizeWorkspaceParameters();
            split.Controls.Add(detail,1,0);
            return split;
        }

        void SizeWorkspaceParameters(){
            if(workspaceFeatureDetail==null||!workspaceFeatureDetail.Visible)return;
            var detail=workspaceFeatureDetail;
            int width=detail.ClientSize.Width-detail.Padding.Horizontal-parameterPanel.Margin.Horizontal;
            int height=0;
            if(parameterPanel.Visible&&width>0&&parameterPanel.Controls.Cast<Control>().Any(control=>control.Visible)){
                int preferred=parameterPanel.GetPreferredSize(new Size(width,0)).Height+parameterPanel.Margin.Vertical;
                // Keep room for the selected feature's explanation when its controls need to scroll.
                int headerHeight=detail.GetControlFromPosition(0,0).Height;
                int available=detail.ClientSize.Height-detail.Padding.Vertical-headerHeight;
                height=Math.Min(preferred,Math.Max(0,available/2));
            }
            if(detail.RowStyles[1].Height!=height)detail.RowStyles[1].Height=height;
        }

        DataGridView BuildWorkspaceFeatureGrid(){
            var grid=new DataGridView{Name="workspaceFeatureGrid",Dock=DockStyle.Fill,Margin=Padding.Empty,
                AllowUserToAddRows=false,AllowUserToDeleteRows=false,AllowUserToResizeRows=false,AllowUserToOrderColumns=false,StandardTab=true,
                MultiSelect=false,RowHeadersVisible=false,SelectionMode=DataGridViewSelectionMode.FullRowSelect,
                BackgroundColor=Color.White,AutoSizeColumnsMode=DataGridViewAutoSizeColumnsMode.Fill,
                EditMode=DataGridViewEditMode.EditOnKeystrokeOrF2,BorderStyle=BorderStyle.FixedSingle,
                GridColor=WorkspaceCatalogLine,EnableHeadersVisualStyles=false};
            grid.ColumnHeadersHeightSizeMode=DataGridViewColumnHeadersHeightSizeMode.AutoSize;
            grid.ColumnHeadersDefaultCellStyle.BackColor=WorkspaceCatalogSelection;
            grid.ColumnHeadersDefaultCellStyle.ForeColor=WorkspaceCatalogInk;
            grid.ColumnHeadersDefaultCellStyle.Padding=new Padding(2,3,2,3);
            grid.DefaultCellStyle.SelectionBackColor=WorkspaceCatalogSelection;
            grid.DefaultCellStyle.ForeColor=WorkspaceCatalogInk;
            grid.DefaultCellStyle.WrapMode=DataGridViewTriState.True;
            grid.DefaultCellStyle.SelectionForeColor=WorkspaceCatalogInk;
            grid.RowTemplate.Height=40;
            grid.RowTemplate.MinimumHeight=34;
            grid.AutoSizeRowsMode=DataGridViewAutoSizeRowsMode.DisplayedCellsExceptHeaders;
            grid.Columns.Add(new DataGridViewTextBoxColumn{Name="feature",HeaderText=UiLanguage.Translate("功能"),ReadOnly=true,FillWeight=33,MinimumWidth=66});
            grid.Columns.Add(new DataGridViewTextBoxColumn{Name="disk",HeaderText=UiLanguage.Translate("磁盘方案"),ReadOnly=true,FillWeight=32,MinimumWidth=66});
            grid.Columns.Add(new DataGridViewTextBoxColumn{Name="draft",HeaderText=UiLanguage.Translate("草稿方案"),FillWeight=35,MinimumWidth=72});
            foreach(DataGridViewColumn column in grid.Columns)column.SortMode=DataGridViewColumnSortMode.NotSortable;
            grid.CurrentCellChanged+=(s,e)=>{
                if(!syncingWorkspaceCatalog&&grid.CurrentRow!=null)SelectWorkspaceCatalogRow((int)grid.CurrentRow.Tag);
            };
            grid.CurrentCellDirtyStateChanged+=(s,e)=>{
                if(!syncingWorkspaceCatalog&&grid.IsCurrentCellDirty)grid.CommitEdit(DataGridViewDataErrorContexts.Commit);
            };
            grid.CellValueChanged+=(s,e)=>{
                if(syncingWorkspaceCatalog||e.RowIndex<0||e.ColumnIndex!=2)return;
                var row=grid.Rows[e.RowIndex];
                int index=(int)row.Tag;
                if(index==WorkspacePythonRow){QueueWorkspacePythonChoice(Convert.ToString(row.Cells[2].Value));return;}
                if(index<0||!Ready||row.Cells[2].ReadOnly)return;
                if(SettingsRegistry.IsFixedFeature(uiRows[index].Key)||row.Cells[2].Value==null)return;
                syncingWorkspaceCatalog=true;
                try{
                    SelectWorkspaceCatalogRow(index,false);
                    SetDraftChoice(index,FeatureUiRows.SelectionChoice(index,row.Cells[2].Value));
                    UpdateActions();
                }finally{syncingWorkspaceCatalog=false;}
                SyncWorkspaceCatalog();
            };
            grid.EditingControlShowing+=(s,e)=>{
                var combo=e.Control as ComboBox;
                if(combo==null)return;
                int width=combo.Width;
                foreach(object value in combo.Items)width=Math.Max(width,TextRenderer.MeasureText(Convert.ToString(value),combo.Font).Width+30);
                combo.DropDownWidth=width;
            };
            return grid;
        }

        void SetWorkspaceTaskTools(WorkspaceGroup group,Control tools){
            workspaceTaskTools[group]=tools;
            workspaceStandaloneTools.Controls.Add(tools);
            UpdateWorkspaceTaskTools();
        }

        void UpdateWorkspaceTaskTools(){
            foreach(var entry in workspaceTaskTools)
                entry.Value.Visible=entry.Key==workspaceGroup;
            bool hasFeatures=workspaceGroup<WorkspaceGroup.Observe;
            workspaceStandaloneTools.Visible=!hasFeatures;
            workspaceFeatureSplit.Visible=hasFeatures;
            if(hasFeatures)workspaceFeatureSplit.BringToFront();else workspaceStandaloneTools.BringToFront();
        }

        void ChooseWorkspaceTask(WorkspaceGroup group,int selected=-1){
            if(workspaceFeatureGrid==null||applyInProgress)return;
            workspaceFeatureGrid.EndEdit();
            bool groupChanged=workspaceGroup!=group;
            int groupIndex=(int)group;
            workspaceGroup=group;
            workspaceTaskTitle.Text=UiLanguage.Translate(WorkspaceGroupTitles[groupIndex]);
            workspaceTaskDescription.Text=UiLanguage.Translate(WorkspaceGroupDescriptions[groupIndex]);
            workspaceFeatureGrid.Columns[2].HeaderText=group==WorkspaceGroup.Resource||group==WorkspaceGroup.Prerequisites?UiLanguage.Translate("选项"):UiLanguage.Translate("草稿方案");
            UpdateWorkspaceTaskTools();

            syncingWorkspaceCatalog=true;
            try{
                if(groupChanged||workspaceFeatureGrid.Rows.Count==0){
                    workspaceFeatureGrid.Rows.Clear();
                    foreach(string key in WorkspaceFeatureKeys[groupIndex]){
                        int settingsRow=WorkspaceSettingsRow(key);
                        if(settingsRow!=-1){
                            AddWorkspaceInformationRow(settingsRow,new DataGridViewTextBoxCell());
                            continue;
                        }
                        int index=FeatureUiRows.Index(key);
                        var viewRow=workspaceFeatureGrid.Rows[workspaceFeatureGrid.Rows.Add()];
                        viewRow.Tag=index;
                        viewRow.Cells[2]=CreateWorkspaceDraftCell(index);
                        SyncWorkspaceFeatureRow(viewRow,index);
                        if(key=="ai-enhancement")AddWorkspaceInformationRow(WorkspaceAiFlashbangRow,new DataGridViewTextBoxCell());
                    }
                    if(group==WorkspaceGroup.Resource)AddWorkspaceInformationRow(WorkspacePythonRow,CreateWorkspacePythonChoiceCell());
                    if(group==WorkspaceGroup.Prerequisites){
                        for(int i=0;i<PrerequisiteInfo.Mechanisms.Length;i++)
                            AddWorkspaceInformationRow(FirstPrerequisiteRow-i,new DataGridViewTextBoxCell());
                    }
                }
                if(workspaceFeatureGrid.Rows.Count==0)workspaceTaskSelection[groupIndex]=-1;
                else{
                    if(selected==-1)selected=workspaceTaskSelection[groupIndex];
                    var viewRow=FindWorkspaceCatalogRow(selected)??workspaceFeatureGrid.Rows[0];
                    SelectWorkspaceCatalogRow((int)viewRow.Tag,false);
                    if(workspaceFeatureGrid.CurrentRow!=viewRow)workspaceFeatureGrid.CurrentCell=viewRow.Cells[0];
                }
            }finally{syncingWorkspaceCatalog=false;}
            UpdateActions();
        }

        DataGridViewCell CreateWorkspaceDraftCell(int index){
            if(SettingsRegistry.IsFixedFeature(uiRows[index].Key))return new DataGridViewTextBoxCell();
            if(FeatureUiRows.IsAudio(index))return new DataGridViewCheckBoxCell{ThreeState=false};
            var cell=new DataGridViewComboBoxCell{FlatStyle=FlatStyle.Flat,DisplayMember="Text",ValueMember="Value"};
            cell.DataSource=choices[index].Select(choice=>new WorkspaceChoiceOption(choice)).ToArray();
            return cell;
        }

        void AddWorkspaceInformationRow(int index,DataGridViewCell choice){
            var row=workspaceFeatureGrid.Rows[workspaceFeatureGrid.Rows.Add()];
            row.Tag=index;
            row.Cells[2]=choice;
            SyncWorkspaceFeatureRow(row,index);
        }

        int WorkspaceSelectedCatalogRow {get{return workspaceTaskSelection[(int)workspaceGroup];}}
        bool WorkspaceInformationSelected {get{return WorkspaceSelectedCatalogRow<-1;}}

        void SelectWorkspaceCatalogRow(int index,bool refresh=true){
            workspaceTaskSelection[(int)workspaceGroup]=index;
            if(refresh)UpdateActions();
        }

        DataGridViewRow FindWorkspaceCatalogRow(int index){
            foreach(DataGridViewRow row in workspaceFeatureGrid.Rows)
                if((int)row.Tag==index)return row;
            return null;
        }

        void ShowWorkspaceFeature(int row){
            if(row<0||row>=uiRows.Length)return;
            SelectWorkspaceFeature(uiRows[row].Key);
        }

        void SelectWorkspaceFeature(string key){
            string visible=WorkspaceVisibleFeatureKey(key);
            if(visible==WorkspaceDebugHotkeysKey){
                ReturnToWorkspaceEditor();
                ChooseWorkspaceTask(WorkspaceGroup.Observe);
                debugHotkeys.Focus();
                return;
            }
            int index=WorkspaceSettingsRow(visible);
            if(index==-1)index=Array.FindIndex(uiRows,row=>row.Key==visible);
            if(index==-1)return;
            ReturnToWorkspaceEditor();
            ChooseWorkspaceTask(WorkspaceGroupForFeature(visible),index);
            workspaceFeatureGrid.Focus();
        }

        void SyncWorkspaceCatalog(){
            if(workspaceFeatureGrid==null||syncingWorkspaceCatalog||IsDisposed||Disposing)return;
#if VERIFICATION
            workspaceCatalogFullSyncs++;
#endif
            syncingWorkspaceCatalog=true;
            try{
                foreach(DataGridViewRow row in workspaceFeatureGrid.Rows)SyncWorkspaceFeatureRow(row,(int)row.Tag);
                var active=FindWorkspaceCatalogRow(WorkspaceSelectedCatalogRow);
                if(active!=null&&workspaceFeatureGrid.CurrentRow!=active)workspaceFeatureGrid.CurrentCell=active.Cells[0];
                if(active!=null&&workspaceGroup<WorkspaceGroup.Observe)RefreshWorkspaceFeatureDetails();
                SizeWorkspaceParameters();
            }finally{syncingWorkspaceCatalog=false;}
            RefreshWorkspaceNavigation();
        }

        // Recreate only the presentation cells: draft values and per-group selections
        // remain in settingsDraft and workspaceTaskSelection.
        void RefreshWorkspaceLanguage(){
            if(workspaceFeatureGrid==null)return;
            workspaceFeatureGrid.EndEdit();
            if(workspaceProductSubtitle!=null)workspaceProductSubtitle.Text=UiLanguage.Translate("原生修改器 · ")+ReleaseInfo.CandidateRevision;
            if(workspaceFeaturesHeading!=null)workspaceFeaturesHeading.Text=UiLanguage.Translate("功能配置");
            if(workspaceToolsHeading!=null)workspaceToolsHeading.Text=UiLanguage.Translate("安装工具");
            workspaceTaskTitle.Text=UiLanguage.Translate(WorkspaceGroupTitles[(int)workspaceGroup]);
            workspaceTaskDescription.Text=UiLanguage.Translate(WorkspaceGroupDescriptions[(int)workspaceGroup]);
            workspaceFeatureGrid.Columns[0].HeaderText=UiLanguage.Translate("功能");
            workspaceFeatureGrid.Columns[1].HeaderText=UiLanguage.Translate("磁盘方案");
            workspaceFeatureGrid.Columns[2].HeaderText=UiLanguage.Translate(workspaceGroup==WorkspaceGroup.Resource||workspaceGroup==WorkspaceGroup.Prerequisites?"选项":"草稿方案");
            syncingWorkspaceCatalog=true;
            try{
                foreach(DataGridViewRow row in workspaceFeatureGrid.Rows){
                    int index=(int)row.Tag;
                    if(index>=0)row.Cells[2]=CreateWorkspaceDraftCell(index);
                    else if(index==WorkspacePythonRow)row.Cells[2]=CreateWorkspacePythonChoiceCell();
                    SyncWorkspaceFeatureRow(row,index);
                }
            }finally{syncingWorkspaceCatalog=false;}
            if(workspaceReviewList!=null){
                string[] headings={"项目","磁盘已读值","应用草稿值","说明"};
                for(int i=0;i<headings.Length;i++)workspaceReviewList.Columns[i].Text=UiLanguage.Translate(headings[i]);
                workspaceReviewList.AccessibleName=UiLanguage.Translate("磁盘与待应用项差异");
                workspaceReviewLocate.Text=UiLanguage.Translate("定位到功能");
                workspaceReviewUndo.Text=UiLanguage.Translate("撤销所选草稿");
            }
            RefreshWorkspaceReview();
            SyncWorkspaceCatalog();
        }

        void SyncWorkspaceCatalogRow(int index){
            if(workspaceFeatureGrid==null||syncingWorkspaceCatalog||IsDisposed||Disposing)return;
            syncingWorkspaceCatalog=true;
            try{
                var row=FindWorkspaceCatalogRow(index);
                if(row!=null)SyncWorkspaceFeatureRow(row,index);
                if(row!=null&&WorkspaceSelectedCatalogRow==index)RefreshWorkspaceFeatureDetails();
            }finally{syncingWorkspaceCatalog=false;}
            RefreshWorkspaceNavigation();
        }

        void SyncWorkspaceFeatureRow(DataGridViewRow row,int index){
            if(index==WorkspacePythonRow){SyncWorkspacePythonRow(row);return;}
            if(index==WorkspaceLensRegionRow||index==WorkspaceLensPostProcessRow||index==WorkspaceQuickEquipmentRow){
                bool pending=WorkspaceSettingsPending(index);
                row.Cells[0].Value=WorkspaceSettingsName(index)+(pending?UiLanguage.Translate("（待应用）"):"");
                row.Cells[1].Value=Ready?WorkspaceSettingsSummary(index,inspection.Config):UiLanguage.Translate("待读取");
                var draftCell=row.Cells[2];
                draftCell.Value=WorkspaceSettingsSummary(index,settingsDraft);
                draftCell.ReadOnly=true;
                draftCell.ToolTipText=UiLanguage.Translate("使用右侧设置按钮编辑。");
                draftCell.Style.BackColor=pending?WorkspaceCatalogDraft:Color.White;
                draftCell.Style.ForeColor=draftCell.Style.SelectionForeColor=pending?WorkspaceCatalogAmber:WorkspaceCatalogInk;
                draftCell.Style.SelectionBackColor=pending?WorkspaceCatalogDraft:WorkspaceCatalogSelection;
                return;
            }
            if(index==WorkspaceAiFlashbangRow){
                row.Cells[0].Value=UiLanguage.Translate(WorkspaceAiFlashbangName);
                row.Cells[1].Value=AiFlashbangDiskText();
                row.Cells[2].Value=AiFlashbangDraftText();
                row.Cells[2].ReadOnly=true;
                row.Cells[2].ToolTipText=UiLanguage.Translate("随 AI 增强总开关启用。");
                return;
            }
            if(index<=FirstPrerequisiteRow){
                var mechanism=PrerequisiteInfo.Mechanisms[FirstPrerequisiteRow-index];
                row.Cells[0].Value=UiLanguage.Translate(mechanism.Key);
                row.Cells[1].Value=UiLanguage.Translate("基础机制");
                row.Cells[2].Value=UiLanguage.Translate("只读说明");
                row.Cells[2].ReadOnly=true;
                return;
            }
            bool fixedChoice=SettingsRegistry.IsFixedFeature(uiRows[index].Key);
            bool changed=Ready&&(Pending(index));
            string name=UiLanguage.Translate(uiRows[index].Name);
            string disk=WorkspaceDiskStatus(index);
            Color diskColor=WorkspaceDiskStatusColor(index);
            row.Cells[0].Value=changed?name+UiLanguage.Translate("（待应用）"):name;
            row.Cells[0].ToolTipText=changed?name+UiLanguage.Translate(" · 有待应用更改"):name;
            row.Cells[1].Value=disk;
            row.Cells[1].ToolTipText=disk;
            for(int column=0;column<2;column++)row.Cells[column].Style.ForeColor=row.Cells[column].Style.SelectionForeColor=diskColor;
            var draft=row.Cells[2];
            object value=fixedChoice?UiLanguage.Translate("固定开启"):FeatureUiRows.SelectionValue(index,Choice(index));
            if(!Object.Equals(draft.Value,value))draft.Value=value;
            bool lensUnavailable=uiRows[index].Key==WorkspaceLensMagnificationKey&&!settingsDraft.LensRegionRecognitionEnabled;
            draft.ReadOnly=fixedChoice||!Ready||lensUnavailable;
            draft.ToolTipText=lensUnavailable?UiLanguage.Translate("需开启镜片区域识别。"):fixedChoice?UiLanguage.Translate("应用后固定开启。"):WorkspaceDraftText(index);
            Color accent=Ready&&!CompatibleChoice(index,Choice(index))?WorkspaceStatusBlocked:changed?WorkspaceCatalogAmber:WorkspaceCatalogInk;
            draft.Style.BackColor=changed?WorkspaceCatalogDraft:Color.White;
            draft.Style.ForeColor=accent;
            draft.Style.SelectionForeColor=accent;
            draft.Style.SelectionBackColor=changed?WorkspaceCatalogDraft:WorkspaceCatalogSelection;
        }

        Color WorkspaceDiskStatusColor(int index){
            Color status=StatusColor(index);
            if(Ready&&index==InfantryVaultRow&&inspection.RequiresRebuild&&status!=Color.Red)return WorkspaceCatalogAmber;
            return status==Color.Green?WorkspaceStatusEnabled:status==Color.DarkGoldenrod?WorkspaceCatalogAmber:
                status==Color.Red?WorkspaceStatusBlocked:WorkspaceStatusDisabled;
        }

        string WorkspaceDiskStatus(int index){
            if(!Ready)return UiLanguage.Translate("待读取");
            int actual=Actual(index);
            string status=UiLanguage.Translate(index==WeaponActionsRow?WeaponActionModule.Summary(inspection.Config):
                FeatureUiRows.IsAudio(index)?AudioSettingStatus(actual==1):choices[index][actual]);
            Color color=StatusColor(index);
            if(color==Color.Red&&!status.Contains(UiLanguage.Translate("不兼容")))return UiLanguage.Translate("不兼容 / ")+status;
            if(index==InfantryVaultRow&&inspection.RequiresRebuild&&color!=Color.Red)return UiLanguage.Translate("本版设置待写入");
            if(color==Color.DarkGoldenrod&&!status.Contains(UiLanguage.Translate("待更新")))return status+UiLanguage.Translate(" · 待更新");
            return status;
        }


        string WorkspaceDraftText(int index){
            if(!Ready)return UiLanguage.Translate("待读取");
            if(SettingsRegistry.IsFixedFeature(uiRows[index].Key))return UiLanguage.Translate("固定开启");
            int choice=Choice(index);
            return choice>=0&&choice<choices[index].Length?UiLanguage.Translate(choices[index][choice]):UiLanguage.Translate("未选择");
        }

        string AiFlashbangDiskText(){
            if(!Ready)return UiLanguage.Translate("待读取");
            if(inspection.RequiresRebuild)return UiLanguage.Translate("应用新版后可用");
            return inspection.Config.AiEnhancementEnabled?UiLanguage.Translate("随 AI 增强启用"):UiLanguage.Translate("随 AI 增强关闭");
        }

        string AiFlashbangDraftText(){
            return !Ready?UiLanguage.Translate("待读取"):settingsDraft.AiEnhancementEnabled?UiLanguage.Translate("随 AI 增强启用"):UiLanguage.Translate("随 AI 增强关闭");
        }

        bool WorkspaceSettingsPending(int index){
            if(index==WorkspaceLensRegionRow)return LensRegionPending;
            if(index==WorkspaceLensPostProcessRow)return LensPostProcessPending;
            return Ready&&QuickEquipmentDialog.Pending(inspection.Config,settingsDraft);
        }

        static string WorkspaceSettingsName(int index){
            if(index==WorkspaceLensRegionRow)return UiLanguage.Translate(WorkspaceLensRegionName);
            if(index==WorkspaceLensPostProcessRow)return UiLanguage.Translate(WorkspaceLensPostProcessName);
            return UiLanguage.Translate(WorkspaceQuickEquipmentName);
        }

        static string WorkspaceSettingsSummary(int index,Settings settings){
            if(index==WorkspaceLensRegionRow)
                return !settings.LensRegionRecognitionEnabled?UiLanguage.Translate("关闭"):UiLanguage.Translate("开启 · 准星裁剪")+(settings.LensAdsReticleClipEnabled?UiLanguage.Translate("开"):UiLanguage.Translate("关"));
            if(index==WorkspaceLensPostProcessRow)
                return settings.LensRegionRecognitionEnabled?UiLanguage.Translate("按武器配置 · ")+UiLanguage.Translate(LensEffectsDialog.ThermalPaletteName(settings.LensThermalPalette)):UiLanguage.Translate("需开启区域识别");
            return UiLanguage.Translate(QuickEquipmentDialog.Summary(settings));
        }

        void RefreshWorkspaceFeatureDetails(){
            int index=WorkspaceSelectedCatalogRow;
            workspacePythonRefresh.Visible=index==WorkspacePythonRow;
            string lensFeature=WorkspaceLensFeatureAt(index);
            lensEffectsSettings.Visible=lensFeature!=null;
            if(lensFeature!=null)lensEffectsSettings.Text=(index>=0?UiLanguage.Translate(uiRows[index].Name):WorkspaceSettingsName(index))+UiLanguage.Translate("设置…");
            quickEquipmentSettings.Visible=index==WorkspaceQuickEquipmentRow;
            lensEffectsSettings.Enabled=quickEquipmentSettings.Enabled=Ready&&!applyInProgress;
            if(index==WorkspaceLensRegionRow||index==WorkspaceLensPostProcessRow||index==WorkspaceQuickEquipmentRow){
                SetWorkspaceDetailHeader(WorkspaceSettingsName(index),
                    Ready?UiLanguage.Translate("磁盘方案 · ")+WorkspaceSettingsSummary(index,inspection.Config):UiLanguage.Translate("待读取"),
                    UiLanguage.Translate("草稿方案 · ")+WorkspaceSettingsSummary(index,settingsDraft),WorkspaceCatalogMuted,
                    WorkspaceSettingsPending(index)?WorkspaceCatalogAmber:WorkspaceCatalogMuted);
                if(index==WorkspaceLensRegionRow)
                    details.Text=UiLanguage.Translate("识别镜片范围，供镜内放大、ADS 准星裁剪和镜内后处理使用。可调整区域、遮罩和手动标记。");
                else if(index==WorkspaceLensPostProcessRow)
                    details.Text=LensEffectsDialog.WeaponProfileLocation+UiLanguage.Translate(" Lens.PostProcess 留空或填 0 关闭，1 为热成像，2 为敌人高亮。可单独设置热成像是否只高亮敌方。");
                else
                    details.Text=UiLanguage.Translate("快速投雷跟随手雷键，快速近战跟随装备栏 1 的近战键。两项分别设置，动作结束后自动切回原装备。");
                return;
            }
            if(index==WorkspacePythonRow){RefreshWorkspacePythonDetails();return;}
            if(index==WorkspaceAiFlashbangRow){
                SetWorkspaceDetailHeader(UiLanguage.Translate(WorkspaceAiFlashbangName),UiLanguage.Translate("磁盘方案 · ")+AiFlashbangDiskText(),
                    UiLanguage.Translate("草稿方案 · ")+AiFlashbangDraftText(),WorkspaceCatalogMuted,WorkspaceCatalogMuted);
                details.Text=UiLanguage.Translate("开启并应用 AI 增强，下次启动游戏时自动启用。\r\n\r\n")
                    +UiLanguage.Translate("武器模板名含小写 flashbang，例如 my_flashbang。随后为武器绑定有效的 AI 模板。\r\n\r\n")
                    +UiLanguage.Translate("武器 tweak 中填写\r\n")
                    +"ObjectTemplate.aiTemplate my_flashbang_AI\r\n\r\n"
                    +UiLanguage.Translate("在模组加载的 ai/Weapons.ai 中定义同名模板\r\n")
                    +"weaponTemplate.create my_flashbang_AI\r\n"
                    +"weaponTemplate.setExplosionRadius 10.0\r\n\r\n"
                    +UiLanguage.Translate("受闪范围填正数，单位为米。Bot 会结合该范围和朝向判定，投射物的爆炸半径另行设置。")
                    +UiLanguage.Translate("weaponTemplate.isThrown 可省略，也可按装备的实际用法设置。\r\n\r\n")
                    +UiLanguage.Translate("要禁用 Bot 主动选用这把武器，把各目标类型的 weaponTemplate.setStrength 权重设为 0。");
                return;
            }
            if(index<=FirstPrerequisiteRow){
                var mechanism=PrerequisiteInfo.Mechanisms[FirstPrerequisiteRow-index];
                SetWorkspaceDetailHeader(UiLanguage.Translate(mechanism.Key),UiLanguage.Translate("基础机制"),UiLanguage.Translate("只读说明"),WorkspaceStatusDisabled,WorkspaceCatalogMuted);
                details.Text=UiLanguage.Translate(mechanism.Value);
                return;
            }
            if(index<0)return;
            bool changed=Ready&&(Pending(index));
            SetWorkspaceDetailHeader(UiLanguage.Translate(uiRows[index].Name),UiLanguage.Translate("磁盘方案 · ")+WorkspaceDiskStatus(index),
                (workspaceGroup==WorkspaceGroup.Resource||workspaceGroup==WorkspaceGroup.Prerequisites?UiLanguage.Translate("选项 · "):UiLanguage.Translate("草稿方案 · "))+
                WorkspaceDraftText(index)+(changed?UiLanguage.Translate("（待应用）"):""),WorkspaceDiskStatusColor(index),changed?WorkspaceCatalogAmber:WorkspaceCatalogMuted);
        }

        void SetWorkspaceDetailHeader(string title,string disk,string option,Color diskColor,Color optionColor){
            workspaceFeatureTitle.Text=title;
            workspaceDiskChoice.Text=disk;
            workspaceDiskChoice.ForeColor=diskColor;
            workspaceDraftChoice.Text=option;
            workspaceDraftChoice.ForeColor=optionColor;
            uiToolTip.SetToolTip(workspaceFeatureTitle,workspaceFeatureTitle.Text);
            uiToolTip.SetToolTip(workspaceDiskChoice,workspaceDiskChoice.Text);
            uiToolTip.SetToolTip(workspaceDraftChoice,workspaceDraftChoice.Text);
        }

        void RefreshWorkspaceNavigation(){
            if(workspaceNavigation==null)return;
            for(int i=0;i<workspaceTaskButtons.Length;i++){
                var group=(WorkspaceGroup)i;
                var button=workspaceTaskButtons[i];
                int changes=WorkspaceGroupChangeCount(group);
                bool smoke=group==WorkspaceGroup.Ai&&Ready&&observedSmokePending;
                bool selected=group==workspaceGroup;
                button.Text=UiLanguage.Translate(WorkspaceGroupTitles[i])+(changes>0?" · "+changes:"")+(smoke?" !":"");
                button.AccessibleName=UiLanguage.Translate(WorkspaceGroupTitles[i])+(changes>0?", "+changes+UiLanguage.Translate(" 个草稿字段"):"")+(smoke?UiLanguage.Translate("，烟雾资源待处理"):"");
                button.BackColor=selected?WorkspaceCatalogSelection:WorkspaceCatalogNav;
                button.ForeColor=selected?WorkspaceCatalogInk:Color.FromArgb(242,246,238);
                button.FlatAppearance.MouseOverBackColor=selected?WorkspaceCatalogSelection:Color.FromArgb(44,70,57);
                button.FlatAppearance.MouseDownBackColor=selected?WorkspaceCatalogSelection:Color.FromArgb(58,84,67);
                uiToolTip.SetToolTip(button,button.AccessibleName);
            }
        }
    }
}

