using System;
using System.ComponentModel;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Windows.Forms;

namespace BF2Patcher {
    public sealed partial class MainForm {
        static readonly Color WorkspacePaperColor=Color.FromArgb(245,245,239);
        static readonly Color WorkspaceNavColor=Color.FromArgb(28,48,43);
        static readonly Color WorkspaceAccentColor=Color.FromArgb(48,91,66);
        static readonly Color WorkspaceWarningColor=Color.FromArgb(142,87,15);
        readonly Button workspaceSelectInstall=new Button{Name="workspaceSelectInstall",Text="切换安装",AutoSize=true};
        readonly Button languageChinese=CreateLanguageButton("languageChinese","中文");
        readonly Button languageEnglish=CreateLanguageButton("languageEnglish","English");
        readonly Button workspaceBack=new Button{Name="workspaceReturn",Text="返回编辑",AutoSize=true,Visible=false};
        readonly Label workspacePath=new Label{Name="workspacePath",Dock=DockStyle.Fill,AutoEllipsis=true};
        readonly Label workspaceFooterStatus=new Label{Name="workspaceFooterStatus",Dock=DockStyle.Fill,AutoEllipsis=true};
        readonly Label workspaceFooterDetail=new Label{Name="workspaceFooterDetail",Dock=DockStyle.Fill,AutoEllipsis=true,ForeColor=Color.DimGray};
        readonly Label workspaceActivityHeading=new Label{Name="workspaceActivityHeading",Dock=DockStyle.Fill,AutoEllipsis=true};
        readonly TextBox workspaceActivityDetail=new TextBox{Name="workspaceActivityDetail",Multiline=true,ReadOnly=true,BorderStyle=BorderStyle.None,Dock=DockStyle.Fill,ScrollBars=ScrollBars.Vertical,BackColor=Color.White};
        readonly ProgressBar workspaceProgress=new ProgressBar{Name="workspaceProgress",Dock=DockStyle.Fill};
        const string WorkspaceDebugHotkeysKey="debug-hotkeys";
        const string WorkspaceDebugHotkeysName="调试快捷键";
        const string WorkspaceDebugHotkeysHelp="默认关闭。关闭时跳过这组快捷键的检测和采样。应用后下次启动游戏生效。";
        readonly CheckBox debugHotkeys=new CheckBox{Name="debugHotkeys",Text="调试快捷键（F6–F9、Ctrl+F10）",AutoSize=true};
        readonly TextBox workspaceAiDetails=new TextBox{Name="workspaceAiDetails",Width=580,Height=150,Multiline=true,ReadOnly=true,ScrollBars=ScrollBars.Vertical,Visible=false};
        readonly System.Collections.Generic.List<string> workspaceCompletedSteps=new System.Collections.Generic.List<string>();
        Control workspaceEditor,workspaceReviewPage,workspaceActivityPage;
        bool workspaceReviewOpen,workspaceRepairAudio,workspaceSmokeReview,workspaceReadbackRequired;
        string workspaceCurrentStep,workspaceOutcome,workspaceActivityTarget;
        string workspaceActivityTitle;
        int workspaceActivityParticipant,workspaceActivityTotal;
        Func<string> workspaceActivityResult;
        PendingTargetDraft workspaceRecoveryDraft;

        static Button CreateLanguageButton(string name,string text) {
            return new Button{Name=name,Text=text,AccessibleName=text,AutoSize=true,MinimumSize=new Size(80,32),
                Padding=new Padding(8,0,8,0),Margin=new Padding(0,0,6,0),FlatStyle=FlatStyle.Flat,UseVisualStyleBackColor=false};
        }

        void RefreshLanguageButtons() {
            StyleLanguageButton(languageChinese,!UiLanguage.IsEnglish);
            StyleLanguageButton(languageEnglish,UiLanguage.IsEnglish);
        }

        static void StyleLanguageButton(Button button,bool selected) {
            button.BackColor=selected?Color.FromArgb(29,71,128):Color.FromArgb(234,240,249);
            button.ForeColor=selected?Color.White:Color.FromArgb(26,47,75);
            button.FlatAppearance.BorderColor=selected?Color.FromArgb(29,71,128):Color.FromArgb(155,175,199);
            button.FlatAppearance.MouseOverBackColor=selected?button.BackColor:Color.FromArgb(219,230,245);
            button.FlatAppearance.MouseDownBackColor=button.FlatAppearance.MouseOverBackColor;
            button.AccessibleDescription=selected?UiLanguage.Translate("当前界面语言"):UiLanguage.Translate("切换界面语言");
        }

        FlowLayoutPanel WorkspaceTools(string title,string description,params Control[] controls) {
            var panel=new FlowLayoutPanel{Dock=DockStyle.Fill,AutoScroll=true,WrapContents=true,Padding=new Padding(16),BackColor=WorkspacePaperColor};
            var heading=new Label{Text=title,AutoSize=true,Font=new Font(Font.FontFamily,17,FontStyle.Bold),ForeColor=WorkspaceNavColor,Margin=new Padding(3,3,3,10)};
            var caption=new Label{Text=description,AutoSize=true,MaximumSize=new Size(600,0),ForeColor=Color.DimGray,Margin=new Padding(3,0,3,12)};
            panel.Controls.Add(heading);panel.SetFlowBreak(heading,true);
            panel.Controls.Add(caption);panel.SetFlowBreak(caption,true);
            panel.Controls.AddRange(controls);
            panel.Layout+=(s,e)=>{
                if(!panel.Visible||panel.ClientSize.Width==0)return;
                // Include the rows after a status label that grows when new results arrive.
                int height=panel.GetPreferredSize(new Size(panel.ClientSize.Width,0)).Height;
                if(panel.AutoScrollMinSize.Height!=height)panel.AutoScrollMinSize=new Size(0,height);
            };
            return panel;
        }

        void BuildWorkspaceShell(Control catalog,Button help) {
            workspaceEditor=catalog;
            var frame=new TableLayoutPanel{Dock=DockStyle.Fill,BackColor=WorkspacePaperColor,ColumnCount=2,RowCount=3,Margin=Padding.Empty};
            frame.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute,200));
            frame.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));
            frame.RowStyles.Add(new RowStyle(SizeType.Absolute,86));
            frame.RowStyles.Add(new RowStyle(SizeType.Percent,100));
            frame.RowStyles.Add(new RowStyle(SizeType.Absolute,63));
            workspaceNavigation.Dock=DockStyle.Fill;workspaceNavigation.Margin=Padding.Empty;
            frame.Controls.Add(workspaceNavigation,0,0);frame.SetRowSpan(workspaceNavigation,3);

            var header=new TableLayoutPanel{Dock=DockStyle.Fill,Padding=new Padding(16,5,16,5),BackColor=Color.FromArgb(250,251,246),ColumnCount=3,RowCount=3,Margin=Padding.Empty};
            header.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));
            header.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
            header.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
            header.RowStyles.Add(new RowStyle(SizeType.Percent,32));
            header.RowStyles.Add(new RowStyle(SizeType.Percent,38));
            header.RowStyles.Add(new RowStyle(SizeType.Percent,30));
            var headerLabel=new Label{Text="当前游戏安装",Dock=DockStyle.Fill,ForeColor=Color.DimGray,TextAlign=ContentAlignment.BottomLeft,Margin=Padding.Empty};
            header.Controls.Add(headerLabel,0,0);
            workspacePath.Font=new Font("Consolas",10);
            workspacePath.ForeColor=WorkspaceNavColor;workspacePath.Margin=Padding.Empty;
            workspacePath.TextAlign=ContentAlignment.MiddleLeft;
            header.Controls.Add(workspacePath,0,1);
            state.Dock=DockStyle.Fill;state.AutoEllipsis=true;state.Margin=Padding.Empty;
            header.Controls.Add(state,0,2);
            workspaceSelectInstall.Anchor=AnchorStyles.None;workspaceSelectInstall.Padding=new Padding(9,1,9,1);
            header.Controls.Add(workspaceSelectInstall,1,0);header.SetRowSpan(workspaceSelectInstall,3);
            var languages=new FlowLayoutPanel{Name="workspaceLanguages",Anchor=AnchorStyles.Right,AutoSize=true,
                AutoSizeMode=AutoSizeMode.GrowAndShrink,WrapContents=false,Margin=new Padding(6,0,0,0)};
            languageEnglish.Margin=Padding.Empty;
            languages.Controls.Add(languageChinese);languages.Controls.Add(languageEnglish);
            header.Controls.Add(languages,2,0);header.SetRowSpan(languages,3);
            languageChinese.Click+=(s,e)=>SwitchLanguage(false);
            languageEnglish.Click+=(s,e)=>SwitchLanguage(true);
            frame.Controls.Add(header,1,0);
            workspaceSelectInstall.Click+=(s,e)=>OpenWorkspaceInstallSelector();

            var center=new Panel{Name="workspaceCenter",Dock=DockStyle.Fill,Margin=Padding.Empty,BackColor=WorkspacePaperColor};
            workspaceEditor.Dock=DockStyle.Fill;center.Controls.Add(workspaceEditor);
            workspaceReviewPage=BuildWorkspaceReview();workspaceReviewPage.Dock=DockStyle.Fill;workspaceReviewPage.Visible=false;center.Controls.Add(workspaceReviewPage);
            var activity=new TableLayoutPanel{Name="workspaceActivity",Dock=DockStyle.Fill,ColumnCount=1,RowCount=3,Padding=new Padding(16),Visible=false};
            activity.RowStyles.Add(new RowStyle(SizeType.Absolute,36));
            activity.RowStyles.Add(new RowStyle(SizeType.Absolute,22));
            activity.RowStyles.Add(new RowStyle(SizeType.Percent,100));
            workspaceActivityHeading.Font=new Font(Font.FontFamily,15,FontStyle.Bold);
            activity.Controls.Add(workspaceActivityHeading,0,0);
            activity.Controls.Add(workspaceProgress,0,1);
            activity.Controls.Add(workspaceActivityDetail,0,2);
            workspaceActivityPage=activity;center.Controls.Add(activity);
            frame.Controls.Add(center,1,1);

            var footer=new TableLayoutPanel{Dock=DockStyle.Fill,Padding=new Padding(16,4,16,7),ColumnCount=3,RowCount=2,Margin=Padding.Empty,BackColor=Color.FromArgb(250,251,246)};
            footer.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));
            footer.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));footer.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
            footer.RowStyles.Add(new RowStyle(SizeType.Percent,52));footer.RowStyles.Add(new RowStyle(SizeType.Percent,48));
            workspaceFooterStatus.Font=new Font(Font,FontStyle.Bold);
            footer.Controls.Add(workspaceFooterStatus,0,0);footer.Controls.Add(workspaceFooterDetail,0,1);
            workspaceBack.Anchor=AnchorStyles.None;
            footer.Controls.Add(workspaceBack,1,0);footer.SetRowSpan(workspaceBack,2);
            apply.Name="workspacePrimary";apply.AutoSize=true;apply.MinimumSize=new Size(168,37);apply.Anchor=AnchorStyles.None;
            apply.BackColor=WorkspaceAccentColor;apply.ForeColor=Color.White;apply.UseVisualStyleBackColor=false;
            apply.FlatStyle=FlatStyle.Flat;apply.FlatAppearance.BorderSize=0;
            apply.EnabledChanged+=(s,e)=>apply.BackColor=apply.Enabled?WorkspaceAccentColor:Color.FromArgb(225,231,220);
            footer.Controls.Add(apply,2,0);footer.SetRowSpan(apply,2);
            frame.Controls.Add(footer,1,2);
            workspaceBack.Click+=(s,e)=>ReturnToWorkspaceEditor(true);

            debugHotkeys.CheckedChanged+=(s,e)=>{
                if(syncing||!Ready||applyInProgress||debugHotkeys.Checked==settingsDraft.DebugHotkeysEnabled)return;
                settingsDraft.DebugHotkeysEnabled=debugHotkeys.Checked;
                UpdateApply();
            };
            running.MaximumSize=new Size(650,0);
            var observationTools=WorkspaceTools("实时观测","读数属于当前选中的安装。应用设置后，仍需读取新游戏实例的实际状态。",
                debugHotkeys,running,hudMonitorRefresh,aiStatus,aiPerformance,aiServiceStart,
                hudRuntimeStatus,aiServiceStatus,workspaceAiDetails,runtimeDiagnostics,fullscreenError,help,terminate);
            foreach(Control control in new Control[]{debugHotkeys,running,aiServiceStart,hudRuntimeStatus,aiServiceStatus,workspaceAiDetails})observationTools.SetFlowBreak(control,true);
            SetWorkspaceTaskTools(WorkspaceGroup.Observe,observationTools);
            var installationTools=WorkspaceTools("磁盘与恢复","BF2.exe 缺失或损坏时，可选择安装目录恢复内置原版。",
                refresh,restoreStock,restoreOtherDirectory,location,identity);
            location.AutoSize=identity.AutoSize=true;location.Dock=identity.Dock=DockStyle.None;
            installationTools.SetFlowBreak(restoreOtherDirectory,true);
            installationTools.SetFlowBreak(location,true);
            SetWorkspaceTaskTools(WorkspaceGroup.Install,installationTools);
            Controls.Add(frame);
            RefreshWorkspaceFooter();
        }

        void RefreshWorkspaceHeader() {
            if(workspaceEditor==null)return;
            string path=Ready&&!String.IsNullOrEmpty(inspectedPhysicalPath)?inspectedPhysicalPath:target.Text.Trim();
            workspacePath.Text=String.IsNullOrEmpty(path)?UiLanguage.Translate("尚未选择 BF2.exe"):path;
            uiToolTip.SetToolTip(workspacePath,path);
            uiToolTip.SetToolTip(state,state.Tag as string??state.Text);
            workspaceSelectInstall.Enabled=!applyInProgress&&!pythonManagementOpen;
        }

        string WorkspaceApplyBlockReason() {
            if(targetReadPending||targetReadBusy)return UiLanguage.Translate("正在读取所选安装。");
            if(!Ready)return UiLanguage.Translate(String.IsNullOrWhiteSpace(target.Text)?"请先选择 BF2.exe。":"请重新读取可用的 BF2.exe。");
            if(!processKnown||processState.Unknown.Count>0)return UiLanguage.Translate("无法确认游戏进程，请重读磁盘状态。");
            if(processState.Matches.Count>0)return UiLanguage.Translate("请正常退出游戏，再提交。");
            if(workspaceRepairAudio&&!repairAvailable)return UiLanguage.Translate("请开启音频修复，并核对当前方案的兼容性。");
            if(!workspaceRepairAudio&&!WorkspaceReviewRetriesSavedSmoke&&!applyAvailable&&WorkspaceReviewHasApplyWork)return UiLanguage.Translate("当前方案不可应用，请核对所选功能的兼容性。");
            return "";
        }

        void RefreshWorkspaceFooter() {
            if(workspaceEditor==null)return;
            RefreshWorkspaceHeader();
            if(applyInProgress){apply.Enabled=false;workspaceBack.Enabled=false;return;}
            workspaceBack.Enabled=true;
            workspaceBack.Visible=workspaceReviewOpen||workspaceActivityPage.Visible;
            if(workspaceReadbackRequired){
                apply.Text=UiLanguage.Translate("重读磁盘状态");
                apply.Enabled=!targetReadPending&&!targetReadBusy;
                workspaceFooterStatus.Text=UiLanguage.Translate(workspaceOutcome??"磁盘状态需要重新核对");
                workspaceFooterDetail.Text=UiLanguage.Translate("读回成功后才可继续编辑和提交。");
                uiToolTip.SetToolTip(workspaceFooterStatus,workspaceFooterStatus.Text);
                uiToolTip.SetToolTip(workspaceFooterDetail,workspaceFooterDetail.Text);
                return;
            }
            bool work=WorkspaceReviewHasApplyWork||workspaceRepairAudio||workspaceSmokeReview;
            bool smokeOnly=WorkspaceReviewRetriesSavedSmoke;
            string blocker=WorkspaceApplyBlockReason();
            if(workspaceReviewOpen){
                apply.Text=UiLanguage.Translate(smokeOnly?"确认并重试烟雾资源":"确认并应用");
                apply.Enabled=work&&blocker.Length==0;
            }else{
                apply.Text=smokeOnly?UiLanguage.Translate("重试已保存的烟雾资源"):
                    WorkspaceChangeCount>0?(UiLanguage.IsEnglish?"Review changes ("+WorkspaceChangeCount+")":"查看待应用项 "+WorkspaceChangeCount):
                    UiLanguage.Translate(work?"查看待处理维护":"查看待应用项");
                apply.Enabled=Ready&&work;
            }
            workspaceFooterStatus.Text=workspaceReviewOpen?
                UiLanguage.Translate(smokeOnly?"核对已保存的烟雾资源":WorkspaceChangeCount>0?"核对待应用的改动":"核对待处理维护"):
                workspaceActivityPage.Visible&&workspaceOutcome!=null?UiLanguage.Translate(workspaceOutcome):
                WorkspaceChangeCount>0?(UiLanguage.IsEnglish?WorkspaceChangeCount+" draft fields changed":"有 "+WorkspaceChangeCount+" 项草稿字段"):
                UiLanguage.Translate(work?"有待处理的维护项":"磁盘方案与草稿一致");
            workspaceFooterDetail.Text=blocker.Length>0?blocker:
                UiLanguage.Translate(smokeOnly?"使用当前安装已保存的烟雾设置重试。":observedSmokePending?"有已保存的烟雾资源待处理。":
                workspaceReviewOpen?"确认后将写入顶部所示的安装。":work?"查看实际改动和维护范围。":"可浏览功能或修改草稿。");
            uiToolTip.SetToolTip(workspaceFooterStatus,workspaceFooterStatus.Text);
            uiToolTip.SetToolTip(workspaceFooterDetail,workspaceFooterDetail.Text);
        }

        void OpenWorkspaceReview(bool repairAudio=false,bool savedSmoke=false) {
            if(applyInProgress||workspaceReadbackRequired||!Ready)return;
            workspaceFeatureGrid.EndEdit();
            workspaceReviewOpen=true;workspaceRepairAudio=repairAudio;workspaceSmokeReview=savedSmoke;
            workspaceEditor.Visible=false;workspaceActivityPage.Visible=false;
            workspaceReviewPage.Visible=true;workspaceReviewPage.BringToFront();
            RefreshWorkspaceReview();
            RefreshWorkspaceFooter();
            if(apply.Enabled)apply.Focus();else workspaceBack.Focus();
        }

        void ReturnToWorkspaceEditor(bool focus=false) {
            if(applyInProgress||workspaceEditor==null)return;
            workspaceReviewOpen=workspaceRepairAudio=workspaceSmokeReview=false;
            workspaceReviewPage.Visible=false;workspaceActivityPage.Visible=false;
            workspaceActivityResult=null;
            workspaceEditor.Visible=true;workspaceEditor.BringToFront();
            RefreshWorkspaceReview();
            RefreshWorkspaceFooter();
            if(focus&&apply.Enabled)apply.Focus();
        }

        void WorkspacePrimaryAction() {
            if(applyInProgress)return;
            if(workspaceReadbackRequired){RefreshWorkspaceDisk();return;}
            if(!workspaceReviewOpen){OpenWorkspaceReview(savedSmoke:WorkspaceOnlySavedSmokeWork);return;}
            RefreshWorkspaceFooter();
            if(!apply.Enabled)return;
            if(WorkspaceReviewRetriesSavedSmoke)RetrySmokeResources();
            else Change(workspaceRepairAudio);
        }

        void RefreshWorkspaceDisk() {
            if(applyInProgress||pythonManagementOpen||targetReadPending||targetReadBusy)return;
            var draft=workspaceRecoveryDraft??CapturePendingTargetDraft();
            workspaceOutcome=null;workspaceAiDetails.Visible=false;
            ReturnToWorkspaceEditor();
            ReloadTarget(draft);
        }

        bool ConfirmWorkspaceSwitch(string next) {
            if(String.Equals(next,target.Text,StringComparison.OrdinalIgnoreCase))return true;
            var retained=workspaceRecoveryDraft??CapturePendingTargetDraft();
            int edits=retained==null?0:SettingsRegistry.Fields.Count(field=>!Object.Equals(field.Get(retained.Applied),field.Get(retained.Draft)));
            if(edits==0)return true;
            string message=UiLanguage.IsEnglish?"Switching installations will discard "+edits+" draft changes for this installation. Discard and switch?":
                "切换安装会丢弃此安装的 "+edits+" 项草稿。是否丢弃并切换？";
            return UiLanguage.MessageBox(this,message,"丢弃草稿并切换",
                MessageBoxButtons.YesNo,MessageBoxIcon.Warning,MessageBoxDefaultButton.Button2)==DialogResult.Yes;
        }

        void OpenWorkspaceInstallSelector() {
            if(applyInProgress||pythonManagementOpen)return;
            using(var picker=new Form{Text="选择 BF2 安装",StartPosition=FormStartPosition.CenterParent,Size=new Size(625,355),
                MinimumSize=new Size(465,290),ShowInTaskbar=false,MinimizeBox=false,MaximizeBox=false,Font=Font,AutoScaleMode=AutoScaleMode.Dpi}){
                var layout=new TableLayoutPanel{Dock=DockStyle.Fill,Padding=new Padding(12),ColumnCount=1,RowCount=4};
                layout.RowStyles.Add(new RowStyle(SizeType.AutoSize));layout.RowStyles.Add(new RowStyle(SizeType.Percent,100));
                layout.RowStyles.Add(new RowStyle(SizeType.AutoSize));layout.RowStyles.Add(new RowStyle(SizeType.AutoSize));
                layout.Controls.Add(new Label{Text="选择已定位的安装，或浏览到 BF2.exe。",AutoSize=true},0,0);
                var installed=new ListBox{Dock=DockStyle.Fill,HorizontalScrollbar=true,IntegralHeight=false,DisplayMember="Path"};
                installed.Items.AddRange(target.Items.Cast<object>().OfType<GameLocation>().Cast<object>().ToArray());
                layout.Controls.Add(installed,0,1);
                var chosen=new TextBox{Dock=DockStyle.Fill,Text=target.Text};layout.Controls.Add(chosen,0,2);
                var actions=new FlowLayoutPanel{Dock=DockStyle.Fill,AutoSize=true,Margin=Padding.Empty,WrapContents=true};
                var scan=new Button{Text="自动定位",AutoSize=true};var browse=new Button{Text="浏览…",AutoSize=true};
                var select=new Button{Text="选择安装",AutoSize=true};var cancel=new Button{Text="取消",AutoSize=true,DialogResult=DialogResult.Cancel};
                actions.Controls.AddRange(new Control[]{scan,browse,select,cancel});layout.Controls.Add(actions,0,3);
                picker.Controls.Add(layout);picker.AcceptButton=select;picker.CancelButton=cancel;
                bool refreshingCandidates=false;
                bool pathSpecified=!String.IsNullOrWhiteSpace(chosen.Text);
                chosen.TextChanged+=(s,e)=>{
                    if(refreshingCandidates)return;
                    pathSpecified=true;
                    var selected=installed.SelectedItem as GameLocation;
                    if(selected!=null&&!String.Equals(selected.Path,chosen.Text.Trim(),StringComparison.OrdinalIgnoreCase))
                        installed.ClearSelected();
                };
                installed.SelectedIndexChanged+=(s,e)=>{
                    var entry=installed.SelectedItem as GameLocation;
                    if(!refreshingCandidates&&entry!=null){
                        pathSpecified=true;
                        chosen.Text=entry.Path;
                    }
                };
                installed.DoubleClick+=(s,e)=>select.PerformClick();
                scan.Click+=(s,e)=>{
                    scan.Enabled=false;scan.Text=UiLanguage.Translate("正在定位…");
                    var worker=new BackgroundWorker();
                    worker.DoWork+=(sender,args)=>args.Result=GameLocator.Discover();
                    worker.RunWorkerCompleted+=(sender,args)=>{
                        worker.Dispose();if(picker.IsDisposed||picker.Disposing)return;
                        scan.Enabled=true;scan.Text=UiLanguage.Translate("自动定位");
                        if(args.Error!=null){UiLanguage.MessageBox(picker,args.Error.Message,"无法定位游戏",MessageBoxButtons.OK,MessageBoxIcon.Error);return;}
                        var entries=(System.Collections.Generic.List<GameLocation>)args.Result;
                        string path=chosen.Text.Trim();
                        int match=entries.FindIndex(entry=>String.Equals(entry.Path,path,StringComparison.OrdinalIgnoreCase));
                        refreshingCandidates=true;
                        installed.BeginUpdate();
                        try{
                            installed.Items.Clear();installed.Items.AddRange(entries.Cast<object>().ToArray());
                            if(match<0&&!pathSpecified&&path.Length==0&&entries.Count>0){
                                match=0;
                                chosen.Text=entries[0].Path;
                            }
                            installed.SelectedIndex=match;
                        }finally{
                            installed.EndUpdate();
                            refreshingCandidates=false;
                        }
                        if(entries.Count==0)UiLanguage.MessageBox(picker,"自动定位未找到 BF2.exe，可使用浏览选择。","未找到安装",MessageBoxButtons.OK,MessageBoxIcon.Information);
                    };
                    worker.RunWorkerAsync();
                };
                browse.Click+=(s,e)=>{
                    using(var dialog=new OpenFileDialog{Title=UiLanguage.IsEnglish?"Select Battlefield 2 1.5 BF2.exe":"选择战地2 1.5 的 BF2.exe",
                        Filter=UiLanguage.IsEnglish?"Battlefield 2 game file|BF2.exe":"战地2 游戏文件|BF2.exe",CheckFileExists=true})
                        if(UiLanguage.ShowDialog(dialog,picker)==DialogResult.OK)chosen.Text=dialog.FileName;
                };
                select.Click+=(s,e)=>{
                    string path=chosen.Text.Trim();
                    if(!File.Exists(path)||!String.Equals(Path.GetFileName(path),"BF2.exe",StringComparison.OrdinalIgnoreCase)){
                        UiLanguage.MessageBox(picker,"请选择实际存在的 BF2.exe。","需要游戏文件",MessageBoxButtons.OK,MessageBoxIcon.Information);return;
                    }
                    if(ConfirmWorkspaceSwitch(path))picker.DialogResult=DialogResult.OK;
                };
                if(UiLanguage.ShowDialog(picker,this)!=DialogResult.OK)return;
                string next=chosen.Text.Trim();
                if(String.Equals(next,target.Text,StringComparison.OrdinalIgnoreCase)){RefreshWorkspaceDisk();return;}
                workspaceOutcome=null;workspaceRecoveryDraft=null;workspaceReadbackRequired=false;workspaceAiDetails.Visible=false;
                ReturnToWorkspaceEditor();
                target.Text=next;
                location.Text=UiLanguage.Translate("手动选择");
                RefreshState();
            }
        }

        string ChooseStockRestoreDirectory() {
            string initial=String.Empty;
            try{
                if(!String.IsNullOrWhiteSpace(target.Text))initial=Path.GetDirectoryName(target.Text.Trim())??String.Empty;
            }catch(ArgumentException){}
            using(var picker=new Form{Name="restoreDirectoryPicker",Text="选择 BF2 安装目录",StartPosition=FormStartPosition.CenterParent,
                ClientSize=new Size(550,132),MinimumSize=new Size(430,170),MinimizeBox=false,MaximizeBox=false,
                ShowInTaskbar=false,Font=Font,AutoScaleMode=AutoScaleMode.Dpi}){
                var layout=new TableLayoutPanel{Dock=DockStyle.Fill,Padding=new Padding(12),ColumnCount=2,RowCount=3};
                layout.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));
                layout.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
                layout.RowStyles.Add(new RowStyle(SizeType.AutoSize));
                layout.RowStyles.Add(new RowStyle(SizeType.AutoSize));
                layout.RowStyles.Add(new RowStyle(SizeType.Percent,100));
                var label=new Label{Text="安装目录",AutoSize=true};
                layout.Controls.Add(label,0,0);layout.SetColumnSpan(label,2);
                var path=new TextBox{Name="restoreDirectoryPath",AccessibleName="BF2 安装目录",Dock=DockStyle.Fill,Text=initial};
                var browse=new Button{Text="浏览…",AutoSize=true};
                layout.Controls.Add(path,0,1);layout.Controls.Add(browse,1,1);
                var actions=new FlowLayoutPanel{Dock=DockStyle.Fill,FlowDirection=FlowDirection.RightToLeft,WrapContents=false};
                var proceed=new Button{Name="restoreDirectoryContinue",Text="继续",AutoSize=true,DialogResult=DialogResult.OK,Enabled=!String.IsNullOrWhiteSpace(initial)};
                var cancel=new Button{Text="取消",AutoSize=true,DialogResult=DialogResult.Cancel};
                actions.Controls.Add(cancel);actions.Controls.Add(proceed);
                layout.Controls.Add(actions,0,2);layout.SetColumnSpan(actions,2);
                picker.Controls.Add(layout);picker.AcceptButton=proceed;picker.CancelButton=cancel;
                path.TextChanged+=(s,e)=>proceed.Enabled=!String.IsNullOrWhiteSpace(path.Text);
                browse.Click+=(s,e)=>{
                    using(var folders=new FolderBrowserDialog{Description=UiLanguage.Translate("选择 BF2 安装目录"),ShowNewFolderButton=false}){
                        var typed=path.Text.Trim();
                        if(Directory.Exists(typed))folders.SelectedPath=typed;
                        if(UiLanguage.ShowDialog(folders,picker)==DialogResult.OK)path.Text=folders.SelectedPath;
                    }
                };
                return UiLanguage.ShowDialog(picker,this)==DialogResult.OK?path.Text.Trim():null;
            }
        }

        bool ConfirmWorkspaceOverwrite(string[] paths) {
            RecordWorkspaceProgress("等待资源覆盖确认",0,0);
            return UiLanguage.MessageBox(this,UiLanguage.Translate("本次会替换或移除下列自定义资源。确认后才会开始写入。")+Environment.NewLine+
                Environment.NewLine+String.Join(Environment.NewLine,paths),"确认覆盖安装资源",MessageBoxButtons.YesNo,
                MessageBoxIcon.Warning,MessageBoxDefaultButton.Button2)==DialogResult.Yes;
        }

        void BeginWorkspaceActivity(string title,string selectedTarget) {
            workspaceReviewOpen=workspaceRepairAudio=workspaceSmokeReview=false;
            workspaceCompletedSteps.Clear();workspaceCurrentStep=null;workspaceOutcome=null;
            workspaceActivityTitle=title;workspaceActivityResult=null;
            workspaceEditor.Visible=false;workspaceReviewPage.Visible=false;
            workspaceActivityPage.Visible=true;workspaceActivityPage.BringToFront();
            SetWorkspaceActivityTarget(selectedTarget);
            workspaceProgress.Visible=true;workspaceProgress.Style=ProgressBarStyle.Marquee;
            workspaceBack.Visible=true;workspaceBack.Enabled=false;
            workspaceFooterStatus.Text=UiLanguage.Translate(title);workspaceFooterDetail.Text=workspaceActivityTarget;
        }

        void SetWorkspaceActivityTarget(string selectedTarget) {
            workspaceActivityTarget=selectedTarget??target.Text;
            RefreshWorkspaceActivityLanguage();
            workspaceFooterDetail.Text=workspaceActivityTarget;
        }

        void RecordWorkspaceProgress(string step,int participant,int total) {
            if(!String.Equals(workspaceCurrentStep,step,StringComparison.Ordinal)){
                if(!String.IsNullOrEmpty(workspaceCurrentStep)&&workspaceCurrentStep!="等待资源覆盖确认"&&!workspaceCompletedSteps.Contains(workspaceCurrentStep))
                    workspaceCompletedSteps.Add(workspaceCurrentStep);
                workspaceCurrentStep=step;
            }
            workspaceActivityParticipant=participant;workspaceActivityTotal=total;
            RefreshWorkspaceActivityLanguage();
            workspaceProgress.Style=total>0?ProgressBarStyle.Continuous:ProgressBarStyle.Marquee;
            if(total>0){workspaceProgress.Maximum=total;workspaceProgress.Value=Math.Min(total,Math.Max(0,participant));}
        }

        void ShowWorkspaceResult(string title,Func<string> message) {
            workspaceOutcome=title;
            workspaceActivityResult=message;
            RefreshWorkspaceActivityLanguage();
            workspaceProgress.Visible=false;
            RefreshWorkspaceFooter();
        }

        void RefreshWorkspaceActivityLanguage() {
            if(workspaceActivityPage==null||!workspaceActivityPage.Visible)return;
            string targetLine=UiLanguage.Translate("目标：")+workspaceActivityTarget;
            if(workspaceActivityResult!=null) {
                workspaceActivityHeading.Text=UiLanguage.Translate(workspaceOutcome);
                workspaceActivityDetail.Text=targetLine+Environment.NewLine+Environment.NewLine+workspaceActivityResult();
                return;
            }
            string heading=UiLanguage.Translate(workspaceCurrentStep??workspaceActivityTitle);
            if(workspaceCurrentStep!=null&&workspaceActivityTotal>0)
                heading+=" ("+workspaceActivityParticipant+" / "+workspaceActivityTotal+")";
            workspaceActivityHeading.Text=heading;workspaceFooterStatus.Text=heading;
            workspaceActivityDetail.Text=workspaceCurrentStep==null?targetLine:
                targetLine+Environment.NewLine+Environment.NewLine+
                String.Join(Environment.NewLine,workspaceCompletedSteps.Select(x=>"✓ "+UiLanguage.Translate(x)))+
                Environment.NewLine+UiLanguage.Translate("进行中：")+heading;
        }

        string WorkspaceObservationText(string text) {
            string pid=processState.Matches.Count>0?String.Join(", ",processState.Matches.Select(p=>p.Id.ToString())):UiLanguage.Translate("未确认");
            return (inspectedPhysicalPath??target.Text)+" · PID "+pid+" · "+DateTime.Now.ToString("HH:mm:ss")+Environment.NewLine+text;
        }
    }
}
