using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Windows.Forms;
namespace BF2Patcher {
    public sealed partial class MainForm : Form {
        FeatureEngine engine;
        readonly bool backgroundTargets;
        long targetReadGeneration;
        bool targetReadBusy,targetReadPending;
        TargetReadRequest queuedTargetRead;
        readonly HostOperationTiming startupTiming;
        bool aiStatusBusy,hudSessionEndPending,hudMonitorClosing,hudMonitorClosed;
        readonly MonitorObservation aiObservation=new MonitorObservation(),hudObservation=new MonitorObservation();
        string monitorProcessIdentity;
        readonly AiAsyncServiceController aiService=new AiAsyncServiceController();
        readonly HudRuntimeMonitorController hudRuntimeMonitor=new HudRuntimeMonitorController();
        readonly Button aiServiceStart=new Button{Text="刷新自动 AI 状态",AutoSize=true};
        readonly Label aiServiceStatus=new Label{AutoSize=true,MaximumSize=new Size(900,0)};
        readonly Timer aiServiceMonitor=new Timer{Interval=1000};
        readonly Button hudMonitorRefresh=new Button{Name="hudMonitorRefresh",Text="读取 HUD 实时状态",AutoSize=true};
        readonly Label hudRuntimeStatus=new Label{Name="hudRuntimeStatus",AutoSize=true,MaximumSize=new Size(900,0),Text="HUD 实时状态尚未读取。"};
        readonly Timer hudRuntimeMonitorTimer=new Timer{Interval=2000};
        Settings settingsDraft=new Settings();
        readonly Button audioRepair=new Button{Name="audioRepair",Text="升级 / 修复音频组件",Width=205,Height=32,Visible=false};
        readonly Button lensEffectsSettings=new Button{Name="lensEffectsSettings",Width=175,Height=32,Visible=false};
        readonly Button quickEquipmentSettings=new Button{Name="quickEquipmentSettings",Text="快捷装备设置…",Width=175,Height=32,Visible=false};

        readonly CheckBox aiAsync=new CheckBox{Name="aiAsync",Text="AI 异步寻路（实验性，下次启动生效）",AutoSize=true};
        readonly CheckBox aiTrajectory=new CheckBox{Name="aiTrajectory",Text="Bot 弹道预测优化（实验）",AutoSize=true};
        readonly CheckBox farBotCollisionPrecision=new CheckBox{Name="farBotCollisionPrecision",Text="远距 Bot 碰撞精度优化（实验）",AutoSize=true};
        readonly Label farBotCollisionHint=new Label{Name="farBotCollisionHint",Text="距本地玩家 50 米及以上、身份已确认的站立 Bot 使用较粗的环境碰撞检测，可能漏掉细障碍。",AutoSize=true,MaximumSize=new Size(520,0),ForeColor=Color.DimGray};

        readonly CheckBox aiAffinity=new CheckBox{Name="aiAffinity",Text="AI\u8fd0\u7b97\u5206\u79bb\uff08\u4e0b\u6b21\u542f\u52a8\u751f\u6548\uff09",AutoSize=true};
        readonly Label aiMonitoringStatus=new Label{Name="aiMonitoringStatus",Text="异步运行记录：随服务自动保存；CPU / 调用栈请使用性能采样。",AutoSize=true,MaximumSize=new Size(520,0),ForeColor=Color.DimGray};
        readonly Label aiBudgetName=new Label{Text="AI更新预算因子",AutoSize=true};
        readonly NumericUpDown aiBudget=new ClickToEditNumericUpDown{Minimum=0.20m,Maximum=0.50m,DecimalPlaces=2,Increment=0.01m,Value=0.30m,Width=76};
        readonly CheckBox aiFollow=new CheckBox{Text="BOT增强跟随",Checked=true,AutoSize=true};
        readonly TableLayoutPanel aiParameterRow=new TableLayoutPanel{AutoSize=true,AutoSizeMode=AutoSizeMode.GrowOnly,ColumnCount=2,RowCount=0,Margin=new Padding(0)};
        readonly Button aiStatus=new Button{Text="读取 AI 实际状态",Width=170,Height=30};
        readonly Button aiPerformance=new Button{Name="aiPerformance",Text="AI 性能采样…",Width=150,Height=30};
        readonly Button smokeNames=new Button{Name="smokeNames",Text="烟雾遮蔽设置…",Width=160,Height=30};
        readonly Button smokeRetry=new Button{Name="smokeRetry",Text="重试烟雾资源",Width=140,Height=30};
        readonly Label smokeResourceStatus=new Label{Name="smokeResourceStatus",AutoSize=true,MaximumSize=new Size(520,0),ForeColor=Color.DimGray};

        int SmokeRow {get{return FeatureUiRows.Index("smoke");}}
        int InfantryVaultRow {get{return FeatureUiRows.Index("infantry-vault");}}
        int InfantrySwimRow {get{return FeatureUiRows.Index("infantry-swim");}}


        bool observedSmokePending;
        const string SmokeUnboundStatus="选择游戏文件后查看烟雾资源状态。";
        string observedSmokeStatus=SmokeUnboundStatus;
        bool smokeObservationBusy;
        long smokeObservationGeneration;
        Func<string,string,string,bool,string> smokeResourceApply=null;
        readonly ComboBox target=new ClickToEditComboBox{Dock=DockStyle.Fill,DropDownStyle=ComboBoxStyle.DropDown};
        // Canonical rows retain stable indices for all existing draft/settings code.
        readonly FlowLayoutPanel parameterPanel=new FlowLayoutPanel();
        readonly ToolTip uiToolTip=new ToolTip();
        readonly Label state=new Label(), identity=new Label(), location=new Label();
        readonly Label running=new Label{AutoSize=true,Padding=new Padding(0,7,0,0)};
        readonly Button fullscreenError=new Button{Text="错误诊断",Width=110,Height=32};
        FullscreenErrorForm fullscreenErrorForm;
        readonly Button runtimeDiagnostics=new Button{Name="runtimeDiagnostics",Text="BF2状态监测",Width=150,Height=32};
        RuntimeDiagnosticsDialog runtimeDiagnosticsDialog;
        int diagnosticWindowsClosing;
        readonly Button terminate=new Button{Text="强行终止进程",Width=140,Height=32};
        bool pythonManagementOpen;
        readonly Timer processTimer=new Timer{Interval=1000};
        GameProcessState processState=new GameProcessState();
        bool processKnown,targetExists,terminatingGame;
        int otherPendingCount;
        bool otherChoicesCompatible,applyUpgrade,observedLayoutPending,applyAudioEnabled,applyAvailable,repairAvailable;
#if VERIFICATION
        Func<string,GameProcessState> processFixture;
        Action<string,IEnumerable<GameProcessEntry>> terminateFixture=null;
        int verificationSmokeReads;
        Func<string,string,string,bool,SmokeObservationResult> smokeObservationFixture;
#endif
        readonly TextBox details=new TextBox();
        readonly Label audioHardwareWarning=new Label{Name="audioHardwareWarning",Text=AudioEnhancementReadiness.Windows7Warning,
            AutoSize=true,ForeColor=Color.Red,Visible=false,MaximumSize=new Size(340,0),Margin=new Padding(3,3,3,6)};
        readonly Button weaponActionsParameters=new Button{Text="配置武器动作…",Width=175,Height=32};
        readonly Button weaponActionsHelp=new Button{Name="weaponActionsHelp",Text="武器动作说明",Width=108,Height=32};
        readonly Button weaponActionsTemplate=new Button{Name="weaponActionsTemplate",Text="空白 INI 模板",Width=118,Height=32};
        readonly NumericUpDown threshold=new ClickToEditNumericUpDown{Minimum=50,Maximum=1000,Increment=10,Value=Settings.DefaultThresholdMs,Width=90};
        readonly Label slideDurationName=new Label{Text="滑铲时间（s）",AutoSize=true,Padding=new Padding(0,5,0,0)};
        readonly NumericUpDown slideDuration=new ClickToEditNumericUpDown{Minimum=1,Maximum=60,DecimalPlaces=1,Increment=0.1m,Value=1.2m,Width=64};
        readonly Label slideSpeedName=new Label{Text="速度（×）",AutoSize=true,Padding=new Padding(6,5,0,0)};
        readonly NumericUpDown slideSpeed=new ClickToEditNumericUpDown{Minimum=1,Maximum=6,DecimalPlaces=2,Increment=0.05m,Value=2.2m,Width=66};
        readonly Label slideFovName=new Label{Text="FOV（%）",AutoSize=true,Padding=new Padding(6,5,0,0)};
        readonly NumericUpDown slideFov=new ClickToEditNumericUpDown{Minimum=0,Maximum=50,Increment=5,Value=30,Width=62};
        readonly Label slideCameraName=new Label{Text="视角高度",AutoSize=true,Padding=new Padding(6,5,0,0)};
        readonly NumericUpDown slideCamera=new ClickToEditNumericUpDown{Minimum=0,Maximum=1,DecimalPlaces=2,Increment=0.05m,Value=0.30m,Width=66};
        readonly Label slideImpactName=new Label{Text="伤害速度阈值（m/s）",AutoSize=true,Padding=new Padding(6,5,0,0)};
        readonly NumericUpDown slideImpact=new ClickToEditNumericUpDown{Minimum=7,Maximum=50,Increment=1,Value=20,Width=62};
        readonly Label sharedTriggerName=new Label{Text="触发速度（m/s）",AutoSize=true,Padding=new Padding(0,5,0,0)};
        readonly NumericUpDown sharedTrigger=new ClickToEditNumericUpDown{Minimum=1,Maximum=20,DecimalPlaces=1,Increment=0.1m,Value=5,Width=65};
        readonly TableLayoutPanel commonMovementRow=new TableLayoutPanel{AutoSize=true,AutoSizeMode=AutoSizeMode.GrowOnly,ColumnCount=2,RowCount=0,Margin=new Padding(0)};
        readonly TableLayoutPanel slideParameterRow=new TableLayoutPanel{AutoSize=true,AutoSizeMode=AutoSizeMode.GrowOnly,ColumnCount=2,RowCount=0,Margin=new Padding(0)};
        readonly TableLayoutPanel swimParameterRow=new TableLayoutPanel{AutoSize=true,AutoSizeMode=AutoSizeMode.GrowOnly,ColumnCount=2,RowCount=0,Margin=new Padding(0)};
        readonly Label swimStaminaDurationName=new Label{Text="满体力耗尽时间（秒）",AutoSize=true};
        readonly NumericUpDown swimStaminaDuration=new ClickToEditNumericUpDown{Name="swimStaminaDurationSeconds",Minimum=1,Maximum=120,Increment=1,Value=15,Width=66};
        readonly Label healthDelayName=new Label{Text="回血等待（s）",AutoSize=true,Padding=new Padding(0,5,0,0)};
        readonly NumericUpDown healthDelay=new ClickToEditNumericUpDown{Minimum=0,Maximum=30,DecimalPlaces=1,Increment=0.5m,Value=5,Width=66};
        readonly Label healthSegmentName=new Label{Text="每25%回血时间（s）",AutoSize=true,Padding=new Padding(6,5,0,0)};
        readonly NumericUpDown healthSegment=new ClickToEditNumericUpDown{Minimum=0.10m,Maximum=5,DecimalPlaces=2,Increment=0.10m,Value=0.80m,Width=66};
        readonly CheckBox healthKillSkipDelay=new CheckBox{Name="healthKillSkipDelay",Text="击杀后跳过回血等待（仅本地玩家）",AutoSize=true};

        readonly Label gestureSummary=new Label{AutoSize=true,Margin=new Padding(4,7,3,3)};
        InstallationBinding gestureSummaryBinding;
        readonly Button gestureParameters=new Button{Text="设置手势过渡与位置…",Width=185,Height=28};
        readonly Button crawlParameters=new Button{Name="crawlParameters",Text="设置匍匐栏位…",Width=185,Height=28};
        readonly Label customKitRuleHint=new Label{Name="customKitRuleHint",AutoSize=true,MaximumSize=new Size(310,0),Margin=new Padding(3,5,3,8)};readonly Button customKitLayout=new Button{Name="customKitLayout",Text="界面编辑…",Width=150,Height=28};readonly Button customKitEquipmentRules=new Button{Name="customKitEquipmentRules",Text="装备条件…",Width=150,Height=28};readonly Button customKitPythonRules=new Button{Name="customKitPythonRules",Text="Python 规则…",Width=150,Height=28};readonly Button customKitParameters=new Button{Name="customKitParameters",Text="装备 / Bot 参数…",Width=150,Height=28};
        readonly Button jetpackParameters=new Button{Text="设置喷气背包参数…",Width=185,Height=28};
        readonly Button diveParameters=new Button{Text="设置飞扑参数…",Width=155,Height=28};
        readonly Button vaultParameters=new Button{Name="vaultParameters",Text="设置翻越参数…",Width=155,Height=28};
        readonly Label parameterName=new Label{AutoSize=true,Padding=new Padding(0,5,0,0)}, parameterHint=new Label{AutoSize=true,Padding=new Padding(4,5,0,0)};
        readonly Button defaults=new Button{Text="恢复默认值",Width=115,Height=30};
        readonly Button apply=new Button{Text="确认并应用",Width=225,Height=36};
        readonly Button refresh=new Button{Text="重读 / 重置选择",Width=145,Height=36};
        bool applyInProgress,closeAfterApply;

        
        readonly Button dropParameters=new Button{Text="设置装备掉落参数…",Width=180,Height=32};
        readonly Button restoreStock=new Button{Name="restoreStock",Text="恢复内置原版",Width=150,Height=32};
        readonly Button restoreOtherDirectory=new Button{Name="restoreOtherDirectory",Text="从其他目录恢复…",Width=150,Height=32};
        

        readonly FeatureUiRow[] uiRows=FeatureUiRows.All;
        readonly string[] categories=FeatureUiRows.All.Select(x=>x.Name).ToArray();
        readonly string[][] choices=FeatureUiRows.All.Select(x=>x.Choices).ToArray();

        FeatureInspection inspection;
        bool syncing=true;
        string inspectedPath,inspectedPhysicalPath;
        public MainForm(FeatureEngine engine,string initialPath):this(engine,initialPath,null){}
        internal MainForm(string initialPath,HostOperationTiming timing=null):this(null,initialPath,timing??new HostOperationTiming("startup")){}
        MainForm(FeatureEngine engine,string initialPath,HostOperationTiming timing) {
            if(engine!=null)FeatureUiRows.Validate(engine.Catalog.Modules.Select(x=>x.Id));
            startupTiming=timing;
            backgroundTargets=timing!=null;
            this.engine=engine;Text=WorkspaceWindowTitle();
            Font=new Font("Microsoft YaHei UI",10);
            AutoScaleDimensions=new SizeF(96,96);AutoScaleMode=AutoScaleMode.Dpi;
            Size=new Size(1280,720);MinimumSize=new Size(900,560);StartPosition=FormStartPosition.CenterScreen;
            BackColor=WorkspacePaperColor;
            using(var iconStream=System.Reflection.Assembly.GetExecutingAssembly().GetManifestResourceStream("app.ico"))
                if(iconStream!=null)using(var appIcon=new Icon(iconStream))Icon=(Icon)appIcon.Clone();
            Disposed+=(s,e)=>{target.Dispose();uiToolTip.Dispose();};
            var detailsArea=new TableLayoutPanel{Name="featureDetailsArea",Dock=DockStyle.Fill,ColumnCount=1,RowCount=5,Margin=new Padding(0),BackColor=Color.White};
            detailsArea.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));
            detailsArea.RowStyles.Add(new RowStyle(SizeType.AutoSize));detailsArea.RowStyles.Add(new RowStyle(SizeType.Percent,100));detailsArea.RowStyles.Add(new RowStyle(SizeType.AutoSize));
            detailsArea.RowStyles.Add(new RowStyle(SizeType.AutoSize));
            detailsArea.Controls.Add(audioHardwareWarning,0,0);
            details.Multiline=true;details.ReadOnly=true;details.Dock=DockStyle.Fill;details.BackColor=Color.White;details.ScrollBars=ScrollBars.Vertical;detailsArea.Controls.Add(details,0,1);
            detailsArea.Controls.Add(workspacePythonRefresh,0,2);
            detailsArea.Controls.Add(lensEffectsSettings,0,3);
            detailsArea.RowStyles.Add(new RowStyle(SizeType.AutoSize));
            detailsArea.Controls.Add(quickEquipmentSettings,0,4);
            lensEffectsSettings.Click+=(s,e)=>ShowLensEffectsParameters(WorkspaceLensFeatureAt(WorkspaceSelectedCatalogRow));
            quickEquipmentSettings.Click+=(s,e)=>ShowQuickEquipmentParameters(null);
            workspacePythonRefresh.Click+=(s,e)=>RequestWorkspacePythonStatus(true);
            detailsArea.SizeChanged+=(s,e)=>{audioHardwareWarning.MaximumSize=new Size(Math.Max(120,detailsArea.ClientSize.Width-audioHardwareWarning.Margin.Horizontal),0);};
            var parameters=parameterPanel;
            parameters.Dock=DockStyle.Fill;parameters.AutoScroll=true;parameters.FlowDirection=FlowDirection.LeftToRight;parameters.RightToLeft=RightToLeft.No;parameters.WrapContents=true;
            parameters.Controls.Add(weaponActionsParameters);parameters.SetFlowBreak(weaponActionsParameters,true);
            parameters.Controls.Add(weaponActionsHelp);parameters.Controls.Add(weaponActionsTemplate);
            weaponActionsParameters.Click+=(sender,args)=>ShowWeaponActionsParameters(null);
            weaponActionsHelp.Click+=(sender,args)=>{using(var view=new TutorialForm())UiLanguage.ShowDialog(view,this);};
            weaponActionsTemplate.Click+=(sender,args)=>{using(var view=TutorialForm.CreateBlankTemplate())UiLanguage.ShowDialog(view,this);};
            parameters.Controls.Add(audioRepair);parameters.SetFlowBreak(audioRepair,true);
            audioRepair.Click+=(sender,args)=>OpenWorkspaceReview(true);
            aiParameterRow.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));aiParameterRow.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
            AddMovementParameter(aiParameterRow,aiBudgetName,aiBudget);aiParameterRow.RowCount++;aiParameterRow.RowStyles.Add(new RowStyle(SizeType.AutoSize));aiParameterRow.Controls.Add(aiFollow,0,1);aiParameterRow.SetColumnSpan(aiFollow,2);
            foreach(var option in new[]{aiAffinity,aiAsync,aiTrajectory,farBotCollisionPrecision}){int row=aiParameterRow.RowCount++;aiParameterRow.RowStyles.Add(new RowStyle(SizeType.AutoSize));aiParameterRow.Controls.Add(option,0,row);aiParameterRow.SetColumnSpan(option,2);}
            int farHintRow=aiParameterRow.RowCount++;aiParameterRow.RowStyles.Add(new RowStyle(SizeType.AutoSize));aiParameterRow.Controls.Add(farBotCollisionHint,0,farHintRow);aiParameterRow.SetColumnSpan(farBotCollisionHint,2);
            parameters.SizeChanged+=(s,e)=>farBotCollisionHint.MaximumSize=new Size(Math.Max(120,Math.Min(520,parameters.ClientSize.Width-12)),0);
            int monitorRow=aiParameterRow.RowCount++;aiParameterRow.RowStyles.Add(new RowStyle(SizeType.AutoSize));aiParameterRow.Controls.Add(aiMonitoringStatus,0,monitorRow);aiParameterRow.SetColumnSpan(aiMonitoringStatus,2);
            parameters.Controls.Add(aiParameterRow);parameters.SetFlowBreak(aiParameterRow,true);
            aiBudget.ValueChanged+=(s,e)=>{if(!syncing){decimal value=Decimal.Round(aiBudget.Value,2,MidpointRounding.AwayFromZero);if(aiBudget.Value!=value){syncing=true;aiBudget.Value=value;syncing=false;}settingsDraft.AiBudgetFactorPermille=(int)(value*1000m);UpdateApply();}};
            aiFollow.CheckedChanged+=(s,e)=>{if(!syncing){settingsDraft.AiFollowEnabled=aiFollow.Checked;UpdateApply();}};
            aiAffinity.CheckedChanged+=(s,e)=>{if(!syncing){SetAiComputeModeDraft("bot-affinity",aiAffinity.Checked);UpdateActions();}};
            aiAsync.CheckedChanged+=(s,e)=>{if(!syncing){SetAiComputeModeDraft("ai-async",aiAsync.Checked);UpdateActions();}};
            aiTrajectory.CheckedChanged+=(s,e)=>{if(!syncing){settingsDraft.AiTrajectoryEnabled=aiTrajectory.Checked;UpdateApply();}};
            farBotCollisionPrecision.CheckedChanged+=(s,e)=>{if(!syncing){settingsDraft.FarBotCollisionPrecisionEnabled=farBotCollisionPrecision.Checked;UpdateApply();}};
            parameters.Controls.Add(smokeNames);parameters.Controls.Add(smokeRetry);parameters.Controls.Add(smokeResourceStatus);parameters.SetFlowBreak(smokeResourceStatus,true);parameters.Controls.Add(dropParameters);
            aiPerformance.Click+=(s,e)=>{using(var dialog=new AiPerformanceDialog(target.Text))UiLanguage.ShowDialog(dialog,this);};
            smokeNames.Click+=(s,e)=>{if(!Ready)return;try{string appliedMod=inspection.Config.SmokeEnabled?inspection.Config.SmokeTargetMod:null;using(var dialog=new SmokeNamesDialog(target.Text,settingsDraft.SmokeTargetMod,settingsDraft.SmokeUserNames,settingsDraft.SmokeEnabled,appliedMod,settingsDraft.SmokeMeshRadiusMeters,settingsDraft.SmokeStartDelayMs,settingsDraft.SmokeEndLeadMs,settingsDraft.SmokeMinLifetimeMs,settingsDraft.SmokeMinAxisMm)){if(UiLanguage.ShowDialog(dialog,this)==DialogResult.OK){settingsDraft.SmokeEnabled=dialog.ResultEnabled;settingsDraft.SmokeMeshRadiusMeters=dialog.ResultRadius;settingsDraft.SmokeStartDelayMs=dialog.ResultStartDelay;settingsDraft.SmokeEndLeadMs=dialog.ResultEndLead;settingsDraft.SmokeMinLifetimeMs=dialog.ResultMinLifetime;settingsDraft.SmokeMinAxisMm=dialog.ResultMinAxis;settingsDraft.SmokeTargetMod=SmokeResourceService.NormalizeEnabledTarget(settingsDraft.SmokeEnabled,dialog.ResultMod);settingsDraft.SmokeUserNames=dialog.ResultNames;UpdateActions();}}}catch(Exception ex){UiLanguage.MessageBox(this,ex.Message,"无法打开烟雾设置",MessageBoxButtons.OK,MessageBoxIcon.Error);}};
            smokeRetry.Click+=(s,e)=>OpenWorkspaceReview(savedSmoke:true);
            Action refreshAiService=()=>{
                if(IsDisposed||Disposing)return;
                SynchronizeMonitorOwners();
                string selected=MonitorTarget;
                bool requested=AiObservationRequested,applied=AiObservationApplied;
                ReadMonitor(aiObservation,aiServiceStart,aiServiceStatus,
                    request=>aiService.Observe(selected,requested,applied,request),
                    error=>"自动状态读取失败："+error.Message);
            };
            aiServiceStart.Text="刷新自动 AI 状态";
            aiServiceStart.Click+=(s,e)=>refreshAiService();
            aiServiceMonitor.Tick+=(s,e)=>{if(ShowingAiObservation)refreshAiService();};
            Action refreshHudMonitor=()=>{
                if(IsDisposed||Disposing||hudMonitorClosing||hudMonitorClosed)return;
                SynchronizeMonitorOwners();
                string selected=MonitorTarget;int mode=Ready?inspection.Config.HudWidescreenMode:0;
                ReadMonitor(hudObservation,hudMonitorRefresh,hudRuntimeStatus,
                    request=>hudRuntimeMonitor.Observe(selected,mode,HudProductComponentInfo.NativeTemplateProvenanceSHA256),
                    error=>"HUD 实时状态读取失败："+error.GetType().Name+"："+error.Message,EndChangedHudSession);
            };
            hudMonitorRefresh.Click+=(s,e)=>refreshHudMonitor();
            hudRuntimeMonitorTimer.Tick+=(s,e)=>{if(Ready&&inspection.Config.HudWidescreenMode==2)refreshHudMonitor();};
            Disposed+=(s,e)=>{aiServiceMonitor.Dispose();hudRuntimeMonitorTimer.Dispose();};
            dropParameters.Click+=(sender,args)=>{var draft=DraftSettings();using(var dialog=new EquipmentDropParameterDialog(draft)){if(UiLanguage.ShowDialog(dialog,this)==DialogResult.OK){settingsDraft.CopyEquipmentDropParameters(draft);UpdateApply();}}};
            aiStatus.Click+=(s,e)=>ReadAiDetails();
            parameters.Controls.Add(parameterName);
            slideParameterRow.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));slideParameterRow.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
            commonMovementRow.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));commonMovementRow.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
            AddMovementParameter(slideParameterRow,slideDurationName,slideDuration);AddMovementParameter(slideParameterRow,slideSpeedName,slideSpeed);
            AddMovementParameter(slideParameterRow,slideFovName,slideFov);AddMovementParameter(slideParameterRow,slideCameraName,slideCamera);parameters.Controls.Add(slideParameterRow);
            AddMovementParameter(commonMovementRow,sharedTriggerName,sharedTrigger);AddMovementParameter(commonMovementRow,slideImpactName,slideImpact);parameters.Controls.Add(commonMovementRow);
            parameters.SetFlowBreak(slideParameterRow,true);parameters.SetFlowBreak(commonMovementRow,true);
            swimParameterRow.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));swimParameterRow.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
            AddMovementParameter(swimParameterRow,swimStaminaDurationName,swimStaminaDuration);
            parameters.Controls.Add(swimParameterRow);parameters.SetFlowBreak(swimParameterRow,true);
            parameters.Controls.Add(diveParameters);parameters.Controls.Add(healthDelayName);parameters.Controls.Add(healthDelay);parameters.Controls.Add(healthSegmentName);parameters.Controls.Add(healthSegment);parameters.SetFlowBreak(healthSegment,true);parameters.Controls.Add(healthKillSkipDelay);parameters.SetFlowBreak(healthKillSkipDelay,true);parameters.Controls.Add(jetpackParameters);
            parameters.Controls.Add(vaultParameters);
            parameters.Controls.Add(threshold);parameters.Controls.Add(defaults);
            parameters.Controls.Add(parameterHint);
            parameters.Resize+=(s,e)=>{int width=Math.Max(120,parameters.ClientSize.Width-28);parameterHint.MaximumSize=healthKillSkipDelay.MaximumSize=new Size(width,0);slideParameterRow.MinimumSize=commonMovementRow.MinimumSize=swimParameterRow.MinimumSize=aiParameterRow.MinimumSize=new Size(width,0);};
            fullscreenError.Click+=(s,e)=>{try{OpenFullscreenError();}catch(Exception ex){UiLanguage.MessageBox(this,ex.Message,"无法打开全屏报错",MessageBoxButtons.OK,MessageBoxIcon.Error);}};
            runtimeDiagnostics.Click+=(s,e)=>{try{OpenRuntimeDiagnostics();}catch(Exception ex){UiLanguage.MessageBox(this,ex.Message,"无法打开 BF2状态监测",MessageBoxButtons.OK,MessageBoxIcon.Error);}};
            var help=new Button{Text="运行环境 / 故障帮助",Width=170,Height=32};
            help.Click+=(s,e)=>ShowHelp();
            restoreStock.Click+=(s,e)=>RestoreStock(false);
            restoreOtherDirectory.Click+=(s,e)=>RestoreStock(true);
            threshold.ValueChanged+=(s,e)=>{
                if(syncing||Row<0)return;
                SetDraftThreshold(Row,(int)(threshold.Value*(UsesThresholdMultiplier(Row)?100:1)));
                UpdateApply();
            };
            slideDuration.ValueChanged+=(s,e)=>{if(!syncing){settingsDraft.SlideDurationMs=(int)(slideDuration.Value*1000m);UpdateApply();}};
            slideSpeed.ValueChanged+=(s,e)=>{if(!syncing){settingsDraft.SlideSpeedPercent=(int)(slideSpeed.Value*100m);UpdateApply();}};
            slideFov.ValueChanged+=(s,e)=>{if(!syncing){settingsDraft.SlideFovPercent=(int)slideFov.Value;UpdateApply();}};
            slideCamera.ValueChanged+=(s,e)=>{if(!syncing){settingsDraft.SlideCameraHeightPercent=(int)(slideCamera.Value*100m);UpdateApply();}};
            slideImpact.ValueChanged+=(s,e)=>{if(!syncing){settingsDraft.SlideImpactSpeedMps=(int)slideImpact.Value;UpdateApply();}};
            sharedTrigger.ValueChanged+=(s,e)=>{if(!syncing){settingsDraft.SharedTriggerSpeedMilliMps=(int)(sharedTrigger.Value*1000m);UpdateApply();}};
            swimStaminaDuration.ValueChanged+=(s,e)=>{if(!syncing){settingsDraft.SwimStaminaDurationSeconds=(int)swimStaminaDuration.Value;UpdateApply();}};
            healthDelay.ValueChanged+=(s,e)=>{if(!syncing){settingsDraft.HealthRegenDelayMs=(int)(healthDelay.Value*1000m);UpdateApply();}};
            healthSegment.ValueChanged+=(s,e)=>{if(!syncing){settingsDraft.HealthRegenSegmentMs=(int)(healthSegment.Value*1000m);UpdateApply();}};
            healthKillSkipDelay.CheckedChanged+=(s,e)=>{if(!syncing){settingsDraft.HealthRegenKillSkipDelayEnabled=healthKillSkipDelay.Checked;UpdateApply();}};
            diveParameters.Click+=(s,e)=>{if(!Ready||Row!=FeatureUiRows.Index("prone-dive"))return;using(var dialog=new DiveParameterDialog(settingsDraft.Clone())){if(UiLanguage.ShowDialog(dialog,this)==DialogResult.OK){dialog.CopyTo(settingsDraft);UpdateApply();}}};
            vaultParameters.Click+=(s,e)=>{
                if(!Ready||applyInProgress||Row!=InfantryVaultRow)return;
                using(var dialog=new VaultParameterDialog(settingsDraft.Clone())){
                    if(UiLanguage.ShowDialog(dialog,this)!=DialogResult.OK)return;
                    settingsDraft.CopyVaultParameters(dialog.Result);
                    UpdateApply();
                }
            };
            jetpackParameters.Click+=(s,e)=>{if(!Ready||Row!=FeatureUiRows.Index("jetpack"))return;using(var dialog=new JetpackParameterDialog(settingsDraft.Clone())){if(UiLanguage.ShowDialog(dialog,this)==DialogResult.OK){dialog.CopyTo(settingsDraft);UpdateApply();}}};
            parameters.Controls.Add(gestureParameters);parameters.Controls.Add(gestureSummary);gestureParameters.Click+=(sender,e)=>{using(var dialog=new GestureParameterDialog(settingsDraft.RadialGestureEnterPercent,settingsDraft.RadialGestureExitPercent,settingsDraft.RadialGestureOffsetXMm,settingsDraft.RadialGestureOffsetYMm,settingsDraft.RadialGestureOffsetZMm,inspection.Snapshot.Binding)){if(UiLanguage.ShowDialog(dialog,this)==DialogResult.OK){settingsDraft.RadialGestureEnterPercent=dialog.EnterPercent;settingsDraft.RadialGestureExitPercent=dialog.ExitPercent;settingsDraft.RadialGestureOffsetXMm=dialog.XMm;settingsDraft.RadialGestureOffsetYMm=dialog.YMm;settingsDraft.RadialGestureOffsetZMm=dialog.ZMm;UpdateApply();}}gestureSummaryBinding=null;UpdateActions();};
            parameters.Controls.Add(crawlParameters);crawlParameters.Click+=(sender,e)=>{using(var dialog=new CrawlParameterDialog(settingsDraft.Clone())){if(UiLanguage.ShowDialog(dialog,this)==DialogResult.OK){dialog.CopyTo(settingsDraft);UpdateApply();}}};
            parameters.Controls.Add(customKitParameters);customKitParameters.Click+=(sender,e)=>{if(!Ready||Row!=FeatureUiRows.Index("custom-kit"))return;using(var dialog=new CustomKitParameterDialog(settingsDraft.Clone()){GameExecutablePath=target.Text}){if(UiLanguage.ShowDialog(dialog,this)==DialogResult.OK){dialog.CopyTo(settingsDraft);UpdateApply();}}};
            parameters.Controls.Add(customKitLayout);customKitLayout.Click+=(sender,e)=>{if(!Ready||Row!=FeatureUiRows.Index("custom-kit"))return;var value=DraftSettings();if(CustomKitParameterDialog.EditLayout(this,value,target.Text)){settingsDraft.CopyCustomKitParameters(value);UpdateApply();}};
            parameters.Controls.Add(customKitEquipmentRules);customKitEquipmentRules.Click+=(sender,e)=>{if(!Ready||Row!=FeatureUiRows.Index("custom-kit"))return;using(var dialog=new CustomKitUnlockDialog(settingsDraft.Clone()){GameExecutablePath=target.Text}){if(UiLanguage.ShowDialog(dialog,this)==DialogResult.OK){dialog.CopyTo(settingsDraft);UpdateApply();}}};
            parameters.Controls.Add(customKitPythonRules);parameters.SetFlowBreak(customKitPythonRules,true);parameters.Controls.Add(customKitRuleHint);parameters.SetFlowBreak(customKitRuleHint,true);parameters.SizeChanged+=(s,e)=>customKitRuleHint.MaximumSize=new Size(Math.Max(120,parameters.ClientSize.Width-12),0);
            customKitPythonRules.Click+=(sender,e)=>{if(!Ready||Row!=FeatureUiRows.Index("custom-kit"))return;using(var dialog=new CustomKitPythonRulesDialog(CustomKitUnlockDocument.Read(settingsDraft.CustomKitUnlockRules))){if(UiLanguage.ShowDialog(dialog,this)==DialogResult.OK){settingsDraft.CustomKitUnlockRules=dialog.Result.Write();UpdateApply();}}};
            defaults.Click+=(s,e)=>{
                if(!Ready||Row<0)return;
                if(Row==WeaponActionsRow){var value=DraftSettings();WeaponActionModule.ResetDefaults(value);ApplyWeaponActions(value);return;}
                ResetDraftRow(Row);
                UpdateActions();
            };
            target.TextChanged+=(s,e)=>{if(!syncing)TargetTextChanged();};
            refresh.Text="重读磁盘状态";
            refresh.Click+=(s,e)=>RefreshWorkspaceDisk();
            apply.Click+=(s,e)=>WorkspacePrimaryAction();
            BuildWorkspaceShell(BuildWorkspaceCatalog(detailsArea,parameterPanel),help);
            UiLanguage.Bind(this);
            RefreshLanguageButtons();
            RefreshToolTipLanguage();
            terminate.Click+=(s,e)=>TerminateGame();processTimer.Tick+=(s,e)=>UpdateRuntimeObservations();
            if(backgroundTargets){
                if(!String.IsNullOrEmpty(initialPath))target.Text=initialPath;
                syncing=false;
                ShowTargetLoading("正在初始化修改器并定位游戏文件…");
                PaintEventHandler firstPaint=null;
                firstPaint=(s,e)=>{startupTiming.Record("first-paint",startupTiming.ElapsedMilliseconds);Paint-=firstPaint;};
                Paint+=firstPaint;
                Shown+=(s,e)=>{if(!targetReadPending&&targetReadGeneration==0)Locate(initialPath);};
            }else Locate(initialPath);
            processTimer.Start();
            Shown+=(s,e)=>{
                if(!ShowInTaskbar||Opacity<=0)return;
                var area=Screen.FromControl(this).WorkingArea;
                MinimumSize=new Size(Math.Min(MinimumSize.Width,area.Width),Math.Min(MinimumSize.Height,area.Height));
                Size=new Size(Math.Min(Width,area.Width),Math.Min(Height,area.Height));
                Location=new Point(area.Left+(area.Width-Width)/2,area.Top+(area.Height-Height)/2);
            };
        }
        void SwitchLanguage(bool english) {
            if(UiLanguage.IsEnglish==english)return;
            bool saved=UiLanguage.SetEnglish(english);
            UiLanguage.Refresh(this);
            foreach(Form openForm in Application.OpenForms.Cast<Form>().ToArray())
                if(openForm!=this)UiLanguage.Refresh(openForm);
            Text=WorkspaceWindowTitle();
            RefreshLanguageButtons();
            RefreshToolTipLanguage();
            if(languageTargetState!=null)state.Text=languageTargetState();
            if(languageTargetHelp!=null)state.Tag=languageTargetHelp();
            if(languageProcessState!=null)running.Text=languageProcessState();
            if(inspection!=null&&inspectedPhysicalPath!=null)location.Text=UiLanguage.Translate("实际写入文件：")+inspectedPhysicalPath;
            RefreshWorkspaceLanguage();
            UpdateActions();
            RefreshWorkspaceHeader();
            RefreshWorkspaceFooter();
            RefreshWorkspaceActivityLanguage();
            if(!saved)UiLanguage.MessageBox(this,"无法保存语言选择，下次启动将使用之前保存的语言或默认中文。","语言设置",MessageBoxButtons.OK,MessageBoxIcon.Warning);
        }
        void RefreshToolTipLanguage() {
            string debugHelp=UiLanguage.Translate(WorkspaceDebugHotkeysHelp);
            uiToolTip.SetToolTip(debugHotkeys,debugHelp);
            debugHotkeys.AccessibleDescription=debugHelp;
            uiToolTip.SetToolTip(audioRepair,UiLanguage.Translate("应用当前选择，并以官方 AudioRedux 1.3.0 完整三件替换私有组件。普通应用不会替换兼容的自定义组件。"));
            uiToolTip.SetToolTip(aiMonitoringStatus,UiLanguage.Translate("异步服务自动记录任务计数、运行状态和错误。性能采样单独读取 CPU，可选调用栈；AI 关闭时也能采样。"));
            uiToolTip.SetToolTip(runtimeDiagnostics,UiLanguage.Translate("退出监测 / Alt+Tab 输入诊断；开始后请保持修改器运行。"));
        }
        static string WorkspaceWindowTitle() {
            return UiLanguage.IsEnglish?"BF2OE Native Modifier "+ReleaseInfo.CandidateRevision+" — BF2 Original Engine Enhancer by 思圣生灵灭 & ChatGPT":
                "BF2OE 原生修改器研究测试 "+ReleaseInfo.CandidateRevision+" — BF2 Original Engine Enhancer by 思圣生灵灭 & ChatGPT";
        }
        static void AddMovementParameter(TableLayoutPanel table,Label name,NumericUpDown value) {
            int row=table.RowCount++;table.RowStyles.Add(new RowStyle(SizeType.AutoSize));
            name.Padding=Padding.Empty;name.Margin=new Padding(3,4,10,4);name.Anchor=AnchorStyles.Left;
            value.Margin=new Padding(3,4,3,4);value.Anchor=AnchorStyles.Left;
            table.Controls.Add(name,0,row);table.Controls.Add(value,1,row);
        }
        // ComboBox gets the same row layout; numeric control behavior is unchanged.
        static void AddMovementParameter(TableLayoutPanel table,Label name,ComboBox value) {
            int row=table.RowCount++;table.RowStyles.Add(new RowStyle(SizeType.AutoSize));
            name.Padding=Padding.Empty;name.Margin=new Padding(3,4,10,4);name.Anchor=AnchorStyles.Left;
            value.Margin=new Padding(3,4,3,4);value.Anchor=AnchorStyles.Left;
            table.Controls.Add(name,0,row);table.Controls.Add(value,1,row);
        }
        int Row {get{return Math.Max(-1,WorkspaceSelectedCatalogRow);}}
        int WeaponActionsRow {get{return FeatureUiRows.Index(WeaponActionModule.Key);}}
        int ModernReloadRow {get{return FeatureUiRows.Index("modern-reload");}}
        int CrawlRow {get{return FeatureUiRows.Index("crawl");}}
        int AdsFovTimingRow {get{return FeatureUiRows.Index("ads-fov-timing");}}
        int HandheldAmmoCountingRow {get{return FeatureUiRows.Index("handheld-ammo-counting");}}
        bool IsWeaponActionMember(int row){return WeaponActionModule.Contains(uiRows[row].Key);}
        void ShowWeaponActionsParameters(string capability){
            if(!Ready)return;
            var value=DraftSettings();
            using(var dialog=new WeaponActionsDialog(value)){
                if(capability!=null)dialog.LocateCapability(capability);
                if(UiLanguage.ShowDialog(dialog,this)!=DialogResult.OK)return;
                dialog.CopyTo(value);
                ApplyWeaponActions(value);
            }
        }
        void ApplyWeaponActions(Settings value){
            settingsDraft=value.Clone();
            SettingsRegistry.NormalizeFixedFeatures(settingsDraft);
            UpdateActions();
        }
        internal const string HudWidescreenHelp="宽屏 HUD 默认关闭，可按需开启。开启后使用配套纠正组件，无需按是否使用宽屏 Shader 选择模式。\r\n\r\n调整受支持的标准 HUD 位置，保留游戏与模组的内容、状态和材质；特殊 UV、像素效果及局部裁剪不一定受支持。运行状态显示实际纠正和保留原生的批次。\r\n\r\n应用后重启游戏生效。旧模组的 Shader 挂载可按需手动整理。";
        void SetAiComputeModeDraft(string id,bool enabled){
            SettingsRegistry.SetAiComputeMode(settingsDraft,id,enabled);
            bool wasSyncing=syncing;syncing=true;
            aiAffinity.Checked=settingsDraft.BotAffinity;aiAsync.Checked=settingsDraft.AiAsyncEnabled;
            syncing=wasSyncing;
        }
        int Choice(int row){return uiRows[row].Read(settingsDraft);}
        int Actual(int row){return uiRows[row].Read(inspection.Config);}
        // Complete the row before refreshing controls or computing the review list.
        void ResetDraftRow(int row){
            var defaults=new Settings();
            if(RequestedDefaultRow(row)||row==InfantryVaultRow||row==InfantrySwimRow||row==AdsFovTimingRow){
                int choice=uiRows[row].Read(defaults);
                if(!CompatibleChoice(row,choice))return;
                SetDraftChoice(row,choice);
            }
            switch(uiRows[row].Key){
                case "aim":case "sprint":case "crouch":case "ads-speed":case "ads-mouse":
                    SetDraftThreshold(row,defaults.Threshold(Module(row,0)));break;
                case "modern-reload":SetDraftThreshold(row,defaults.FastReloadReusePercent);break;
                case "ads-fov-timing":settingsDraft.AdsFovDelayPercent=defaults.AdsFovDelayPercent;break;
                case "infantry-vault":settingsDraft.CopyVaultParameters(defaults);break;
                case "infantry-swim":settingsDraft.SwimStaminaDurationSeconds=defaults.SwimStaminaDurationSeconds;break;
                case "lens-magnification-prototype":settingsDraft.CopyLensMagnificationParameters(defaults);break;
                case "custom-kit":settingsDraft.CopyCustomKitParameters(defaults);break;
                case "crawl":settingsDraft.CopyCrawlParameters(defaults);break;
                case "real-equipment-drop":settingsDraft.CopyEquipmentDropParameters(defaults);break;
                case "ai-enhancement":settingsDraft.ResetParameters(Settings.AiParameters);break;
                case "radial-gestures":settingsDraft.ResetParameters(Settings.GestureParameters);break;
                case "slide":settingsDraft.ResetParameters(Settings.SlideParameters);break;
                case "prone-dive":settingsDraft.ResetParameters(Settings.DiveParameters);break;
                case "health-regen":settingsDraft.ResetParameters(Settings.HealthParameters);break;
                case "jetpack":settingsDraft.ResetParameters(Settings.JetpackParameters);break;
            }
        }
        bool UsesThresholdMultiplier(int row){
            if(row<0)return false;
            string key=uiRows[row].Key;
            return key=="ads-speed"||key=="ads-mouse"||key=="modern-reload";
        }
        int DraftThreshold(int row){return row==AdsFovTimingRow?settingsDraft.AdsFovDelayPercent:settingsDraft.Threshold(Module(row,0));}
        void SetDraftThreshold(int row,int value){
            switch(uiRows[row].Key){
                case "aim":settingsDraft.AimMs=value;break;
                case "sprint":settingsDraft.SprintMs=value;break;
                case "crouch":settingsDraft.CrouchMs=value;break;
                case "ads-speed":settingsDraft.AdsPercent=value;break;
                case "quick-grenade":settingsDraft.GrenadeMs=value;break;
                case "quick-fast":settingsDraft.QuickFastPercent=value;break;
                case "melee-fast":settingsDraft.MeleeFastPercent=value;break;
                case "hold-reload-idle":settingsDraft.InspectMs=value;break;
                case "ads-mouse":settingsDraft.AdsMousePercent=value;break;
                case "modern-reload":settingsDraft.FastReloadReusePercent=value;break;
                case "ads-fov-timing":settingsDraft.AdsFovDelayPercent=value;break;
            }
        }
        void SetDraftChoice(int row,int choice){
            if(row<0||row>=uiRows.Length||choice<0||choice>=choices[row].Length||SettingsRegistry.IsFixedFeature(uiRows[row].Key))return;
            string key=uiRows[row].Key;
            switch(key){
                case "aim":settingsDraft.AimMode=choice;break;
                case "sprint":settingsDraft.SprintMode=choice;break;
                case "crouch":settingsDraft.CrouchMode=choice;break;
                case "mouse-fix":settingsDraft.MouseFix=choice;break;
                case "large-address":settingsDraft.LargeAddressAware=choice==1;break;
                case "direction":settingsDraft.DirectionMode=choice;break;
                case "infinite-sprint-stamina":settingsDraft.InfiniteSprintStamina=choice==1;break;
                case "ads-speed":settingsDraft.AdsMode=choice;break;
                case "prone-reload":settingsDraft.ProneReload=choice==1;break;
                case "direct-switch":settingsDraft.DirectSwitch=choice==1;break;
                case "two-weapon":settingsDraft.TwoWeapon=choice==1;break;
                case "quick-grenade":settingsDraft.QuickGrenade=choice==1;settingsDraft.GrenadeReturn=settingsDraft.QuickFast=choice==1;break;
                case "quick-melee":settingsDraft.QuickMelee=choice==1;settingsDraft.MeleeFast=choice==1;break;
                case "quick-fast":settingsDraft.QuickFast=choice==1;break;
                case "melee-fast":settingsDraft.MeleeFast=choice==1;break;
                case "hold-reload-idle":settingsDraft.HoldReloadIdle=choice==1;break;
                case "handheld-ammo-counting":settingsDraft.HandheldAmmoCountingMode=choice;break;
                case "weapon-actions":if(choice==1){ShowWeaponActionsParameters(null);return;}WeaponActionModule.SetAll(settingsDraft,choice==2);break;
                case "fine-rpm":settingsDraft.FineRpm=choice==1;break;
                case "vehicle-ai-spawn":settingsDraft.VehicleAiSpawn=choice==1;break;
                case "ai-commander":settingsDraft.AiCommanderFix=choice==1;break;
                case "weapon-unlock":settingsDraft.WeaponUnlock=choice==1;break;
                case "aim-mode-switch":settingsDraft.AimModeSwitch=choice==1;break;
                case "ads-mouse":settingsDraft.AdsMouseMode=choice;break;
                case "slide":settingsDraft.SlideEnabled=choice==1;break;
                case "prone-dive":settingsDraft.DiveEnabled=choice==1;break;
                case "infantry-vault":settingsDraft.InfantryVaultEnabled=choice==1;break;
                case "infantry-swim":settingsDraft.InfantrySwimEnabled=choice==1;break;
                case "health-regen":settingsDraft.HealthRegenMode=choice;break;
                case "jetpack":settingsDraft.JetpackEnabled=choice==1;break;
                case "bot-affinity":SetAiComputeModeDraft(key,choice==1);break;
                case "real-equipment-drop":settingsDraft.RealEquipmentDropEnabled=choice==1;break;
                case "ads-reload":settingsDraft.AdsReloadEnabled=choice==1;break;
                case "fire-ads":settingsDraft.FireAdsEnabled=choice==1;break;
                case "weapon-multi-zoom":settingsDraft.WeaponMultiZoomEnabled=choice==1;break;
                case "crawl":settingsDraft.CrawlEnabled=choice==1;break;
                case "radial-gestures":settingsDraft.RadialGesturesEnabled=choice==1;break;
                case "custom-kit":settingsDraft.CustomKitEnabled=choice==1;break;
                case "equipment-lifecycle":settingsDraft.EquipmentLifecycleEnabled=choice==1;break;
                case "fullscreen-native-error":settingsDraft.SetFullscreenErrorHandling(choice==1);break;
                case "modern-reload":settingsDraft.ModernReload=choice==1;break;
                case "ads-fov-timing":settingsDraft.AdsFovTimingEnabled=choice==1;break;
                case "first-person-transition":settingsDraft.FirstPersonTransitionEnabled=choice==1;break;
                case "missing-texture-fallback":settingsDraft.SetFullscreenErrorHandling(choice==1);break;
                case "lens-magnification-prototype":settingsDraft.LensMagnificationPrototypeEnabled=choice==1;break;
                case "ai-enhancement":settingsDraft.AiEnhancementEnabled=choice==1;break;
                case "audio-enhancement":if(choice==1&&!AudioEnhancementReadiness.CanSelectOn)return;settingsDraft.AudioEnhancementEnabled=choice==1;break;
                case "mcx-chamber":settingsDraft.McxChamberEnabled=choice==1;break;
                case "dynamic-crosshair":settingsDraft.DynamicCrosshairEnabled=choice==1;break;
                case "force-recoil-return":settingsDraft.ForceRecoilReturnEnabled=choice==1;break;
                case "sprint-fire":settingsDraft.SprintFireEnabled=choice==1;break;
                case "jump-fire":settingsDraft.JumpFireEnabled=choice==1;break;
                case "persistent-weapon-crosshair":settingsDraft.PersistentWeaponCrosshairEnabled=choice==1;break;
                case "hud-widescreen":settingsDraft.HudWidescreenMode=HudBackendResources.DraftMode(choice);break;
                case "smoke":settingsDraft.SmokeEnabled=choice==1;settingsDraft.SmokeTargetMod=SmokeResourceService.NormalizeEnabledTarget(settingsDraft.SmokeEnabled,settingsDraft.SmokeTargetMod);break;
                case "generic-holster":settingsDraft.GenericHolsterEnabled=choice==1;break;
            }
        }
        string Module(int row,int choice){return uiRows[row].Modules[choice];}
        bool Ready {get{return !pythonManagementOpen&&inspection!=null&&inspection.Supported&&target.Text==inspectedPath;}}
        internal long TargetReadGeneration {get{return targetReadGeneration;}}
        sealed class TargetReadRequest {
            internal long Generation;
            internal bool Discover;
            internal string SelectedPath;
            internal HostOperationTiming Timing;
            internal PendingTargetDraft PendingDraft;
        }
        sealed class PendingTargetDraft {
            internal InstallationBinding Binding;
            internal Settings Applied,Draft;
            internal Settings Rebase(FeatureInspection observed){
                if(observed==null||!observed.Supported||observed.Snapshot==null)return null;
                var current=observed.Snapshot.Binding;
                if(!TargetPath.Same(current.Target,Binding.Target)||!current.RootIdentity.Same(Binding.RootIdentity))return null;
                var merged=observed.Config.Clone();
                foreach(var field in SettingsRegistry.Fields){
                    object value=field.Get(Draft);
                    if(!Object.Equals(value,field.Get(Applied))&&field.Accept(value))field.Set(merged,value);
                }
                if(!merged.HasValidVaultHeightRange)merged.CopyVaultHeightRange(Draft);
                if(!merged.HasValidEquipmentDropDurations)merged.CopyEquipmentDropDurations(Draft);
                if(Draft.FullscreenNativeErrorEnabled!=Applied.FullscreenNativeErrorEnabled||
                    Draft.MissingTextureFallbackEnabled!=Applied.MissingTextureFallbackEnabled)
                    merged.SetFullscreenErrorHandling(Draft.FullscreenErrorHandlingEnabled);
                if(Draft.BotAffinity!=Applied.BotAffinity||Draft.AiAsyncEnabled!=Applied.AiAsyncEnabled){
                    merged.BotAffinity=Draft.BotAffinity;
                    merged.AiAsyncEnabled=Draft.AiAsyncEnabled;
                }
                return merged;
            }
        }
        internal sealed class TargetReadResult {
            internal FeatureEngine Engine;
            internal string SelectedPath,PhysicalPath,Version,SmokeStatus;
            internal FeatureInspection Inspection;
            internal Exception Error;
            internal Exception LayoutError;
            internal bool SmokePending,LayoutPending;
            internal ProcessReadResult Process;
            internal List<GameLocation> Locations;
            internal bool ExplicitLocation;
        }
        Func<string> languageTargetState,languageTargetHelp,languageProcessState;
        void TargetTextChanged(){
            languageTargetState=languageTargetHelp=null;
            targetReadGeneration++;
            workspacePythonChange=null;
            queuedTargetRead=null;
            targetReadPending=false;
            if(backgroundTargets)ShowTargetLoading("文件路径已改变，请刷新状态。");
            else{
                inspection=null;
                observedLayoutPending=false;
                observedSmokePending=false;observedSmokeStatus=SmokeUnboundStatus;
                state.Text="文件路径已改变，请刷新状态。";
                UpdateProcess();UpdateActions();
            }
        }
        void Locate(string explicitPath){
            if(applyInProgress||pythonManagementOpen)return;
            if(backgroundTargets){QueueTargetRead(explicitPath,true);return;}
            ShowDiscoveredLocations(GameLocator.Discover(),explicitPath,!String.IsNullOrEmpty(explicitPath));
            RefreshState();
        }
        void ShowDiscoveredLocations(List<GameLocation> found,string selectedPath,bool explicitPath){
            syncing=true;
            target.Items.Clear();target.Items.AddRange(found.Cast<object>().ToArray());
            if(explicitPath){target.Text=selectedPath;location.Text="指定路径";}
            else if(found.Count>0){target.SelectedIndex=0;location.Text=UiLanguage.Translate("定位来源：")+UiLanguage.Translate(found[0].Source)+(found.Count>1?UiLanguage.Translate("；发现多处安装，可下拉选择。"):"");}
            else {target.Text="";location.Text="未找到 BF2.exe。可切换安装，或选择安装目录恢复内置原版。";}
            syncing=false;
        }
        void RefreshState(){ReloadTarget(null);}
        void ReloadTarget(PendingTargetDraft pendingDraft){
            if(applyInProgress||pythonManagementOpen)return;
            if(backgroundTargets){QueueTargetRead(target.Text,false,pendingDraft);return;}
            targetReadGeneration++;
            PublishTargetReadWithDraft(ReadTarget(engine,target.Text,ProcessInspector),pendingDraft);
        }
        void ShowTargetLoading(string message){
            languageTargetState=languageTargetHelp=null;
            inspection=null;
            identity.Text="";
            state.Text=message;state.Tag=null;
            observedLayoutPending=false;
            observedSmokePending=false;observedSmokeStatus=SmokeUnboundStatus;
            PublishProcessObservation(new ProcessReadResult());
            UpdateActions();
        }
        void QueueTargetRead(string selectedPath,bool discover,PendingTargetDraft pendingDraft=null){
            var timing=targetReadGeneration==0&&startupTiming!=null?startupTiming:new HostOperationTiming("target-refresh");
            queuedTargetRead=new TargetReadRequest{Generation=++targetReadGeneration,SelectedPath=selectedPath,Discover=discover,Timing=timing,PendingDraft=pendingDraft};
            targetReadPending=true;
            ShowTargetLoading(discover?"正在定位并检查游戏文件…":"正在读取游戏文件…");
            StartTargetRead();
        }
        void StartTargetRead(){
            if(targetReadBusy||queuedTargetRead==null||IsDisposed||Disposing)return;
            var request=queuedTargetRead;
            queuedTargetRead=null;
            targetReadBusy=true;
            var boundEngine=engine;
            var inspectProcess=ProcessInspector;
            var worker=new BackgroundWorker();
            worker.DoWork+=(sender,args)=>{
                using(request.Timing.EnterWorker()){
                    var reader=boundEngine;
                    if(reader==null)using(HostOperationTiming.Measure("embedded-catalog")){
                        reader=FeatureEngine.Embedded();
                        FeatureUiRows.Validate(reader.Catalog.Modules.Select(x=>x.Id));
                    }
                    List<GameLocation> found=null;
                    if(request.Discover)using(HostOperationTiming.Measure("discovery"))found=GameLocator.Discover();
                    bool explicitLocation=!String.IsNullOrEmpty(request.SelectedPath);
                    string selected=!request.Discover||explicitLocation?request.SelectedPath:found.Count>0?found[0].Path:"";
                    var result=ReadTarget(reader,selected,inspectProcess);
                    result.Locations=found;result.ExplicitLocation=explicitLocation;
                    args.Result=result;
                }
            };
            worker.RunWorkerCompleted+=(sender,args)=>{
                worker.Dispose();
                targetReadBusy=false;
                if(IsDisposed||Disposing)return;
                string outcome="superseded";
                if(request.Generation==targetReadGeneration){
                    long startPublish=request.Timing.ElapsedMilliseconds;
                    targetReadPending=false;
                    if(args.Error!=null){
                        outcome="failed";
                        var readError=args.Error;
                        languageTargetState=()=>UiLanguage.Translate("无法读取：")+UiLanguage.TranslateError(readError.Message);
                        state.Text=languageTargetState();
                        languageTargetHelp=()=>FailureHelp.Describe(readError,"初始化修改器或定位游戏文件",request.SelectedPath);
                        state.Tag=languageTargetHelp();
                        PublishProcessObservation(new ProcessReadResult());
                        UpdateActions();
                    }else{
                        var result=(TargetReadResult)args.Result;
                        using(request.Timing.EnterWorker()){
                            if(result.Locations!=null)using(HostOperationTiming.Measure("publish-target-options"))
                                ShowDiscoveredLocations(result.Locations,result.SelectedPath,result.ExplicitLocation);
                            PublishTargetReadWithDraft(result,request.PendingDraft);
                        }
                        outcome=result.Error!=null?"failed":result.Inspection.Supported?"ready":"unsupported";
                    }
                    request.Timing.Record("ui-publish",request.Timing.ElapsedMilliseconds-startPublish);
                }else if(args.Error==null&&engine==null){
                    // The engine is reusable. The inspection still belongs to the stale request.
                    engine=((TargetReadResult)args.Result).Engine;
                }
                System.Threading.ThreadPool.QueueUserWorkItem(ignored=>request.Timing.Write(outcome));
                StartTargetRead();
            };
            worker.RunWorkerAsync();
        }
        internal static TargetReadResult ReadTarget(FeatureEngine reader,string selectedPath){
            return ReadTarget(reader,selectedPath,GameProcess.Inspect);
        }
        static TargetReadResult ReadTarget(FeatureEngine reader,string selectedPath,Func<string,GameProcessState> inspectProcess){
            var result=new TargetReadResult{Engine=reader,SelectedPath=selectedPath};
            try{
                using(HostOperationTiming.Measure("target-inspection")){
                    result.PhysicalPath=TargetPath.Resolve(selectedPath);
                    var binding=InstallationBinding.FromResolvedTarget(result.PhysicalPath);
                    result.Inspection=reader.InspectBoundFile(binding);
                    result.Version=binding.VersionDescription;
                }
            }catch(Exception ex){result.Error=ex;}
            var actual=result.Inspection;
            result.SmokeStatus=SmokeUnboundStatus;
            if(result.Error==null&&actual!=null&&actual.Supported){
                var config=actual.Config;
                using(HostOperationTiming.Measure("target-smoke-observation"))
                    result.SmokePending=SmokeIndependent.Pending(result.PhysicalPath,config.SmokeTargetMod,config.SmokeUserNames,config.SmokeEnabled,out result.SmokeStatus,config.SmokeMinLifetimeMs,config.SmokeMinAxisMm,config.SmokeMeshRadiusMeters,config.SmokeStartDelayMs,config.SmokeEndLeadMs);
                if(!actual.RequiresRebuild)using(HostOperationTiming.Measure("layout-eligibility")){
                    try{result.LayoutPending=ResourcePlanner.LayoutPending(actual.Snapshot,config);}
                    catch(Exception ex){
                        if(!(ex is IOException||ex is InvalidDataException||ex is ArgumentException))throw;
                        result.LayoutPending=true;result.LayoutError=ex;
                    }
                }
            }
            using(HostOperationTiming.Measure("target-process-observation"))result.Process=ReadProcessObservation(selectedPath,inspectProcess);
            return result;
        }
        internal bool PublishTargetRead(TargetReadResult result){
            return PublishTargetReadWithDraft(result,null);
        }
        bool PublishTargetReadWithDraft(TargetReadResult result,PendingTargetDraft pendingDraft){
            if(IsDisposed||Disposing||!String.Equals(target.Text,result.SelectedPath,StringComparison.Ordinal))return false;
            engine=result.Engine;
            inspectedPath=result.SelectedPath;inspectedPhysicalPath=result.PhysicalPath;
            inspection=result.Error==null?result.Inspection:null;
            identity.Text=result.Version??"";
            state.Tag=null;languageTargetHelp=null;syncing=true;
            if(result.Error==null&&inspection!=null&&inspection.Supported){
                workspaceReadbackRequired=false;
                workspaceRecoveryDraft=null;
            }
            if(inspectedPhysicalPath!=null)location.Text=UiLanguage.Translate("实际写入文件：")+inspectedPhysicalPath;
            if(result.Error!=null){
                languageTargetState=()=>UiLanguage.Translate("无法读取：")+UiLanguage.TranslateError(result.Error.Message);
                state.Text=languageTargetState();
                languageTargetHelp=()=>FailureHelp.Describe(result.Error,"读取游戏文件",result.SelectedPath);
                state.Tag=languageTargetHelp();
            }else{
                var shownInspection=inspection;
                languageTargetState=()=>UiLanguage.Translate(shownInspection.Supported?"可应用：":"无法应用：")+
                    UiLanguage.TranslateError(shownInspection.Message)+(result.LayoutError!=null?UiLanguage.Translate("；资源目录状态未能核对。"):"");
                state.Text=languageTargetState();
                if(!inspection.Supported){
                    languageTargetHelp=()=>UiLanguage.Translate("无法操作：")+UiLanguage.TranslateError(shownInspection.Message)+"\r\n\r\n"+
                        UiLanguage.Translate(FailureHelp.GameHint)+"\r\n"+UiLanguage.Translate("可点击“运行环境 / 故障帮助”查看排查说明。");
                    state.Tag=languageTargetHelp();
                }
                else if(result.LayoutError!=null){
                    languageTargetHelp=()=>FailureHelp.Describe(result.LayoutError,"检查资源目录",result.SelectedPath);
                    state.Tag=languageTargetHelp();
                }
            }
            observedLayoutPending=result.LayoutPending;
            observedSmokePending=result.SmokePending;observedSmokeStatus=result.SmokeStatus;
            using(HostOperationTiming.Measure("populate-draft"))
                LoadTargetDraft(pendingDraft==null?null:pendingDraft.Rebase(inspection));
            syncing=false;
            PublishProcessObservation(result.Process);
            using(HostOperationTiming.Measure("populate-controls"))UpdateActions();
            return true;
        }
        void LoadTargetDraft(Settings retainedDraft){
            settingsDraft=(retainedDraft??(Ready?inspection.Config:new Settings())).Clone();
            SettingsRegistry.NormalizeFixedFeatures(settingsDraft);
            settingsDraft.SetFullscreenErrorHandling(settingsDraft.FullscreenErrorHandlingEnabled);
        }
        bool RequestedDefaultRow(int row){return row>=0&&new[]{"aim","sprint","crouch","mouse-fix","direction","infinite-sprint-stamina","ads-speed","quick-grenade","fine-rpm","vehicle-ai-spawn","ai-commander","weapon-unlock","ads-mouse","slide","prone-dive","health-regen","real-equipment-drop","crawl","radial-gestures","fullscreen-native-error","ai-enhancement","first-person-transition","hold-reload-idle","prone-reload","hud-widescreen","handheld-ammo-counting"}.Contains(uiRows[row].Key);}
        bool CompatibleChoice(int row,int choice){
            if(row==FeatureUiRows.Index("hud-widescreen"))return HudWidescreenReadiness.CanSelectUi(choice);
            return !FeatureUiRows.IsAudio(row)||choice==0||AudioEnhancementReadiness.CanSelectOn;
        }
        string ChoiceBlockReason(int row){return FeatureUiRows.IsAudio(row)?AudioEnhancementReadiness.Windows7Warning:HudWidescreenReadiness.BlockReason;}
        bool AudioResourcesVerifiedForStatus(){
            var snapshot=inspection==null?null:inspection.Snapshot;var audio=snapshot==null?null:snapshot.Audio;
            return audio!=null&&audio.Error==null&&audio.Present==3&&audio.Compatible&&audio.Official;
        }
        string AudioSettingStatus(bool enabled){
            if(!enabled)return "\u5173\u95ed";
            return AudioResourcesVerifiedForStatus()?"\u5f00\u542f\uff08\u5df2\u5e94\u7528\uff1b\u4e0b\u6b21\u542f\u52a8\u751f\u6548\uff09":"\u5f00\u542f\uff08\u8bbe\u7f6e\uff1b\u97f3\u9891\u8d44\u6e90\u5f85\u786e\u8ba4\uff1b\u4e0b\u6b21\u542f\u52a8\u751f\u6548\uff09";
        }
        Color StatusColor(int row){
            if(!Ready)return Color.Black;
            int actual=Actual(row);
            if(!CompatibleChoice(row,actual==0?1:actual))return Color.Red;
            if(FeatureUiRows.IsAudio(row))return actual==1?(AudioResourcesVerifiedForStatus()?Color.Green:Color.DarkGoldenrod):Color.Black;
            if(row==FeatureUiRows.Index("hud-widescreen")&&actual!=0&&inspection.Snapshot!=null&&
                HudBackendResources.Pending(inspection.Snapshot,inspection.Config.HudWidescreenMode))return Color.DarkGoldenrod;
            if(row==FeatureUiRows.Index("fullscreen-native-error")&&inspection.Config.FullscreenNativeErrorEnabled!=inspection.Config.MissingTextureFallbackEnabled)return Color.DarkGoldenrod;
            
            return actual==0?Color.Black:Color.Green;
        }
        bool LensComponentPending(bool forSwim){
            if(!Ready||inspection.Snapshot==null)return false;
            var disk=inspection.Config;
            bool belongsToSwim=!settingsDraft.LensRegionRecognitionEnabled&&
                (settingsDraft.InfantrySwimEnabled||(!disk.LensRegionRecognitionEnabled&&disk.InfantrySwimEnabled));
            return belongsToSwim==forSwim&&ResourcePlanner.LensLayoutPending(inspection.Snapshot,settingsDraft.LensComponentRequired);
        }
        bool Pending(int r){
            if(!Ready)return false;
            string key=uiRows[r].Key;
            var disk=inspection.Config;
            if(key=="hud-widescreen"){
                int mode=HudBackendResources.DraftMode(Choice(r));
                return mode!=disk.HudWidescreenMode||inspection.Snapshot==null||HudBackendResources.Pending(inspection.Snapshot,mode);
            }
            if(key=="missing-texture-fallback")return false;
            if(key==WeaponActionModule.Key)return WeaponActionModule.Keys.Any(k=>Pending(FeatureUiRows.Index(k)));
            if(Choice(r)!=Actual(r))return true;
            switch(key){
                case "infantry-vault":return !settingsDraft.VaultParametersEqual(disk);
                case "infantry-swim":return settingsDraft.SwimStaminaDurationSeconds!=disk.SwimStaminaDurationSeconds||LensComponentPending(true);
                case "fullscreen-native-error":
                    return (Choice(r)==1)!=disk.FullscreenNativeErrorEnabled||(Choice(r)==1)!=disk.MissingTextureFallbackEnabled;
                case "lens-magnification-prototype":return !settingsDraft.LensMagnificationParametersEqual(disk);
                case "ai-enhancement":
                    return !settingsDraft.ParametersEqual(disk,Settings.AiParameters)||
                        ResourcePlanner.AiLayoutPending(inspection.Snapshot,settingsDraft.AiEnhancementEnabled,settingsDraft.AiAsyncEnabled);
                case "smoke":
                    return settingsDraft.SmokeMeshRadiusMeters!=disk.SmokeMeshRadiusMeters||
                        settingsDraft.SmokeStartDelayMs!=disk.SmokeStartDelayMs||
                        settingsDraft.SmokeEndLeadMs!=disk.SmokeEndLeadMs||SmokeDraftChanged()||observedSmokePending;
                case "equipment-lifecycle":return settingsDraft.FirstDeployTriggerMode!=disk.FirstDeployTriggerMode;
                case "generic-holster":return !settingsDraft.GenericHolsterParametersEqual(disk);
                case "aim-mode-switch":return !settingsDraft.DefaultSideParametersEqual(disk);
                case "weapon-multi-zoom":return settingsDraft.WeaponMultiZoomKey!=disk.WeaponMultiZoomKey||settingsDraft.WeaponMultiZoomWheelThreshold!=disk.WeaponMultiZoomWheelThreshold||settingsDraft.WeaponMultiZoomWheelDiscardExcess!=disk.WeaponMultiZoomWheelDiscardExcess||settingsDraft.WeaponMultiZoomWheelStepWaitMs!=disk.WeaponMultiZoomWheelStepWaitMs;
                case "ads-fov-timing":return settingsDraft.AdsFovDelayPercent!=disk.AdsFovDelayPercent;
                case "mcx-chamber":return settingsDraft.ChamberCapacityThreshold!=disk.ChamberCapacityThreshold||
                    settingsDraft.ChamberCapacityMaximum!=disk.ChamberCapacityMaximum;
                case "custom-kit":return !Settings.CustomKitParametersEqual(settingsDraft,disk);
                case "radial-gestures":return !settingsDraft.ParametersEqual(disk,Settings.GestureParameters);
                case "crawl":return !Settings.CrawlParametersEqual(settingsDraft,disk);
                case "ads-reload":return !settingsDraft.AdsReloadParametersEqual(disk);
                case "slide":return !settingsDraft.SlideParametersEqual(disk);
                case "prone-dive":return !settingsDraft.DiveParametersEqual(disk);
                case "health-regen":return !settingsDraft.HealthParametersEqual(disk);
                case "jetpack":return !settingsDraft.JetpackParametersEqual(disk);
                case "real-equipment-drop":return !Settings.EquipmentDropParametersEqual(settingsDraft,disk);
                case "quick-grenade":return settingsDraft.GrenadeMs!=disk.GrenadeMs||Pending(FeatureUiRows.Index("quick-fast"));
                case "quick-melee":return Pending(FeatureUiRows.Index("melee-fast"));
                case "quick-fast":return !settingsDraft.GrenadeFastParametersEqual(disk);
                case "melee-fast":return !settingsDraft.MeleeFastParametersEqual(disk);
                case "aim":case "sprint":case "crouch":case "ads-speed":case "hold-reload-idle":case "ads-mouse":case "modern-reload":
                    return DraftThreshold(r)!=disk.Threshold(Module(r,0));
                default:return false;
            }
        }
        Settings DraftSettings(){
            return settingsDraft.Clone();
        }
        void UpdateApply(){
            if(IsDisposed||Disposing||applyInProgress)return;
            apply.Visible=true; // The primary action remains visible in every main-window state.
            debugHotkeys.Enabled=Ready;
            debugHotkeys.Checked=settingsDraft.DebugHotkeysEnabled;
            int smokeRow=SmokeRow;
            otherPendingCount=0;otherChoicesCompatible=true;bool smokeRowPending=false;
            if(Ready)for(int r=0;r<categories.Length;r++) {
                string rowKey=uiRows[r].Key;
                if(rowKey=="quick-fast"||rowKey=="melee-fast"||IsWeaponActionMember(r))continue;
                bool pending=Pending(r);
                if(r==smokeRow)smokeRowPending=pending;
                else if(pending){otherPendingCount++;if(!CompatibleChoice(r,Choice(r)))otherChoicesCompatible=false;}
            }
            if(Ready&&settingsDraft.DebugHotkeysEnabled!=inspection.Config.DebugHotkeysEnabled)otherPendingCount++;
            if(LensRegionPending)otherPendingCount++;
            if(LensPostProcessPending){
                int lensRow=FeatureUiRows.Index(WorkspaceLensMagnificationKey);
                otherPendingCount++;
                if(!CompatibleChoice(lensRow,Choice(lensRow)))otherChoicesCompatible=false;
            }
            applyUpgrade=Ready&&inspection.RequiresRebuild;
            applyAudioEnabled=Ready&&Choice(FeatureUiRows.Index("audio-enhancement"))==1&&AudioEnhancementReadiness.CanSelectOn;
            UpdateApplySummary(smokeRow,smokeRowPending);
            audioRepair.Visible=!WorkspaceInformationSelected&&Row>=0&&FeatureUiRows.IsAudio(Row);
            UpdateRestoreButtons();
            UpdateSmokeStatus();
            using(HostOperationTiming.Measure("feature-grid"))SyncWorkspaceCatalog();
            RefreshWorkspaceReview();
            RefreshWorkspaceNavigation();
            RefreshWorkspaceFooter();
        }
        void UpdateApplySummary(int smokeRow,bool smokeRowPending){
            int count=otherPendingCount+(smokeRowPending?1:0);
            bool compatible=otherChoicesCompatible&&(!smokeRowPending||CompatibleChoice(smokeRow,Choice(smokeRow)));
            bool applyLayout=Ready&&observedLayoutPending;
            applyAvailable=compatible&&(count>0||applyUpgrade||applyLayout);
            repairAvailable=compatible&&applyAudioEnabled;
            UpdateProcessButtons();
        }
        void UpdateProcessButtons(){
            bool canApply=!applyInProgress&&Ready&&processKnown&&processState.Unknown.Count==0;
            audioRepair.Enabled=canApply&&repairAvailable;
            UpdateObservationButtons();
            RefreshWorkspaceFooter();
        }
        void UpdateRuntimeObservations(){
            if(IsDisposed||Disposing||terminatingGame||backgroundTargets&&(targetReadPending||!String.Equals(target.Text,inspectedPath,StringComparison.Ordinal)))return;
            UpdateProcess();
            ObserveSmokeResources();
        }
        void PublishSmokeObservation(SmokeObservationResult result){
            bool wasPending=observedSmokePending;string previousStatus=observedSmokeStatus;
            observedSmokePending=result.Pending;observedSmokeStatus=result.Status;
            if(wasPending!=observedSmokePending){
                int row=SmokeRow;
                bool pending=Pending(row);
                UpdateApplySummary(row,pending);
                SyncWorkspaceCatalogRow(row);
                RefreshWorkspaceReview();
                RefreshWorkspaceNavigation();
                RefreshWorkspaceFooter();
            }
            if(wasPending!=observedSmokePending||!String.Equals(previousStatus,observedSmokeStatus,StringComparison.Ordinal))
                UpdateSmokeStatus();
        }
        internal sealed class ProcessReadResult {
            internal bool TargetExists;
            internal GameProcessState State;
            internal Exception Error;
        }
        Func<string,GameProcessState> ProcessInspector {get{
#if VERIFICATION
            if(processFixture!=null)return processFixture;
#endif
            return GameProcess.Inspect;
        }}
        static ProcessReadResult ReadProcessObservation(string path,Func<string,GameProcessState> inspect){
            var result=new ProcessReadResult();
            try{
                result.TargetExists=!String.IsNullOrWhiteSpace(path)&&File.Exists(path);
                if(result.TargetExists)result.State=inspect(path);
            }catch(Exception ex){result.Error=ex;}
            return result;
        }
        void UpdateProcess(){
            PublishProcessObservation(ReadProcessObservation(target.Text,ProcessInspector));
        }
        void PublishProcessObservation(ProcessReadResult result){
            targetExists=result.TargetExists;
            processState=result.State??new GameProcessState();
            processKnown=result.State!=null;
            terminate.Enabled=false;
            languageProcessState=()=>{
                if(result.Error!=null)return UiLanguage.Translate("无法查询游戏状态：")+UiLanguage.TranslateError(result.Error.Message);
                if(result.State==null)return UiLanguage.Translate(targetReadPending?"正在检查所选游戏的运行状态…":"请先定位游戏文件。");
                if(result.State.Matches.Count>0){
                    string ids=String.Join(", ",result.State.Matches.Select(x=>x.Id.ToString()));
                    return UiLanguage.IsEnglish?"Game is running (PID "+ids+"). Exit the game normally before applying changes.":
                        "游戏正在运行（PID "+ids+"），请正常退出游戏后应用修改。";
                }
                return UiLanguage.Translate(result.State.Unknown.Count>0?"游戏状态无法确认，请先退出游戏后再修改。":"所选游戏未运行，可以修改。");
            };
            if(result.Error!=null){running.Text=UiLanguage.Translate("无法查询游戏状态：")+UiLanguage.TranslateError(result.Error.Message);running.ForeColor=Color.Firebrick;}
            else if(result.State==null){
                running.Text=targetReadPending?"正在检查所选游戏的运行状态…":"请先定位游戏文件。";
                running.ForeColor=Color.DimGray;
            }
            else if(processState.Matches.Count>0){
                running.Text=UiLanguage.IsEnglish?"Game is running (PID "+String.Join(", ",processState.Matches.Select(x=>x.Id.ToString()))+"). Exit the game normally before applying changes.":
                    "游戏正在运行（PID "+String.Join(", ",processState.Matches.Select(x=>x.Id.ToString()))+"），请正常退出游戏后应用修改。";
                running.ForeColor=Color.Firebrick;terminate.Enabled=Ready&&!applyInProgress;
            }else if(processState.Unknown.Count>0){running.Text="游戏状态无法确认，请先退出游戏后再修改。";running.ForeColor=Color.DarkOrange;}
            else{running.Text="所选游戏未运行，可以修改。";running.ForeColor=Color.FromArgb(20,100,65);}
            running.Text=languageProcessState();
            monitorProcessIdentity=MonitorObservation.ProcessIdentity(result.State);
            if(!syncing&&!IsDisposed&&!Disposing)SynchronizeMonitorOwners();
            UpdateProcessButtons();
        }
        void TerminateGame(){
            if(applyInProgress||!Ready)return;
            UpdateProcess();if(!terminate.Enabled)return;
            var request=CaptureApplyRequest(false,FileOperationKind.TerminateGame);
            request.ConfirmedProcesses=processState.Matches.Select(p=>new GameProcessEntry{Id=p.Id,StartTicks=p.StartTicks}).ToArray();
            request.TerminateProcesses=ProcessTerminator;request.InspectProcesses=ProcessInspector;
            string terminateMessage=(UiLanguage.IsEnglish?"Force termination immediately ends the current match and loses unsaved progress.":"强行终止将立即结束当前对局，未保存进度会丢失。")+Environment.NewLine+request.PhysicalPath+Environment.NewLine+(UiLanguage.IsEnglish?"Terminate this game process?":"确定终止此游戏进程？");
            if(UiLanguage.MessageBox(this,terminateMessage,"强行终止游戏",MessageBoxButtons.YesNo,MessageBoxIcon.Warning,MessageBoxDefaultButton.Button2)!=DialogResult.Yes)return;
            if(applyInProgress||!Ready||request.TargetGeneration!=TargetReadGeneration||target.Text!=request.SelectedPath){
                UiLanguage.MessageBox(this,"所选目标已改变，请重新确认终止。","未能终止游戏",MessageBoxButtons.OK,MessageBoxIcon.Error);
                return;
            }
            StartFileOperation(request,FileOperationTiming("terminate-game"));
        }
        Action<string,IEnumerable<GameProcessEntry>> ProcessTerminator {get{
#if VERIFICATION
            if(terminateFixture!=null)return terminateFixture;
#endif
            return GameProcess.Terminate;
        }}
        protected override void Dispose(bool disposing){
            if(disposing){
                if(!hudMonitorClosed){
                    hudMonitorClosed=true;
                    var monitor=hudRuntimeMonitor;
                    System.Threading.ThreadPool.QueueUserWorkItem(_=>monitor.Close());
                }
                processTimer.Dispose();
                if(fullscreenErrorForm!=null)fullscreenErrorForm.Dispose();
                if(runtimeDiagnosticsDialog!=null)runtimeDiagnosticsDialog.Dispose();
            }
            base.Dispose(disposing);
        }
        string MonitorTarget {get{return Ready?inspectedPhysicalPath:target.Text;}}
        bool ShowingAiObservation {get{return workspaceGroup==WorkspaceGroup.Observe;}}
        bool AiObservationRequested {get{return settingsDraft.AiServiceRequired;}}
        bool AiObservationApplied {get{return Ready&&inspection.Config.AiServiceRequired;}}
        void EndChangedHudSession(){
            if(IsDisposed||Disposing||hudMonitorClosed||hudObservation.Busy)return;
            bool closing=hudMonitorClosing;
            if(!closing&&!hudSessionEndPending)return;
            hudSessionEndPending=false;
            if(!closing&&!hudRuntimeMonitor.HasCurrentSession)return;
            // Share the observation slot so a new owner cannot bind before the previous session ends.
            long request;
            if(!hudObservation.TryStart(out request))return;
            hudMonitorRefresh.Enabled=false;
            var worker=new BackgroundWorker();
            worker.DoWork+=(s,e)=>{
                if(closing)hudRuntimeMonitor.Close();
                else hudRuntimeMonitor.EndCurrentSession("mode-or-target-changed");
            };
            Action<Exception> complete=error=>{
                worker.Dispose();
                bool current=hudObservation.Finish(request);
                if(IsDisposed||Disposing)return;
                if(closing){
                    hudMonitorClosed=true;
                    BeginInvoke(new Action(Close));
                    return;
                }
                if(current&&error!=null)hudRuntimeStatus.Text=UiLanguage.Translate("HUD 监控会话结束失败：")+UiLanguage.TranslateError(error.Message);
                EndChangedHudSession();
                UpdateMonitorButton(hudObservation,hudMonitorRefresh);
            };
            worker.RunWorkerCompleted+=(s,e)=>complete(e.Error);
            try{worker.RunWorkerAsync();}
            catch(Exception ex){complete(ex);}
        }
        void SynchronizeMonitorOwners(){
            string path=MonitorTarget,identity=Ready?inspection.SHA256:null;
            int hudMode=Ready?inspection.Config.HudWidescreenMode:-1;
            bool hudOwnerChanged=hudObservation.SetOwner(path,identity,hudMode);
            if(hudObservation.SetProcess(monitorProcessIdentity)||hudOwnerChanged){
                hudRuntimeStatus.Text="HUD 实时状态尚未读取。";
                workspaceAiDetails.Visible=false;
            }
            if(hudOwnerChanged){
                hudSessionEndPending=true;
                EndChangedHudSession();
            }
            int aiConfiguration=(ShowingAiObservation?1:0)|(AiObservationRequested?2:0)|(AiObservationApplied?4:0);
            bool aiOwnerChanged=aiObservation.SetOwner(path,identity,aiConfiguration);
            if(aiObservation.SetProcess(monitorProcessIdentity)||aiOwnerChanged){
                aiServiceStatus.Text="AI 异步状态尚未读取。";
                workspaceAiDetails.Visible=false;
            }
            if(ShowingAiObservation!=aiServiceMonitor.Enabled)aiServiceMonitor.Enabled=ShowingAiObservation;
        }
        void ReadMonitor(MonitorObservation observation,Button button,Label status,Func<long,string> read,
                         Func<Exception,string> describeError,Action finished=null){
            long request;
            if(IsDisposed||Disposing||!observation.TryStart(out request))return;
            button.Enabled=false;
            var worker=new System.ComponentModel.BackgroundWorker();
            worker.DoWork+=(sender,args)=>args.Result=read(request);
            worker.RunWorkerCompleted+=(sender,args)=>{
                bool current=observation.Finish(request);
                worker.Dispose();
                if(finished!=null)finished();
                if(IsDisposed||Disposing)return;
                if(current&&!args.Cancelled)status.Text=WorkspaceObservationText(args.Error==null?(string)args.Result:describeError(args.Error));
                UpdateMonitorButton(observation,button);
            };
            try{worker.RunWorkerAsync();}
            catch{
                observation.Finish(request);
                worker.Dispose();
                if(finished!=null)finished();
                if(!IsDisposed&&!Disposing)UpdateMonitorButton(observation,button);
                throw;
            }
        }
        void UpdateMonitorButton(MonitorObservation observation,Button button){
            bool selected=workspaceGroup==WorkspaceGroup.Observe;
            button.Enabled=Ready&&targetExists&&selected&&!observation.Busy&&(observation!=hudObservation||!hudMonitorClosing&&!hudMonitorClosed);
        }
        void UpdateObservationButtons(){
            aiStatus.Enabled=Ready&&targetExists&&!aiStatusBusy;
            aiPerformance.Enabled=targetExists;
            UpdateMonitorButton(aiObservation,aiServiceStart);
            UpdateMonitorButton(hudObservation,hudMonitorRefresh);
        }
        void ReadAiDetails(){
            if(aiStatusBusy||applyInProgress||!Ready)return;
            aiStatusBusy=true;aiStatus.Enabled=false;
            string selected=target.Text;
            long generation=TargetReadGeneration;
            string processIdentity=monitorProcessIdentity;
            FeatureInspection observed=inspection;
            FeatureEngine reader=engine;
            var worker=new System.ComponentModel.BackgroundWorker();
            worker.DoWork+=(sender,args)=>args.Result=AiDiagnostics.Inspect(reader,selected);
            worker.RunWorkerCompleted+=(sender,args)=>{
                aiStatusBusy=false;worker.Dispose();
                if(IsDisposed||Disposing)return;
                UpdateObservationButtons();
                if(!applyInProgress&&ShowingAiObservation&&ReferenceEquals(observed,inspection)&&generation==TargetReadGeneration&&selected==target.Text&&monitorProcessIdentity==processIdentity)
                {
                    workspaceAiDetails.Text=WorkspaceObservationText(args.Error==null?UiLanguage.Translate(Convert.ToString(args.Result)):UiLanguage.Translate("只读诊断失败：")+UiLanguage.TranslateError(args.Error.Message));
                    workspaceAiDetails.Visible=true;
                }
            };
            worker.RunWorkerAsync();
        }
        void ShowLensEffectsParameters(string feature){
            if(!Ready||applyInProgress||feature==null)return;
            using(var dialog=new LensEffectsDialog(settingsDraft,feature)){
                if(UiLanguage.ShowDialog(dialog,this)==DialogResult.OK){dialog.CopyTo(settingsDraft);UpdateActions();}
            }
        }

        void ShowQuickEquipmentParameters(string feature){
            if(!Ready||applyInProgress)return;
            using(var dialog=new QuickEquipmentDialog(settingsDraft,feature)){
                if(UiLanguage.ShowDialog(dialog,this)==DialogResult.OK){dialog.CopyTo(settingsDraft);UpdateActions();}
            }
        }

        void UpdateActions(){
            if(IsDisposed||Disposing||syncing)return;
            SynchronizeMonitorOwners();
            RequestWorkspacePythonStatus();
            if(engine==null){
                parameterPanel.Visible=false;defaults.Enabled=false;
                details.Text=state.Tag as string??state.Text;
                UpdateApply();
                return;
            }
            bool monitorHud=!hudMonitorClosing&&!hudMonitorClosed&&Ready&&inspection.Config.HudWidescreenMode==2;
            if(monitorHud){if(!hudRuntimeMonitorTimer.Enabled)hudRuntimeMonitorTimer.Start();}
            else if(hudRuntimeMonitorTimer.Enabled)hudRuntimeMonitorTimer.Stop();
            if(WorkspaceInformationSelected){
                audioHardwareWarning.Visible=false;
                parameterPanel.Visible=false;
                UpdateApply();
                return;
            }
            int r=Row;
            string rowKey=r>=0?uiRows[r].Key:null;
            bool audioSelected=rowKey=="audio-enhancement";
            audioHardwareWarning.Visible=audioSelected;
            weaponActionsParameters.Visible=weaponActionsHelp.Visible=weaponActionsTemplate.Visible=Row>=0&&(Row==WeaponActionsRow||IsWeaponActionMember(Row));weaponActionsParameters.Enabled=Ready;weaponActionsHelp.Enabled=weaponActionsTemplate.Enabled=true;
            bool customKit=rowKey=="custom-kit";
            customKitParameters.Visible=customKitPythonRules.Visible=customKitLayout.Visible=
                customKitEquipmentRules.Visible=customKitRuleHint.Visible=customKit;
            customKitParameters.Enabled=customKitPythonRules.Enabled=customKitLayout.Enabled=
                customKitEquipmentRules.Enabled=Ready&&customKit;
            if(customKit)customKitRuleHint.Text=Choice(r)>0?"规则与界面修改先保存草稿，再点击主界面应用；列表状态只表示本配置的优先级。":"配装功能当前关闭：仍可编辑草稿。需要开启此功能并点击应用，已启用的规则才会加载。";
            bool gesture=rowKey=="radial-gestures";
            gestureParameters.Visible=gesture;gestureParameters.Enabled=Ready&&gesture;
            gestureSummary.Visible=Ready&&gesture;
            if(Ready&&gesture&&gestureSummaryBinding!=inspection.Snapshot.Binding){
                gestureSummaryBinding=inspection.Snapshot.Binding;
                gestureSummary.Text=GestureCommandDialog.Summary(gestureSummaryBinding);
            }
            bool crawl=r==CrawlRow;
            crawlParameters.Visible=crawl;crawlParameters.Enabled=Ready&&crawl;
            bool drop=rowKey=="real-equipment-drop";
            dropParameters.Visible=drop;dropParameters.Enabled=Ready;
            smokeNames.Visible=smokeRetry.Visible=smokeResourceStatus.Visible=r==SmokeRow;smokeNames.Enabled=Ready;smokeRetry.Enabled=Ready;
            if(syncing)return;
            bool lens=r==FeatureUiRows.Index("lens-magnification-prototype");
            bool ai=r==FeatureUiRows.Index("ai-enhancement");bool aiEditable=Ready&&ai&&Choice(r)==1&&CompatibleChoice(r,Choice(r));
            aiParameterRow.Visible=ai;aiParameterRow.Enabled=Ready&&ai;
            bool reloadReuse=r==ModernReloadRow;
            bool fovTiming=r==AdsFovTimingRow;
            bool ammoCounting=r==HandheldAmmoCountingRow;
            bool transition=r==FeatureUiRows.Index("first-person-transition");
            bool vault=r==InfantryVaultRow;
            bool swim=r==InfantrySwimRow;
            bool adsSpeed=rowKey=="ads-speed",adsMouse=rowKey=="ads-mouse",inspectHold=rowKey=="hold-reload-idle";
            bool hybrid=fovTiming||reloadReuse||adsSpeed||adsMouse||inspectHold||rowKey=="aim"||rowKey=="sprint"||rowKey=="crouch";
            bool slide=rowKey=="slide",dive=rowKey=="prone-dive",health=rowKey=="health-regen",jetpack=rowKey=="jetpack";
            bool nativeError=rowKey=="fullscreen-native-error";
            bool special=r==SmokeRow||slide||dive||vault||swim||health||jetpack||drop||customKit||
                rowKey=="ads-reload"||rowKey=="fire-ads"||nativeError||ai||lens||r==WeaponActionsRow;
            bool holster=r==FeatureUiRows.Index("generic-holster");
            bool fixedParameter=reloadReuse||r==FeatureUiRows.Index("hold-reload-idle");
            bool plainDetails=r==FeatureUiRows.Index("large-address")||nativeError||audioSelected;
            bool fixedChoice=r>=0&&SettingsRegistry.IsFixedFeature(uiRows[r].Key);
            defaults.Visible=r!=SmokeRow&&!plainDetails&&!fixedChoice&&r!=WeaponActionsRow&&!lens;
            parameterName.Visible=threshold.Visible=!plainDetails&&(!fixedChoice||fixedParameter)&&!special&&!holster&&!crawl&&!ammoCounting&&!transition&&rowKey!="quick-melee";
            parameterHint.Visible=r!=SmokeRow&&!plainDetails&&(!fixedChoice||fixedParameter)&&!holster&&!crawl&&!vault&&!ammoCounting&&!transition;
            slideParameterRow.Visible=slide;
            commonMovementRow.Visible=slide||dive;
            diveParameters.Visible=dive;diveParameters.Enabled=Ready&&dive&&CompatibleChoice(r,Choice(r));
            vaultParameters.Visible=vault;
            vaultParameters.Enabled=Ready&&vault&&!applyInProgress&&CompatibleChoice(r,Choice(r));
            swimParameterRow.Visible=swim;
            swimParameterRow.Enabled=Ready&&swim&&!applyInProgress&&CompatibleChoice(r,Choice(r));
            healthDelayName.Visible=healthDelay.Visible=health;healthSegmentName.Visible=healthSegment.Visible=healthKillSkipDelay.Visible=health;jetpackParameters.Visible=jetpack;jetpackParameters.Enabled=Ready&&jetpack&&CompatibleChoice(r,Choice(r));
            bool slideEditable=Ready&&slide&&CompatibleChoice(r,Choice(r));
            bool diveEditable=Ready&&dive&&CompatibleChoice(r,Choice(r));
            bool healthEditable=Ready&&health&&CompatibleChoice(r,Choice(r));
            slideDuration.Enabled=slideSpeed.Enabled=slideFov.Enabled=slideCamera.Enabled=slideEditable;
            sharedTrigger.Enabled=slideImpact.Enabled=slideEditable||diveEditable;
            healthDelay.Enabled=healthSegment.Enabled=healthKillSkipDelay.Enabled=healthEditable;
            threshold.Enabled=Ready&&hybrid&&CompatibleChoice(r,Choice(r));
            if(fovTiming)threshold.Enabled=threshold.Enabled&&Choice(r)==1;
            defaults.Enabled=Ready&&(RequestedDefaultRow(r)&&CompatibleChoice(r,uiRows[r].Read(new Settings()))||(nativeError?CompatibleChoice(r,1):lens?true:ai?aiEditable:customKit?customKitParameters.Enabled:gesture?gestureParameters.Enabled:slide?slideEditable:dive?diveEditable:health?healthEditable:jetpack?jetpackParameters.Enabled:(hybrid&&CompatibleChoice(r,Choice(r)))));syncing=true;
            if(vault||swim)defaults.Enabled=Ready&&!applyInProgress&&CompatibleChoice(r,1);
            bool trajectoryAvailable=ai&&(settingsDraft.AiAsyncEnabled?AiEnhancementComponentInfo.AsyncTrajectory:AiEnhancementComponentInfo.Trajectory);
            aiTrajectory.Enabled=aiEditable&&trajectoryAvailable;
            if(ai)aiTrajectory.Checked=settingsDraft.AiTrajectoryEnabled;
            aiAffinity.Enabled=Ready&&ai&&CompatibleChoice(FeatureUiRows.Index("bot-affinity"),1);aiBudgetName.Enabled=aiBudget.Enabled=aiFollow.Enabled=aiAsync.Enabled=aiEditable;farBotCollisionPrecision.Enabled=Ready&&ai;if(ai){aiBudget.Value=settingsDraft.AiBudgetFactorPermille/1000m;aiFollow.Checked=settingsDraft.AiFollowEnabled;aiAffinity.Checked=settingsDraft.BotAffinity;aiAsync.Checked=settingsDraft.AiAsyncEnabled;farBotCollisionPrecision.Checked=settingsDraft.FarBotCollisionPrecisionEnabled;}
            if(slide){slideDuration.Value=settingsDraft.SlideDurationMs/1000m;slideSpeed.Value=settingsDraft.SlideSpeedPercent/100m;slideFov.Value=settingsDraft.SlideFovPercent;slideCamera.Value=settingsDraft.SlideCameraHeightPercent/100m;}
            if(slide||dive){sharedTrigger.Value=settingsDraft.SharedTriggerSpeedMilliMps/1000m;slideImpact.Value=settingsDraft.SlideImpactSpeedMps;}
            if(swim)swimStaminaDuration.Value=settingsDraft.SwimStaminaDurationSeconds;
            if(health){healthDelay.Value=settingsDraft.HealthRegenDelayMs/1000m;healthSegment.Value=settingsDraft.HealthRegenSegmentMs/1000m;healthKillSkipDelay.Checked=settingsDraft.HealthRegenKillSkipDelayEnabled;}
            bool multiplier=UsesThresholdMultiplier(r);
            threshold.Minimum=0;threshold.Maximum=1000;threshold.DecimalPlaces=multiplier?2:0;
            threshold.Value=r>=0?(multiplier?DraftThreshold(r)/100m:DraftThreshold(r)):Settings.DefaultThresholdMs;
            threshold.Minimum=reloadReuse?1:inspectHold?200:fovTiming?0:(adsSpeed||adsMouse)?0.25m:50;threshold.Maximum=fovTiming?75:adsSpeed?4:adsMouse?2:reloadReuse?3:1000;threshold.Increment=fovTiming?5:reloadReuse?.01m:multiplier?.05m:10;
            parameterName.Text=fovTiming?"入瞄延后比例（%）":reloadReuse?WeaponActionModule.FastReloadReuseLabel:inspectHold?"长按判定时间（ms）":adsSpeed?"ADS 移速倍率（×）":adsMouse?"FOV 匹配微调（×）":"短按判定时间（ms）";
            parameterHint.Text=drop?"默认物理2.5秒，总保留20秒（含物理阶段）；拾取交换整套装备。":jetpack?"默认燃料 4 秒；耗尽后等待 2 秒，落地后 2 秒回满。点击按钮可调。":dive?"默认前冲 2.80 倍、向上 5.5 m/s、持续 0.90 秒、FOV 扩张 30%（范围 0–50%）；触发速度和伤害阈值与滑铲共用。":slide?"默认持续 1.2 秒、速度 2.20 倍；触发速度 5.0 m/s，伤害阈值 20 m/s 与飞扑共用。":health?"默认四段回血：等待 5.0 秒，每 25% 回血 0.80 秒。":inspectHold?"默认 350；范围 200–1000。恢复后点应用保存。":adsSpeed?"默认 2.00×；0.25–4.00×，按普通移速封顶。":adsMouse?"默认 1.00×；0.25–2.00×；移除武器原 mouseSpeedMod，仅保留 BF2 当前 FOV 比例，不再重复缩放。":"默认 180；范围 50–1000。恢复后点应用保存。";
            if(customKit)parameterHint.Text="默认包括敌对阵营装备，不限制兵种。更改后点击应用保存。";
            if(reloadReuse)parameterHint.Text=WeaponActionModule.FastReloadReuseHint;
            if(fovTiming)parameterHint.Text="默认 40%，范围 0–75%。";
            if(nativeError)parameterHint.Text="应用后持续生效，无需修改器常驻。";
            if(swim)parameterHint.Text="眼睛入水后开始消耗体力，可潜时间随剩余体力按比例缩短。浮出水面后恢复体力，从零恢复至满约需 2 秒。本地模拟中体力耗尽后每秒扣一次 10 HP。";
            if(lens)parameterHint.Text=String.Format(UiLanguage.Translate("当前草稿：内镜 {0:0.0}× · 触发 {1:0.0}× · FOV {2}\r\n在设置窗口确认后，仍需点击主窗口应用保存。"),settingsDraft.LensMagnificationPermille/1000m,settingsDraft.LensMinimumMagnificationPermille/1000m,UiLanguage.Translate(settingsDraft.LensFovCouplingEnabled?(settingsDraft.LensMinimumMagnificationPermille<settingsDraft.LensMagnificationPermille?"停用（触发值较低）":"开启"):"关闭"));
            if(ai)parameterHint.Text="AI \u589e\u5f3a\u9ed8\u8ba4\u5f00\u542f\uff1bAI \u8fd0\u7b97\u5206\u79bb\u9ed8\u8ba4\u5173\u95ed\uff0cAI \u591a\u6838\u5f02\u6b65\u6cbf\u7528\u73b0\u6709\u9ed8\u8ba4\u5173\u95ed\u3002\u4e24\u79cd\u8ba1\u7b97\u6a21\u5f0f\u4e92\u65a5\uff0c\u5f00\u542f\u4e00\u79cd\u4f1a\u81ea\u52a8\u5173\u95ed\u53e6\u4e00\u79cd\uff1b\u5207\u6362 AI \u589e\u5f3a\u603b\u5f00\u5173\u4e0d\u4f1a\u81ea\u52a8\u5f00\u542f\u5176\u4ed6\u6a21\u5f0f\u3002";
            syncing=false;
            if(r>=0){
                int c=Choice(r);string text;
                if(rowKey=="vehicle-ai-spawn"&&c==0)text="不额外创建载具复活点；完全沿用各载具资源原有定义。";
                else if(rowKey=="fine-rpm"&&c==0)text="使用 BF2 原版射速时序。";
                else if(inspectHold&&c==0)text="关闭主动空闲动作，保留原版自动空闲动画与换弹。";
                else if(rowKey=="quick-fast"&&c==0)text="快捷投雷保留原版前摇、投掷后恢复和回切取出时序。";
                else if(rowKey=="melee-fast"&&c==0)text="快捷出刀保留原版前摇、攻击后恢复和回切取出时序。";
                else if(c==0&&(rowKey=="aim"||rowKey=="sprint"||rowKey=="crouch"))text=rowKey=="aim"?"原版瞄准：单击切换开镜 / 退镜。":"原版操作：按住执行，松开结束。";
                else if((rowKey=="quick-grenade"||rowKey=="quick-melee")&&c>0)text=UiLanguage.Translate(rowKey=="quick-grenade"?"快速投雷：使用手雷快捷键投掷，完成后自动回切原装备。":"快速近战：使用装备栏 1（近战武器）的快捷键攻击，完成后自动回切原装备。快捷键跟随游戏按键设置。")+UiLanguage.Translate("开启时默认采用利落动作节奏；可在右侧切换原版节奏或分别调整前摇、后摇和回切倍率。");
                else if(rowKey=="quick-melee"&&c==0)text="按近战栏位快捷键只切换装备，攻击和再次切换沿用原版操作。";
                else if(rowKey=="quick-grenade"&&c==0)text="原版投雷：先切换手雷；左键立即投掷，右键可短按低抛、长按准备后松开投掷。";
                else if(rowKey=="two-weapon"&&c==0)text="下一把武器：按原版顺序循环全部可用装备。此项不改变滚轮或武器槽快捷键。";
                else if(rowKey=="direct-switch"&&c==0)text="原版装备选择：滚轮或上一项／下一项选中装备，点击确认后切换。";
                else if(rowKey=="direction"&&c==0)text="原版奔跑方向：必须向前，奔跑时不允许横移。";
                else if(adsSpeed&&c==0)text="使用原版开镜移速；移速调整指令会撤除。";
                else if(adsMouse&&c==0)text="完全使用 BF2 原生 ADS 鼠标灵敏度，包括武器自己的 zoom.mouseSpeedMod。";
                else if(slide&&c==0)text="关闭原生滑铲；奔跑中蹲下继续使用 BF2 原生姿态切换。";
                else if(rowKey=="bot-affinity"&&c==0)text="关闭 AI运算分离，恢复原版 CPU 调度；应用后写入 EXE。";
                 else if(jetpack&&c==0)text="喷气背包关闭。本地步兵下落时可继续使用装备，主动开伞仍按原版条件。";
                else if(health&&c==0)text="关闭呼吸回血；生命值、Medic / Supply、倒地与复活完全沿用 BF2 原版规则。";
                else if(health&&c==1)text="四段式回血：真实受伤并等待设定时间后，只恢复到当前 25/50/75/100 段的上限；再次受伤重新计时。原版医疗可跨段，倒地和死亡不回血。";
                else if(health&&c==2)text="COD式完全回血：真实受伤并等待设定时间后，以同一回血速度持续恢复直到满血；再次受伤重新计时。原版医疗、倒地、死亡和复活规则保持原版。";
                else if(slide&&c>0)text="BF2 原版没有奔跑接蹲的滑铲。开启后，本地玩家在真实奔跑中触发蹲下会进入短时滑铲；保留原生碰撞、姿态和物理，只覆盖滑铲期间的水平移动目标。滑铲支持碰墙快速停止、坡度阻力，并在跳跃／离地、游泳或死亡等情况下退出；切换武器或装备不会主动结束滑铲。滑铲默认使用通用侧瞄姿态，不再提供原持枪姿态选项；有专用侧瞄动作的武器也使用通用滑铲姿态。滑铲退出平滑恢复当前瞄准目标；资源或安全条件不满足时保留原生。滑铲中可以继续 ADS、开火和换弹；WASD 按当前视角提供即时平行方向分量，不改变滑铲标量速度。当前仅支持本地玩家第一人称；BOT、LAN / dedicated 暂不适配。";
                else if(r==InfantrySwimRow)text=UiLanguage.Translate("默认开启。入水后沿用原版的水面游动。按住下蹲或卧倒潜水，按住跳跃上浮。")+
                    UiLanguage.Translate("潜水时随视角穿过水线渐变显示水下效果。原版 BF2 渲染器支持此效果，镜片效果可单独设置。");
                else if(r==SmokeRow)text="根据烟雾效果模板和公共网格动态遮挡 Bot 视线，可独立于 AI 增强开启。";
                else if(FeatureUiRows.IsAudio(r))text=AudioEnhancementReadiness.Description;
                else if(holster)text=WeaponActionModule.Capabilities.Single(x=>x.Key=="generic-holster").Hint;
                else text=engine.Catalog.Modules.Single(x=>x.Id==Module(r,c)).Description;
                if(Ready&&r!=WeaponActionsRow&&!CompatibleChoice(r,c==0?1:c))text=UiLanguage.Translate("此方案不兼容：")+UiLanguage.Translate(ChoiceBlockReason(r))+Environment.NewLine+UiLanguage.Translate(text);
                details.Text=UiLanguage.Translate(text)+Environment.NewLine+Environment.NewLine+UiLanguage.Translate(slide&&c>0?"滑铲时间决定最长持续时间；速度倍率以入滑前实际水平奔跑速度为基准；FOV 为相对扩张率并保留 1.50 rad 内部安全上限；视角高度 0=趴下、1=蹲下；速度伤害阈值会把四个相关 BF2 阈值一起设置为同一个 7–50 m/s 数值。":health&&c==1?"四段式模式固定 4 段；再次真实掉血重置等待。原版有效医疗可跨段，但不会让新出生/刚复活角色凭空启动被动回血。":health&&c==2?"完全回血模式在延迟结束后不再使用分段 cap，会持续恢复到 maxHP；仍必须先有一次真实伤害事务才会启动。":inspectHold&&hybrid?"短按松开时换弹；长按达到阈值触发空闲动作，松开不补换弹。":adsSpeed&&hybrid?"1.00× = 当前武器原本 ADS 移速；按同姿态普通移速封顶。":adsMouse&&hybrid?"1.00× = 保留 BF2 当前 FOV 比例并移除武器 mouseSpeedMod；X/Y 同倍率，不影响 hipfire。":crawl?"点击「设置匍匐栏位」可调整整体方案及各装备栏位。":reloadReuse?WeaponActionModule.FastReloadReuseHint:r==FeatureUiRows.Index("equipment-lifecycle")||holster||r==FeatureUiRows.Index("mcx-chamber")?"点击「配置武器动作」可调整本项参数。":swim?"满体力耗尽时间可设为 1–120 秒，默认 15 秒。":hybrid?"短于阈值：切换锁定；达到阈值：按住模式。按下立即响应。":"此方案没有可调参数。")+Environment.NewLine+UiLanguage.Translate("点击按钮将统一应用所有行的待修改方案和参数；黄色表示尚未应用。");
            }
            if(nativeError)details.Text="全屏报错弹窗：默认开启。应用后，原生报错时让出全屏以显示错误弹窗；同时开启缺失贴图容错，用紫黑方格替代已支持路径中的缺失贴图，让游戏可以继续运行，并保留首次缺图提醒和缺失清单。关闭此项会同时关闭报错显示增强和缺图容错。";
            if(health)details.Text+=Environment.NewLine+Environment.NewLine+UiLanguage.Translate("击杀后跳过回血等待：默认关闭；开启后，仅本地玩家击杀敌人时跳过当前受伤后的回血等待，按所选模式及设定速度开始回血。不会直接补满生命值；再次受伤重新等待。关闭呼吸回血时保留此选项，但不生效。");
            if(lens){details.Text=engine.Catalog.Modules.Single(x=>x.Id=="lens-magnification-prototype").Description;}
            if(fovTiming)details.Text="进入瞄准时先保持原视野，随后平滑缩放。退出时按同一曲线反向恢复，保留武器原倍率和动作总时长。瞬时瞄准和武器显式 FOV 延迟沿用原版。";
            if(ammoCounting)details.Text="默认按子弹总数计数。受支持的弹匣武器按实际补入量扣除备用子弹；逐发装填显示实际备用发数。共享弹药和不支持的装备沿用原版规则。";
            if(r==FeatureUiRows.Index("hud-widescreen"))details.Text=HudWidescreenHelp;
            if(r>=0&&FeatureUiRows.IsAudio(r))details.Text=UiLanguage.Translate(AudioEnhancementReadiness.Description)+(Ready&&inspection.Snapshot!=null&&inspection.Snapshot.Audio!=null?"\r\n\r\n"+UiLanguage.Translate(inspection.Snapshot.Audio.Status):"");
            if(ai)details.Text=UiLanguage.Translate("AI 增强默认开启；更新预算因子默认 0.30，Bot 增强跟随默认开启。应用后下次启动游戏生效。\r\n\r\nAI 运算分离和实验性 AI 异步寻路默认关闭，二者互斥，开启一项会关闭另一项。异步寻路需要开启 AI 增强；运算分离可独立使用。\r\n\r\n远距 Bot 碰撞精度优化默认关闭，可独立于 AI 增强和异步寻路使用。")+"\r\n\r\n"+UiLanguage.Translate("Bot 弹道预测优化默认关闭，需要 AI 增强。支持的弹道只计算预测所需的高度，无需开启异步寻路。")
                +(trajectoryAvailable?"":"\r\n"+UiLanguage.Translate("当前 AI 组件不支持弹道优化，游戏沿用原有计算。"));
            if(jetpack&&Choice(r)>0)details.Text=UiLanguage.Translate(engine.Catalog.Modules.Single(x=>x.Id=="jetpack").Description)+Environment.NewLine+Environment.NewLine+UiLanguage.Translate("点击「设置喷气背包参数」可调燃料、回充、升力、水平速度、转向响应和速降力度；修改后点击「确认并应用」写入。");
            if(vault){
                details.Text=UiLanguage.Translate("默认开启。在单人模式中，站立面向合适的低障碍时按原跳跃键翻越；普通跳跃刚起升时也可再按一次接翻越。开镜时先退镜。适用于支持的第一人称装备。")
                    +UiLanguage.Translate("没有合适的障碍或落脚点时照常跳跃。关闭时保留参数。");
            }
            if(!Ready && state.Tag is string)details.Text=(string)state.Tag;
            if(r==WeaponActionsRow){
                if(Ready){
                    details.Text=UiLanguage.Translate(WeaponActionModule.Description)+"\r\n\r\n"+UiLanguage.Translate("当前草稿：")+UiLanguage.Translate(WeaponActionModule.Summary(DraftSettings()))+"\r\n\r\n"+UiLanguage.Translate(WeaponActionModule.Help);
                }else if(!(state.Tag is string))details.Text=UiLanguage.Translate(WeaponActionModule.Description)+"\r\n\r\n"+UiLanguage.Translate("请先定位游戏文件。");
                parameterHint.Text="基础功能固定开启；其余动作可独立选择，参数和按键绑定继续保留。";
            }
            if(reloadReuse&&Ready)details.Text+=UiLanguage.Translate("\r\n\r\n空仓换弹使用 BF2 原生的动作、声音和时长。已登记武器可在 INI 配置非空仓和快换。");
            if(fixedChoice)details.Text=UiLanguage.Translate("基础功能 · 固定开启（应用后生效，不提供关闭项）。\r\n\r\n")+details.Text;
            parameterPanel.Visible=!plainDetails||audioSelected;
            UpdateApply();
        }
        void ShowHelp(){
            using(var dialog=new Form{Text="运行环境与故障帮助",Size=new Size(760,580),StartPosition=FormStartPosition.CenterParent,Font=Font,MinimizeBox=false,MaximizeBox=false})
            {
                var text=new TextBox{Multiline=true,ReadOnly=true,ScrollBars=ScrollBars.Vertical,Dock=DockStyle.Fill,Text=(state.Tag is string?(string)state.Tag+"\r\n\r\n":"")+FailureHelp.Help};
                dialog.Controls.Add(text);UiLanguage.ShowDialog(dialog,this);
            }
        }
        enum FileOperationKind { Apply,Restore,RetrySmoke,TerminateGame }
        sealed class ApplyRequest {
            internal FeatureEngine Engine;
            internal string SelectedPath,PhysicalPath,ExpectedHash,RestoreSelection;
            internal Settings Draft,Previous;
            internal int DiscardDraftCount;
            internal PendingTargetDraft PreservedDraft;
            internal bool SmokeChanged,RepairAudio;
            internal FileOperationKind Kind;
            internal long TargetGeneration;
            internal Func<string,string,string,bool,string> ApplySmoke;
            internal GameProcessEntry[] ConfirmedProcesses;
            internal Action<string,IEnumerable<GameProcessEntry>> TerminateProcesses;
            internal Func<string,GameProcessState> InspectProcesses;
        }
        ApplyRequest CaptureApplyRequest(bool repairAudio,FileOperationKind kind=FileOperationKind.Apply){
            var request=new ApplyRequest{Engine=engine,SelectedPath=target.Text,PhysicalPath=inspectedPhysicalPath,ExpectedHash=inspection.SHA256,
                TargetGeneration=TargetReadGeneration,RepairAudio=repairAudio,Kind=kind};
            if(kind==FileOperationKind.Apply)request.PreservedDraft=CapturePendingTargetDraft();
            if(kind==FileOperationKind.Apply||kind==FileOperationKind.RetrySmoke){
                request.Previous=inspection.Config.Clone();
                if(kind==FileOperationKind.Apply){
                    request.Draft=request.PreservedDraft!=null?request.PreservedDraft.Draft:DraftSettings();request.SmokeChanged=SmokeDraftChanged();
                }
                var filters=request.Draft??request.Previous;
                request.ApplySmoke=smokeResourceApply??((path,mod,names,on)=>SmokeIndependent.Apply(path,mod,names,on,filters.SmokeMinLifetimeMs,filters.SmokeMinAxisMm,filters.SmokeMeshRadiusMeters,filters.SmokeStartDelayMs,filters.SmokeEndLeadMs));
            }
            return request;
        }
        static void CheckSmokeWriteTarget(ApplyRequest request){
            EnsureBoundTarget(request);
            if(!String.Equals(WindowsFileOps.Read(request.PhysicalPath,128*1024*1024).SHA256,request.ExpectedHash,StringComparison.OrdinalIgnoreCase))
                throw new IOException("目标EXE已改变，请重新读取状态；未结束游戏或修改文件。");
            GameProcess.PrepareForModification(request.PhysicalPath);
        }
        static OperationResult ApplySettings(ApplyRequest request){
            using(HostOperationTiming.Measure("target-and-process-check")){
                EnsureBoundTarget(request);
                GameProcess.PrepareForModification(request.PhysicalPath);
            }
            return request.RepairAudio
                ?request.Engine.RepairAudioComponents(request.PhysicalPath,request.Draft,request.ExpectedHash)
                :request.Engine.ChangeFileSettings(request.PhysicalPath,request.Draft,request.ExpectedHash);
        }
        static void EnsureBoundTarget(ApplyRequest request){
            if(!TargetPath.Same(TargetPath.Resolve(request.SelectedPath),request.PhysicalPath))
                throw new IOException("所选目标或实际文件路径已改变，请重读状态。");
        }
        bool CanStartRestore {get{return !applyInProgress&&!pythonManagementOpen&&!targetReadBusy&&!targetReadPending;}}
        void UpdateRestoreButtons(){
            restoreStock.Enabled=CanStartRestore;
            restoreOtherDirectory.Visible=Ready;
            restoreOtherDirectory.Enabled=CanStartRestore&&Ready;
        }
        void RestoreStock(bool chooseDirectory){
            if(!CanStartRestore)return;
            long generation=TargetReadGeneration;
            string selected=target.Text;
            string selection=Ready&&!chooseDirectory?selected:ChooseStockRestoreDirectory();
            if(String.IsNullOrEmpty(selection)||!CanStartRestore||generation!=TargetReadGeneration||target.Text!=selected)return;
            var request=new ApplyRequest{
                Engine=engine,SelectedPath=selected,PhysicalPath=selection,RestoreSelection=selection,
                Kind=FileOperationKind.Restore,TargetGeneration=generation,DiscardDraftCount=WorkspaceChangeCount
            };
            StartFileOperation(request,FileOperationTiming("restore"));
        }
        bool ConfirmStockRestore(ApplyRequest request,StockRestorePreview preview){
            if(closeAfterApply||IsDisposed||Disposing)return false;
            if(request.TargetGeneration!=TargetReadGeneration||target.Text!=request.SelectedPath)
                throw new IOException("所选安装已改变，请重新选择恢复目标。");
            SetWorkspaceActivityTarget(preview.Target);
            string action=UiLanguage.Translate(preview.CreatesFile?"创建缺失的 BF2.exe":"替换现有的 BF2.exe");
            string draft=request.DiscardDraftCount>0?Environment.NewLine+(UiLanguage.IsEnglish?"Restoring will discard "+request.DiscardDraftCount+" draft changes for this installation.":"确认恢复后将丢弃当前安装的 "+request.DiscardDraftCount+" 项草稿。"):"";
            string message=action+Environment.NewLine+preview.Target+Environment.NewLine+Environment.NewLine+
                UiLanguage.Translate("将写入内置原版。请先正常退出游戏。")+draft;
            if(UiLanguage.MessageBox(this,message,"恢复原版 BF2.exe",MessageBoxButtons.YesNo,MessageBoxIcon.Question,MessageBoxDefaultButton.Button2)!=DialogResult.Yes)return false;
            if(request.TargetGeneration!=TargetReadGeneration||target.Text!=request.SelectedPath)
                throw new IOException("所选安装已改变，请重新选择恢复目标。");
            return !closeAfterApply;
        }
        bool SmokeDraftChanged(){return Ready&&(settingsDraft.SmokeMeshRadiusMeters!=inspection.Config.SmokeMeshRadiusMeters||settingsDraft.SmokeStartDelayMs!=inspection.Config.SmokeStartDelayMs||settingsDraft.SmokeEndLeadMs!=inspection.Config.SmokeEndLeadMs||settingsDraft.SmokeMinLifetimeMs!=inspection.Config.SmokeMinLifetimeMs||settingsDraft.SmokeMinAxisMm!=inspection.Config.SmokeMinAxisMm||settingsDraft.SmokeEnabled!=inspection.Config.SmokeEnabled||!String.Equals(SmokeResourceService.NormalizeEnabledTarget(settingsDraft.SmokeEnabled,settingsDraft.SmokeTargetMod),inspection.Config.SmokeTargetMod,StringComparison.Ordinal)||!String.Equals(settingsDraft.SmokeUserNames,inspection.Config.SmokeUserNames,StringComparison.Ordinal));}
        sealed class SmokeObservationResult {
            internal bool Pending;
            internal string Status;
        }
        static SmokeObservationResult ReadSmokeObservation(string path,string mod,string names,bool enabled,int minLife=4000,int minAxis=3000,int radius=200,int delay=1000,int lead=1000){
            string status;
            bool pending=SmokeIndependent.Pending(path,mod,names,enabled,out status,minLife,minAxis,radius,delay,lead);
            return new SmokeObservationResult{Pending=pending,Status=status};
        }
        static SmokeObservationResult FailedSmokeObservation(Exception error){
            return new SmokeObservationResult{Pending=true,Status="烟雾资源状态未知："+error.Message};
        }
        static bool SmokeTargetMatches(Settings config,string mod,string names,bool enabled){
            return config.SmokeEnabled==enabled&&config.SmokeTargetMod==mod&&config.SmokeUserNames==names;
        }
        void ObserveSmokeResources(){
            if(smokeObservationBusy||applyInProgress||!Ready||IsDisposed||Disposing)return;
            long targetGeneration=TargetReadGeneration,generation=smokeObservationGeneration;
            string path=inspectedPhysicalPath;
            var saved=inspection.Config;
            string mod=saved.SmokeTargetMod,names=saved.SmokeUserNames;
            bool enabled=saved.SmokeEnabled;
            Func<string,string,string,bool,SmokeObservationResult> observe=(p,m,n,e)=>ReadSmokeObservation(p,m,n,e,saved.SmokeMinLifetimeMs,saved.SmokeMinAxisMm,saved.SmokeMeshRadiusMeters,saved.SmokeStartDelayMs,saved.SmokeEndLeadMs);
#if VERIFICATION
            if(smokeObservationFixture!=null)observe=smokeObservationFixture;
            verificationSmokeReads++;
#endif
            var worker=new BackgroundWorker();
            Action<SmokeObservationResult,Exception> finish=(result,error)=>{
                worker.Dispose();smokeObservationBusy=false;
                if(IsDisposed||Disposing||applyInProgress||!Ready||generation!=smokeObservationGeneration||
                   targetGeneration!=TargetReadGeneration||!TargetPath.Same(path,inspectedPhysicalPath))return;
                if(!SmokeTargetMatches(inspection.Config,mod,names,enabled))return;
                PublishSmokeObservation(error==null?result:FailedSmokeObservation(error));
            };
            worker.DoWork+=(sender,args)=>args.Result=observe(path,mod,names,enabled);
            worker.RunWorkerCompleted+=(sender,args)=>finish(args.Error==null?(SmokeObservationResult)args.Result:null,args.Error);
            smokeObservationBusy=true;
            try{worker.RunWorkerAsync();}
            catch(Exception ex){finish(null,ex);}
        }
        void UpdateSmokeStatus(){
            if(!smokeResourceStatus.Visible)return;
            string status=observedSmokeStatus;
            if(SmokeDraftChanged())
                status+=" 烟雾设置有未应用的修改。"+SmokeCloseImpact(inspection.Config.SmokeEnabled,inspection.Config.SmokeTargetMod,settingsDraft.SmokeEnabled,settingsDraft.SmokeTargetMod);
            smokeResourceStatus.Text=status;
            smokeResourceStatus.ForeColor=observedSmokePending?Color.DarkGoldenrod:Color.DimGray;
        }
#if VERIFICATION
        string ApplySmokeResources(string mod,string names,bool on){return smokeResourceApply!=null?smokeResourceApply(inspectedPhysicalPath,mod,names,on):SmokeIndependent.Apply(inspectedPhysicalPath,mod,names,on,settingsDraft.SmokeMinLifetimeMs,settingsDraft.SmokeMinAxisMm,settingsDraft.SmokeMeshRadiusMeters,settingsDraft.SmokeStartDelayMs,settingsDraft.SmokeEndLeadMs);}
        string ApplySavedSmokeResources(){return ApplySmokeResources(inspection.Config.SmokeTargetMod,inspection.Config.SmokeUserNames,inspection.Config.SmokeEnabled);}
#endif
        internal static string SmokeCloseImpact(bool previousEnabled,string previousMod,bool nextEnabled,string nextMod){
            if(!previousEnabled||nextEnabled)return "";
            string text="关闭后所有模组都停用独立烟雾遮蔽，保留公共资源。";
            return text;
        }
        internal sealed class SmokeChangeResult {
            internal OperationResult Operation;internal string ResourceResult;internal Exception ResourceError;
        }
        internal static SmokeChangeResult ExecuteSmokeChange(bool changed,bool previousEnabled,string previousMod,string previousNames,
            bool nextEnabled,string nextMod,string nextNames,Action ensureStopped,
            Func<string,string,bool,string> applyResources,Func<OperationResult> applySettings){
            nextMod=SmokeResourceService.NormalizeEnabledTarget(nextEnabled,nextMod);
            bool disableFirst=changed&&previousEnabled&&!nextEnabled;
            string text="";
            if(disableFirst){
                try{ensureStopped();text=applyResources(previousMod,previousNames,false);}
                catch(Exception ex){throw new InvalidOperationException("烟雾遮蔽未关闭，修改器设置保持不变。"+ex.Message,ex);}
            }
            OperationResult operation;
            try{operation=applySettings();}
            catch(Exception ex){
                if(disableFirst)throw new InvalidOperationException("关闭烟雾遮蔽的设置未保存，请重新读取状态并重试。"+ex.Message,ex);
                throw;
            }
            var result=new SmokeChangeResult{Operation=operation,ResourceResult=text};
            if(changed&&!disableFirst){try{result.ResourceResult=applyResources(nextMod,nextNames,nextEnabled);}catch(Exception ex){result.ResourceError=ex;}}
            return result;
        }
        void RetrySmokeResources(){
            if(applyInProgress||!Ready)return;
            var timing=FileOperationTiming("smoke-retry");
            StartFileOperation(CaptureApplyRequest(false,FileOperationKind.RetrySmoke),timing);
        }
        static void RunSmokeRetry(ApplyRequest request,ApplyCompletion completed){
            var saved=request.Previous;
            try{
                using(HostOperationTiming.Measure("target-and-process-check")){
                    CheckSmokeWriteTarget(request);
                }
                HostOperationTiming.Stage("smoke-resources");
                using(HostOperationTiming.Measure("smoke-resources"))
                    completed.ResourceResult=request.ApplySmoke(request.PhysicalPath,saved.SmokeTargetMod,saved.SmokeUserNames,saved.SmokeEnabled);
            }catch(Exception ex){completed.ApplyError=ex;}
            HostOperationTiming.Stage("smoke-observation");
            using(HostOperationTiming.Measure("smoke-observation")){
                try{completed.SmokeReadback=ReadSmokeObservation(request.PhysicalPath,saved.SmokeTargetMod,saved.SmokeUserNames,saved.SmokeEnabled,saved.SmokeMinLifetimeMs,saved.SmokeMinAxisMm,saved.SmokeMeshRadiusMeters,saved.SmokeStartDelayMs,saved.SmokeEndLeadMs);}
                catch(Exception ex){completed.SmokeReadback=FailedSmokeObservation(ex);}
            }
        }
        static void RunGameTermination(ApplyRequest request,ApplyCompletion completed){
            try{
                using(HostOperationTiming.Measure("terminate-and-wait")){
                    EnsureBoundTarget(request);
                    request.TerminateProcesses(request.PhysicalPath,request.ConfirmedProcesses);
                }
            }catch(Exception ex){completed.ApplyError=ex;}
            using(HostOperationTiming.Measure("process-status-readback")){
                try{
                    EnsureBoundTarget(request);
                    completed.ProcessReadback=ReadProcessObservation(request.PhysicalPath,request.InspectProcesses);
                }catch(Exception ex){completed.ProcessReadback=new ProcessReadResult{Error=ex};}
            }
        }
        sealed class ApplyCompletion {
            internal OperationResult Operation;
            internal Exception ApplyError,ReadError,ResourceError;
            internal string ResourceResult;
            internal bool SmokeChanged,Cancelled;
            internal TargetReadResult Readback;
            internal SmokeObservationResult SmokeReadback;
            internal ProcessReadResult ProcessReadback;
        }
        void SetApplyBusy(bool busy,string busyText="正在应用修改…"){
            applyInProgress=busy;UseWaitCursor=busy;
            target.Enabled=!busy;
            refresh.Enabled=!busy;
            workspaceNavigation.Enabled=!busy;
            workspaceEditor.Enabled=!busy;
            workspaceReviewPage.Enabled=!busy;
            workspaceSelectInstall.Enabled=!busy;
            parameterPanel.Enabled=!busy;
            if(busy){
                smokeObservationGeneration++;
                apply.Enabled=audioRepair.Enabled=restoreStock.Enabled=restoreOtherDirectory.Enabled=terminate.Enabled=false;
                apply.Text=UiLanguage.Translate(busyText);
            }
        }
        void ShowApplyProgress(string phase,int participant,int total){
            if(!applyInProgress||IsDisposed||Disposing)return;
            string step;
            switch(phase){
                case "restore-preview":step="核对恢复目标";break;
                case "resource-planning":step="检查配套资源";break;
                case "python-planning":step="核对游戏 Python 路由";break;
                case "pe-build":step="生成游戏 EXE";break;
                case "smoke-resources":step="处理烟雾资源";break;
                case "smoke-observation":step="读取烟雾资源状态";break;
                case "final-refresh":step="回读游戏状态";break;
                case "staging":step="暂存新文件";break;
                case "rollback":step="恢复本次写入前的文件";break;
                default:step="写入与校验";break;
            }
            apply.Text=total>0?UiLanguage.Translate(step)+" ("+participant+"/"+total+")":UiLanguage.Translate(step)+"…";
            RecordWorkspaceProgress(step,participant,total);
        }
        void ApplyDraftWithResources(ApplyRequest request,ApplyCompletion completed){
            var confirm=request.Engine.ResourceOverwriteConfirmation;
            request.Engine.ResourceOverwriteConfirmation=paths=>{
                using(HostOperationTiming.Measure("confirmation-wait"))
                    return (bool)Invoke(confirm??(Func<string[],bool>)ConfirmWorkspaceOverwrite,(object)paths);
            };
            try{
                var previous=request.Previous;var draft=request.Draft;
                using(HostOperationTiming.Measure("smoke-observation")){
                    string status;
                    SmokeResourceService.InvalidatePendingCache();
                    bool pending=SmokeIndependent.Pending(request.PhysicalPath,previous.SmokeTargetMod,previous.SmokeUserNames,previous.SmokeEnabled,out status,previous.SmokeMinLifetimeMs,previous.SmokeMinAxisMm,previous.SmokeMeshRadiusMeters,previous.SmokeStartDelayMs,previous.SmokeEndLeadMs);
                    completed.SmokeChanged=request.SmokeChanged||pending;
                }
                var change=ExecuteSmokeChange(completed.SmokeChanged,previous.SmokeEnabled,previous.SmokeTargetMod,previous.SmokeUserNames,
                    draft.SmokeEnabled,draft.SmokeTargetMod,draft.SmokeUserNames,()=>CheckSmokeWriteTarget(request),
                    (mod,names,on)=>{
                        HostOperationTiming.Stage("smoke-resources");
                        using(HostOperationTiming.Measure("smoke-resources"))return request.ApplySmoke(request.PhysicalPath,mod,names,on);
                    },()=>ApplySettings(request));
                completed.Operation=change.Operation;completed.ResourceError=change.ResourceError;completed.ResourceResult=change.ResourceResult;
            }finally{request.Engine.ResourceOverwriteConfirmation=confirm;}
        }
        ApplyCompletion RunFileOperation(ApplyRequest request,HostOperationTiming timing){
            var completed=new ApplyCompletion();
            using(timing.EnterWorker()){
                if(request.Kind==FileOperationKind.RetrySmoke){
                    RunSmokeRetry(request,completed);
                    return completed;
                }
                if(request.Kind==FileOperationKind.TerminateGame){
                    RunGameTermination(request,completed);
                    return completed;
                }
                bool restoring=request.Kind==FileOperationKind.Restore;
                try{
                    if(restoring){
                        HostOperationTiming.Stage("restore-preview");
                        StockRestorePreview preview;
                        using(HostOperationTiming.Measure("restore-preview")){
                            if(request.Engine==null)request.Engine=FeatureEngine.Embedded();
                            preview=request.Engine.PreviewOriginalRestore(request.RestoreSelection);
                        }
                        request.PhysicalPath=preview.Target;
                        using(HostOperationTiming.Measure("confirmation-wait")){
                            if(!(bool)Invoke(new Func<bool>(()=>ConfirmStockRestore(request,preview)))){
                                completed.Cancelled=true;
                                return completed;
                            }
                        }
                        completed.Operation=request.Engine.RestoreOriginal(preview);
                    }else ApplyDraftWithResources(request,completed);
                }catch(OperationCanceledException){completed.Cancelled=true;}
                catch(Exception ex){completed.ApplyError=ex;}
                if(completed.Operation!=null||!restoring&&(completed.Cancelled||completed.ApplyError!=null)){
                    HostOperationTiming.Stage("final-refresh");
                    using(HostOperationTiming.Measure("final-refresh")){
                        try{
                            completed.Readback=ReadTarget(request.Engine,restoring?request.PhysicalPath:request.SelectedPath);
                            completed.ReadError=completed.Readback.Error;
                            if(completed.ReadError==null&&completed.Operation!=null&&
                                (!TargetPath.Same(completed.Readback.PhysicalPath,request.PhysicalPath)||
                                    completed.Readback.Inspection==null||!completed.Readback.Inspection.Supported||
                                    !String.Equals(completed.Readback.Inspection.SHA256,completed.Operation.AfterSHA256,StringComparison.OrdinalIgnoreCase)))
                                completed.ReadError=new IOException("当前文件路径或内容与刚提交的目标不一致。");
                        }
                        catch(Exception ex){completed.ReadError=ex;}
                    }
                }
            }
            return completed;
        }
        void FinishApply(ApplyRequest request,ApplyCompletion completed,HostOperationTiming timing){
            if(IsDisposed||Disposing)return;
            terminatingGame=false;
            SetApplyBusy(false);
            bool current=request.TargetGeneration==TargetReadGeneration&&target.Text==request.SelectedPath;
            if(current&&completed.Operation!=null){
                workspacePythonChange=null;
                if(request.Kind==FileOperationKind.Restore&&!String.Equals(target.Text,request.PhysicalPath,StringComparison.Ordinal)){
                    // Adopt a different installation only after its recovery commits.
                    targetReadGeneration++;
                    bool wasSyncing=syncing;
                    syncing=true;
                    try{target.Text=request.PhysicalPath;}
                    finally{syncing=wasSyncing;}
                }
            }
            bool retryingSmoke=request.Kind==FileOperationKind.RetrySmoke;
            bool wasTerminating=request.Kind==FileOperationKind.TerminateGame;
            if(wasTerminating){
                if(current&&completed.ProcessReadback!=null)PublishProcessObservation(completed.ProcessReadback);
                else terminate.Enabled=Ready&&processKnown&&processState.Matches.Count>0;
                RequestWorkspacePythonStatus();
            }
            if(current&&retryingSmoke){
                var saved=request.Previous;
                current=Ready&&TargetPath.Same(request.PhysicalPath,inspectedPhysicalPath)&&
                    SmokeTargetMatches(inspection.Config,saved.SmokeTargetMod,saved.SmokeUserNames,saved.SmokeEnabled);
            }
            if(current&&completed.Readback!=null&&completed.ReadError==null){
                long before=timing.ElapsedMilliseconds;
                PublishTargetReadWithDraft(completed.Readback,completed.Operation==null?request.PreservedDraft:null);
                timing.Record("ui-publish",timing.ElapsedMilliseconds-before);
            }else if(current&&(completed.ReadError!=null||completed.Operation!=null)){
                workspaceReadbackRequired=true;
                workspaceRecoveryDraft=completed.Operation==null?request.PreservedDraft:null;
                ShowTargetLoading(completed.Operation!=null?"已提交，回读未完成。":"磁盘状态待重新核对。");
                if(completed.ReadError!=null)state.Tag=FailureHelp.Describe(completed.ReadError,"回读游戏状态",request.SelectedPath);
            }else if(current){
                UpdateApplySummary(SmokeRow,Ready&&Pending(SmokeRow));
                UpdateRestoreButtons();
                if(retryingSmoke){
                    terminate.Enabled=Ready&&processKnown&&processState.Matches.Count>0;
                    if(completed.SmokeReadback!=null)PublishSmokeObservation(completed.SmokeReadback);
                }
            }else UpdateApply();
            string outcome=completed.ApplyError!=null?"failed":completed.Cancelled?"cancelled":completed.ReadError!=null?"committed-refresh-failed":
                completed.ResourceError!=null?"committed-resource-failed":"succeeded";
            timing.Record("click-to-completion",timing.ElapsedMilliseconds);
            System.Threading.ThreadPool.QueueUserWorkItem(ignored=>timing.Write(outcome));
            try{ShowApplyOutcome(request,completed,current);}
            finally{if(closeAfterApply)Close();}
        }
        void ShowApplyOutcome(ApplyRequest request,ApplyCompletion completed,bool current){
            if(closeAfterApply||!current)return;
            if(request.Kind==FileOperationKind.TerminateGame){
                ShowWorkspaceResult(completed.ApplyError==null?"游戏进程已退出":"未能终止游戏",
                    ()=>completed.ApplyError==null?running.Text:FailureHelp.Describe(completed.ApplyError,"终止游戏",request.PhysicalPath));
                return;
            }
            if(request.Kind==FileOperationKind.RetrySmoke){
                ShowWorkspaceResult(completed.ApplyError==null?"已处理已保存的烟雾资源":"烟雾资源未完成",
                    ()=>(completed.ApplyError==null?UiLanguage.TranslateError(completed.ResourceResult):FailureHelp.Describe(completed.ApplyError,"重试烟雾资源",request.SelectedPath))+
                    (completed.SmokeReadback==null?"":Environment.NewLine+UiLanguage.TranslateError(completed.SmokeReadback.Status)));
                return;
            }
            bool restoring=request.Kind==FileOperationKind.Restore;
            if(completed.ApplyError!=null){
                string operation=restoring?"恢复原版":"应用修改";
                ShowWorkspaceResult(restoring?"原版恢复未完成":"应用未完成",
                    ()=>FailureHelp.Describe(completed.ApplyError,operation,restoring?request.PhysicalPath:request.SelectedPath)+
                    (completed.ReadError==null?"":Environment.NewLine+FailureHelp.Describe(completed.ReadError,"回读游戏状态",request.SelectedPath)));
                return;
            }
            if(completed.Cancelled){ShowWorkspaceResult(restoring?"已取消恢复":"已取消应用",()=>UiLanguage.Translate("草稿保留在当前安装。"));return;}
            var result=completed.Operation;
            if(completed.ReadError!=null){
                string title=result==null?"磁盘状态待重新核对":"已提交，回读未完成";
                ShowWorkspaceResult(title,()=>FailureHelp.Describe(completed.ReadError,"回读游戏状态",restoring?request.PhysicalPath:request.SelectedPath)+
                    (completed.ResourceError==null?"":Environment.NewLine+FailureHelp.Describe(completed.ResourceError,"应用烟雾资源",request.SelectedPath)));
                return;
            }
            if(result==null){ShowWorkspaceResult("操作未完成",()=>UiLanguage.Translate("没有收到事务提交结果。"));return;}
            if(completed.ResourceError!=null){
                ShowWorkspaceResult("设置已保存，烟雾资源未完成",()=>(UiLanguage.TranslateError(result.Note)??"")+Environment.NewLine+
                    FailureHelp.Describe(completed.ResourceError,"应用烟雾资源",request.SelectedPath)+Environment.NewLine+
                    UiLanguage.Translate("正常退出游戏后，可在 AI增强页的「烟雾遮蔽」中重试已保存模组的资源。"));
                return;
            }
            ShowWorkspaceResult(restoring?"已恢复内置原版":"已应用并回读验证",()=>(UiLanguage.TranslateError(result.Note)??"")+
                (String.IsNullOrWhiteSpace(completed.ResourceResult)?"":Environment.NewLine+UiLanguage.TranslateError(completed.ResourceResult))+
                (restoring?"":Environment.NewLine+UiLanguage.Translate("标注为下次启动生效的功能会在重新启动游戏时加载。")));
        }
        HostOperationTiming FileOperationTiming(string operation){
            return new HostOperationTiming(operation,(phase,index,count)=>{
                try{BeginInvoke(new Action(()=>ShowApplyProgress(phase,index,count)));}
                catch(InvalidOperationException){}
            });
        }
        void Change(bool repairAudio=false){
            if(applyInProgress||!Ready)return;
            var timing=FileOperationTiming("apply");
            ApplyRequest request;
            try{request=CaptureApplyRequest(repairAudio);}
            catch(Exception ex){
                UiLanguage.MessageBox(this,FailureHelp.Describe(ex,"读取修改草稿",target.Text),"操作未完成",MessageBoxButtons.OK,MessageBoxIcon.Error);return;
            }
            if(!repairAudio && request.Draft.CustomKitEnabled &&
                (!request.Previous.CustomKitEnabled || request.Draft.CustomKitUnlockRules!=request.Previous.CustomKitUnlockRules)){
                try{
                    var document=CustomKitUnlockDocument.Read(request.Draft.CustomKitUnlockRules);
                    bool en=UiLanguage.IsEnglish;
                    string issues=CustomKitRuleChecks.Review(document,en);
                    if(issues.Length>0 && UiLanguage.MessageBox(this,issues+Environment.NewLine+Environment.NewLine+
                        (en?"Apply anyway? No script was executed.":"仍要应用吗？本次检查未执行脚本。"),
                        en?"Rule preflight":"规则预检",MessageBoxButtons.YesNo,MessageBoxIcon.Warning,
                        MessageBoxDefaultButton.Button2)!=DialogResult.Yes)return;
                }catch(InvalidDataException ex){
                    UiLanguage.MessageBox(this,ex.Message,UiLanguage.IsEnglish?"Rule preflight":"规则预检",MessageBoxButtons.OK,MessageBoxIcon.Warning);return;
                }
            }
            StartFileOperation(request,timing);
        }
        void StartFileOperation(ApplyRequest request,HostOperationTiming timing){
            terminatingGame=request.Kind==FileOperationKind.TerminateGame;
            string busyText=request.Kind==FileOperationKind.Restore?"正在核对恢复目标…":
                            request.Kind==FileOperationKind.RetrySmoke?"正在重试烟雾资源…":
                            terminatingGame?"正在终止游戏…":"正在应用修改…";
            BeginWorkspaceActivity(busyText,request.PhysicalPath);
            SetApplyBusy(true,busyText);
            PaintEventHandler painted=null;
            painted=(sender,args)=>{timing.Record("click-to-busy-paint",timing.ElapsedMilliseconds);apply.Paint-=painted;};
            apply.Paint+=painted;apply.Invalidate();
            var worker=new System.ComponentModel.BackgroundWorker();
            worker.DoWork+=(sender,args)=>args.Result=RunFileOperation(request,timing);
            worker.RunWorkerCompleted+=(sender,args)=>{
                apply.Paint-=painted;worker.Dispose();
                FinishApply(request,args.Error==null?(ApplyCompletion)args.Result:new ApplyCompletion{ApplyError=args.Error},timing);
            };
            try{worker.RunWorkerAsync();}
            catch(Exception ex){
                worker.Dispose();apply.Paint-=painted;
                FinishApply(request,new ApplyCompletion{ApplyError=ex},timing);
            }
        }
        protected override void OnFormClosing(FormClosingEventArgs e){
            base.OnFormClosing(e);
            if(applyInProgress&&e.CloseReason==CloseReason.UserClosing){closeAfterApply=true;e.Cancel=true;}
            if(e.Cancel||e.CloseReason!=CloseReason.UserClosing)return;
            if(diagnosticWindowsClosing!=0){e.Cancel=true;return;}
            var diagnosticWindows=new Form[]{fullscreenErrorForm,runtimeDiagnosticsDialog}
                .Where(window=>window!=null&&!window.IsDisposed).ToArray();
            if(diagnosticWindows.Length!=0){
                e.Cancel=true;
                CloseDiagnosticWindows(diagnosticWindows);
                return;
            }
            if(hudMonitorClosed||!hudMonitorClosing&&!hudObservation.Busy&&!hudRuntimeMonitor.HasCurrentSession)return;
            e.Cancel=true;
            if(hudMonitorClosing)return;
            hudMonitorClosing=true;
            hudRuntimeMonitorTimer.Stop();
            languageTargetState=languageTargetHelp=null;state.Text="正在结束 HUD 实时监控…";
            Enabled=false;
            EndChangedHudSession();
        }
        void CloseDiagnosticWindows(Form[] windows){
            diagnosticWindowsClosing=windows.Length;
            processTimer.Stop();
            aiServiceMonitor.Stop();
            hudRuntimeMonitorTimer.Stop();
            languageTargetState=languageTargetHelp=null;state.Text="正在结束诊断监测…";
            Enabled=false;
            // Request independent closes after Windows finishes walking the forms owned by this window.
            BeginInvoke(new Action(()=>{
                foreach(var window in windows){
                    if(window.IsDisposed){FinishDiagnosticWindowClose();continue;}
                    window.FormClosed+=DiagnosticWindowClosed;
                    window.Close();
                }
            }));
        }
        void DiagnosticWindowClosed(object sender,FormClosedEventArgs e){
            ((Form)sender).FormClosed-=DiagnosticWindowClosed;
            FinishDiagnosticWindowClose();
        }
        void FinishDiagnosticWindowClose(){
            if(--diagnosticWindowsClosing==0&&!IsDisposed&&!Disposing)BeginInvoke(new Action(Close));
        }
        public RuntimeDiagnosticsDialog OpenRuntimeDiagnostics(){
            string path=target.Text.Trim();if(String.IsNullOrWhiteSpace(path))throw new InvalidOperationException("请先选择需要监测的游戏 EXE。");
            path=Path.GetFullPath(path);if(!File.Exists(path)||!String.Equals(Path.GetExtension(path),".exe",StringComparison.OrdinalIgnoreCase))throw new InvalidOperationException("请选择实际存在的游戏 EXE。");
            path=TargetPath.Resolve(path);
            if(runtimeDiagnosticsDialog!=null&&!runtimeDiagnosticsDialog.IsDisposed){
                if(!String.Equals(runtimeDiagnosticsDialog.TargetPath,path,StringComparison.OrdinalIgnoreCase))throw new InvalidOperationException("请先关闭上一目标的 BF2状态监测窗口，再打开当前目标。");
                runtimeDiagnosticsDialog.Show();runtimeDiagnosticsDialog.Activate();return runtimeDiagnosticsDialog;
            }
            string outputRoot=Path.Combine(Path.GetDirectoryName(path),"BF2OE","logs","state-monitor");
            runtimeDiagnosticsDialog=new RuntimeDiagnosticsDialog(path,outputRoot);UiLanguage.Bind(runtimeDiagnosticsDialog);runtimeDiagnosticsDialog.Show(this);return runtimeDiagnosticsDialog;
        }
        PendingTargetDraft CapturePendingTargetDraft(){
            if(!Ready||inspection.Snapshot==null)return null;
            workspaceFeatureGrid.EndEdit();
            return new PendingTargetDraft{Binding=inspection.Snapshot.Binding,Applied=inspection.Config.Clone(),Draft=DraftSettings()};
        }
        public FullscreenErrorForm OpenFullscreenError(){
            if(fullscreenErrorForm!=null&&!fullscreenErrorForm.IsDisposed){fullscreenErrorForm.Show();fullscreenErrorForm.Activate();return fullscreenErrorForm;}
            string path=target.Text.Trim();if(String.IsNullOrWhiteSpace(path))throw new InvalidOperationException("请先选择需要监视的游戏 EXE。");
            path=Path.GetFullPath(path);if(!File.Exists(path)||!String.Equals(Path.GetExtension(path),".exe",StringComparison.OrdinalIgnoreCase))throw new InvalidOperationException("请选择实际存在的游戏 EXE。");
            string outputRoot=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"BF2OE","FullscreenError");
            fullscreenErrorForm=new FullscreenErrorForm(path,outputRoot);UiLanguage.Bind(fullscreenErrorForm);fullscreenErrorForm.Show(this);return fullscreenErrorForm;
        }
        public FullscreenErrorForm FullscreenErrorWindow {get{return fullscreenErrorForm;}}
        public void ClickFullscreenErrorButton(){fullscreenError.PerformClick();}
#if VERIFICATION
        void WaitForSmokeObservation(){
            var timer=System.Diagnostics.Stopwatch.StartNew();
            while(smokeObservationBusy&&timer.ElapsedMilliseconds<5000){
                Application.DoEvents();
                System.Threading.Thread.Sleep(1);
            }
            if(smokeObservationBusy)throw new TimeoutException("Smoke observation did not complete.");
        }
        void EditWorkspaceChoiceForVerification(int index,int choice){
            var row=FindWorkspaceCatalogRow(index);
            if(row==null||row.Cells[2].ReadOnly)throw new InvalidOperationException("Fixture did not select an editable workspace row.");
            row.Cells[2].Value=FeatureUiRows.SelectionValue(index,choice);
        }
        public void SavePreview(string output){ShowInTaskbar=false;Opacity=0;StartPosition=FormStartPosition.Manual;Location=new Point(-32000,-32000);Show();Application.DoEvents();PerformLayout();using(var b=new Bitmap(Width,Height)){DrawToBitmap(b,new Rectangle(Point.Empty,Size));b.Save(output);}Hide();}
        public object TestProcessRefreshUi(string alternateTarget){
            var passed=new System.Collections.Generic.List<string>();
            Action<bool,string> check=(ok,name)=>{if(!ok)throw new Exception("Process refresh UI test: "+name);passed.Add(name);};
            ShowInTaskbar=false;Opacity=0;StartPosition=FormStartPosition.Manual;Location=new Point(-32000,-32000);Show();Application.DoEvents();
            processTimer.Stop();check(Ready,"owned-target-ready");
            int inspections=0;var process=new GameProcessState();
            processFixture=path=>{inspections++;return process;};
            bool savedDebugHotkeys=inspection.Config.DebugHotkeysEnabled;
            SelectWorkspaceFeature(WorkspaceDebugHotkeysKey);
            check(debugHotkeys.Visible&&debugHotkeys.Enabled&&debugHotkeys.Checked==savedDebugHotkeys,
                "debug-hotkeys-reads-applied-setting-in-live-monitoring");
            debugHotkeys.Checked=!savedDebugHotkeys;
            var debugChange=workspaceChanges.Single(item=>item.Feature==WorkspaceDebugHotkeysKey);
            check(DraftSettings().DebugHotkeysEnabled!=savedDebugHotkeys&&otherPendingCount>0&&
                WorkspaceGroupChangeCount(WorkspaceGroup.Observe)==1&&debugChange.Title==UiLanguage.Translate(WorkspaceDebugHotkeysName),
                "debug-hotkeys-draft-is-reviewable");
            LoadTargetDraft(WorkspaceDraftAfterUndo(debugChange.Field));UpdateActions();
            check(debugHotkeys.Checked==savedDebugHotkeys&&WorkspaceGroupChangeCount(WorkspaceGroup.Observe)==0,
                "debug-hotkeys-undo-resynchronizes-observation-control");
            var debugOnly=new Settings{LensRegionRecognitionEnabled=false,InfantrySwimEnabled=false,AdsReloadEnabled=false};
            check(!debugOnly.DebugHotkeysEnabled&&!debugOnly.LensComponentRequired,"debug-hotkeys-default-off-without-lens");
            debugOnly.DebugHotkeysEnabled=true;
            check(debugOnly.LensComponentRequired,"debug-hotkeys-alone-request-lens-component");
            int ai=FeatureUiRows.Index("ai-enhancement");
            SelectWorkspaceFeature("ai-enhancement");
            inspection.Config.AiEnhancementEnabled=settingsDraft.AiEnhancementEnabled=false;
            inspection.Config.SmokeEnabled=settingsDraft.SmokeEnabled=false;
            inspection.Config.SmokeTargetMod=settingsDraft.SmokeTargetMod="bf2";inspection.Config.SmokeUserNames=settingsDraft.SmokeUserNames="";
            UpdateActions();aiServiceMonitor.Stop();hudRuntimeMonitorTimer.Stop();
            ObserveSmokeResources();WaitForSmokeObservation();
            check(!Pending(ai)&&smokeResourceStatus.Text.Contains("已关闭"),"baseline-ai-row-and-smoke-closed");
            int syncs=workspaceCatalogFullSyncs,reads=verificationSmokeReads;
            string idleHeadline=apply.Text;
            for(int i=0;i<10;i++){UpdateRuntimeObservations();WaitForSmokeObservation();}
            check(inspections==10&&verificationSmokeReads-reads==10,"ten-ticks-ten-process-and-smoke-observations");
            check(workspaceCatalogFullSyncs==syncs&&apply.Text==idleHeadline,"ten-idle-ticks-without-full-grid-sync");
            bool stoppedApply=apply.Enabled,stoppedRepair=audioRepair.Enabled;
            process.Matches.Add(new GameProcessEntry{Id=321,StartTicks=12345});UpdateRuntimeObservations();
            check(terminate.Enabled&&running.Text.Contains("321")&&apply.Enabled==stoppedApply&&audioRepair.Enabled==stoppedRepair,"known-running-target-keeps-existing-apply-rule");
            process=new GameProcessState();process.Unknown.Add(321);UpdateRuntimeObservations();
            check(!terminate.Enabled&&!apply.Enabled&&!audioRepair.Enabled&&running.Text.Contains("无法确认"),"unknown-process-disables-apply-and-repair");
            process=new GameProcessState();UpdateRuntimeObservations();
            check(!terminate.Enabled&&apply.Enabled==stoppedApply&&audioRepair.Enabled==stoppedRepair&&running.Text.Contains("未运行"),"stopped-target-restores-cached-eligibility");
            check(workspaceCatalogFullSyncs==syncs,"process-transitions-do-not-sync-grid");
            WaitForSmokeObservation();

            string fixtureRoot=Path.GetDirectoryName(inspectedPhysicalPath);
            Directory.CreateDirectory(Path.Combine(fixtureRoot,"mods","bf2"));
            string archive=Path.Combine(fixtureRoot,"BF2OE","resources","smoke","bf2.zip");
            Directory.CreateDirectory(Path.GetDirectoryName(archive));
            string outside=archive+".external";
            check(!File.Exists(archive)&&!File.Exists(outside),"owned-smoke-test-starts-without-files");
            File.WriteAllBytes(outside,new byte[]{1});File.Move(outside,archive);
            reads=verificationSmokeReads;UpdateRuntimeObservations();WaitForSmokeObservation();
            check(verificationSmokeReads==reads+1&&observedSmokePending&&smokeResourceStatus.Text.Contains("待清理")&&
                  FindWorkspaceCatalogRow(SmokeRow).Cells[2].Style.BackColor==WorkspaceCatalogDraft&&apply.Text!=idleHeadline,"external-archive-updates-status-color-and-footer-from-one-read");
            File.WriteAllBytes(outside,new byte[]{2,3});File.Replace(outside,archive,(string)null);
            reads=verificationSmokeReads;UpdateRuntimeObservations();WaitForSmokeObservation();
            check(verificationSmokeReads==reads+1&&observedSmokePending&&smokeResourceStatus.Text.Contains("待清理")&&workspaceCatalogFullSyncs==syncs,"external-archive-replacement-still-observed-without-full-sync");
            File.Delete(archive);UpdateRuntimeObservations();WaitForSmokeObservation();
            check(!observedSmokePending&&FindWorkspaceCatalogRow(SmokeRow).Cells[2].Style.BackColor==Color.White&&apply.Text==idleHeadline&&workspaceCatalogFullSyncs==syncs,"external-archive-removal-clears-row-and-footer");

            int uiThread=System.Threading.Thread.CurrentThread.ManagedThreadId;
            Action<string,Action> staleSmoke=(name,afterStart)=>{
                using(var started=new System.Threading.ManualResetEventSlim(false))
                using(var release=new System.Threading.ManualResetEventSlim(false)){
                    int workerThread=uiThread;
                    smokeObservationFixture=(path,mod,names,on)=>{
                        workerThread=System.Threading.Thread.CurrentThread.ManagedThreadId;
                        started.Set();
                        if(!release.Wait(5000))throw new TimeoutException();
                        return new SmokeObservationResult{Pending=true,Status="stale-"+name};
                    };
                    try{
                        int before=verificationSmokeReads;
                        UpdateRuntimeObservations();
                        check(started.Wait(3000)&&workerThread!=uiThread&&smokeObservationBusy,name+"-off-ui-thread");
                        for(int tick=0;tick<3;tick++)UpdateRuntimeObservations();
                        check(verificationSmokeReads==before+1,name+"-single-flight");
                        afterStart();
                    }finally{
                        release.Set();
                        WaitForSmokeObservation();
                        smokeObservationFixture=null;
                    }
                    check(!observedSmokePending&&observedSmokeStatus!="stale-"+name,name+"-does-not-publish");
                }
            };
            staleSmoke("apply",()=>{
                SetApplyBusy(true);
                UpdateRuntimeObservations();
                SetApplyBusy(false);
                UpdateActions();
            });
            staleSmoke("target-cycle",()=>{
                string original=target.Text;
                target.Text=alternateTarget;RefreshState();
                target.Text=original;RefreshState();
                check(Ready&&target.Text==original,"target-cycle-returns-to-original");
            });
            SelectWorkspaceFeature("ai-enhancement");
            UpdateActions();aiServiceMonitor.Stop();hudRuntimeMonitorTimer.Stop();
            staleSmoke("committed-smoke-tuple",()=>inspection.Config.SmokeUserNames="{}");
            inspection.Config.SmokeUserNames="";
            smokeObservationFixture=(path,mod,names,on)=>{throw new IOException("fixture smoke failure");};
            UpdateRuntimeObservations();WaitForSmokeObservation();
            check(observedSmokePending&&observedSmokeStatus.Contains("fixture smoke failure"),"reader-error-reports-unknown");
            smokeObservationFixture=null;
            UpdateRuntimeObservations();WaitForSmokeObservation();
            check(!observedSmokePending&&smokeResourceStatus.Text.Contains("已关闭"),"reader-releases-busy-and-recovers");

            var uiContext=new WindowsFormsSynchronizationContext();
            Action<MonitorObservation,Button,Label,string> finishMonitor=(observation,button,status,expected)=>{
                aiServiceMonitor.Stop();hudRuntimeMonitorTimer.Stop();
                int before=workspaceCatalogFullSyncs,smokeReads=verificationSmokeReads;
                var previous=System.Threading.SynchronizationContext.Current;
                using(var release=new System.Threading.ManualResetEventSlim(false)){
                    System.Threading.SynchronizationContext.SetSynchronizationContext(uiContext);
                    try{
                        ReadMonitor(observation,button,status,_=>{if(!release.Wait(3000))throw new TimeoutException();return expected;},error=>error.Message);
                        check(observation.Busy&&!button.Enabled,expected+"-starts-busy");
                        release.Set();var clock=System.Diagnostics.Stopwatch.StartNew();
                        while(observation.Busy&&clock.ElapsedMilliseconds<5000){Application.DoEvents();System.Threading.Thread.Sleep(10);}
                        check(!observation.Busy,expected+"-completes");
                        check(button.Enabled&&status.Text==expected,expected+"-publishes-and-releases");
                        check(workspaceCatalogFullSyncs==before&&verificationSmokeReads==smokeReads,expected+"-does-not-refresh-draft-or-smoke");
                    }finally{System.Threading.SynchronizationContext.SetSynchronizationContext(previous);}
                }
            };
            finishMonitor(aiObservation,aiServiceStart,aiServiceStatus,"owned-AI-result");
            inspection.Config.HudWidescreenMode=2;SelectWorkspaceFeature("hud-widescreen");UpdateActions();
            check(hudRuntimeMonitorTimer.Enabled&&hudMonitorRefresh.Enabled,"applied-hud-mode-enables-monitor");
            hudRuntimeMonitorTimer.Stop();aiServiceMonitor.Stop();
            finishMonitor(hudObservation,hudMonitorRefresh,hudRuntimeStatus,"owned-HUD-result");

            SelectWorkspaceFeature("ai-enhancement");UpdateActions();aiServiceMonitor.Stop();hudRuntimeMonitorTimer.Stop();
            syncs=workspaceCatalogFullSyncs;reads=verificationSmokeReads;aiBudget.Value=0.45m;
            check(workspaceCatalogFullSyncs>syncs&&settingsDraft.AiBudgetFactorPermille==450&&Pending(ai)&&verificationSmokeReads==reads,"draft-edit-refreshes-grid-without-smoke-read");
            syncs=workspaceCatalogFullSyncs;defaults.PerformClick();
            check(workspaceCatalogFullSyncs>syncs&&settingsDraft.AiBudgetFactorPermille==300&&verificationSmokeReads==reads,"restore-defaults-refreshes-grid-without-smoke-read");
            syncs=workspaceCatalogFullSyncs;target.Text=alternateTarget;RefreshState();
            check(Ready&&TargetPath.Same(inspectedPhysicalPath,TargetPath.Resolve(alternateTarget))&&workspaceCatalogFullSyncs>syncs,"target-switch-refreshes-full-grid");
            check(aiServiceStatus.Text!="owned-AI-result"&&hudRuntimeStatus.Text!="owned-HUD-result","target-switch-clears-monitor-results");
            aiServiceMonitor.Stop();hudRuntimeMonitorTimer.Stop();Hide();return new{Passed=passed.Count,Cases=passed};
        }
        public object TestSmokeNamesUi(){
            var passed=new System.Collections.Generic.List<string>();Action<bool,string> check=(ok,name)=>{if(!ok)throw new Exception("Smoke UI test: "+name);passed.Add(name);};
            ShowInTaskbar=false;Opacity=0;StartPosition=FormStartPosition.Manual;Location=new Point(-32000,-32000);Show();Application.DoEvents();processTimer.Stop();
            check(Ready,"fixture-ready");SelectWorkspaceFeature("smoke");settingsDraft.SmokeEnabled=inspection.Config.SmokeEnabled;int row=SmokeRow;
            check(smokeNames.Visible&&smokeNames.Enabled&&smokeRetry.Visible,"controls-visible");
            check(!SmokeDraftChanged(),"initial-no-pending");
            settingsDraft.SmokeEnabled=true;settingsDraft.SmokeTargetMod="pw";settingsDraft.SmokeUserNames=SmokeNamesDocument.Write(new[]{"type94_smoke_Projectile"});
            var draft=DraftSettings();check(SmokeDraftChanged()&&Pending(row)&&draft.SmokeEnabled&&draft.SmokeTargetMod=="pw"&&draft.SmokeUserNames==settingsDraft.SmokeUserNames,"draft-and-pending");
            string observed="";smokeResourceApply=(path,mod,names,on)=>{observed=path+"|"+mod+"|"+names+"|"+on;return "fixture";};
            string applied=ApplySmokeResources(settingsDraft.SmokeTargetMod,settingsDraft.SmokeUserNames,settingsDraft.SmokeEnabled);check(applied=="fixture"&&observed==inspectedPhysicalPath+"|pw|"+settingsDraft.SmokeUserNames+"|True","apply-uses-draft");
            string saved=ApplySavedSmokeResources();check(saved=="fixture"&&observed==inspectedPhysicalPath+"|"+inspection.Config.SmokeTargetMod+"|"+inspection.Config.SmokeUserNames+"|"+inspection.Config.SmokeEnabled,"retry-uses-saved-not-draft");
            smokeResourceApply=(path,mod,names,on)=>{throw new InvalidOperationException("fixture");};bool failed=false;try{ApplySmokeResources(settingsDraft.SmokeTargetMod,settingsDraft.SmokeUserNames,settingsDraft.SmokeEnabled);}catch(InvalidOperationException){failed=true;}check(failed,"apply-errors-propagate");
            var calls=new System.Collections.Generic.List<string>();
            Action guard=()=>calls.Add("guard");
            Func<string,string,bool,string> resources=(mod,names,on)=>{calls.Add("resource:"+mod+":"+names+":"+on);return "resource-result";};
            Func<OperationResult> commit=()=>{calls.Add("settings");return new OperationResult{Target="fixture"};};
            using(var dialog=new SmokeNamesDialog(inspectedPhysicalPath,"new-mod","",false,"old-mod")){
                string hint=dialog.Controls.Find("smokeScopeHint",true).Single().Text;
                check(hint.Contains("所有已安装模组")&&dialog.Controls.Find("smokeMod",true).Length==0,"global-template-list-without-mod-selector");
            }
            var closed=ExecuteSmokeChange(true,true,"old-mod","old-names",false,"new-mod","new-names",guard,resources,commit);
            check(String.Join("|",calls)=="guard|resource:old-mod:old-names:False|settings"&&closed.ResourceResult.Contains("关闭目标为模组“old-mod”")&&closed.ResourceResult.Contains("目标模组为“new-mod”")&&closed.ResourceResult.Contains("resource-result")&&closed.ResourceError==null,"close-resource-before-settings-uses-applied-mod");
            calls.Clear();bool closeFailed=false;try{ExecuteSmokeChange(true,true,"old-mod","old-names",false,"new-mod","new-names",guard,(mod,names,on)=>{calls.Add("resource-failed");throw new IOException("fixture deletion failed");},commit);}catch(InvalidOperationException ex){closeFailed=ex.Message.Contains("模组“old-mod”的烟雾资源未关闭")&&ex.Message.Contains("设置保持不变")&&ex.Message.Contains("fixture deletion failed");}
            check(closeFailed&&String.Join("|",calls)=="guard|resource-failed","failed-close-does-not-save-or-report-off");
            calls.Clear();bool guardFailed=false;try{ExecuteSmokeChange(true,true,"old-mod","old-names",false,"old-mod","old-names",()=>{calls.Add("guard-failed");throw new IOException("fixture running");},resources,commit);}catch(InvalidOperationException ex){guardFailed=ex.Message.Contains("未关闭");}
            check(guardFailed&&String.Join("|",calls)=="guard-failed","stopped-guard-precedes-close");
            calls.Clear();var enabled=ExecuteSmokeChange(true,false,"old-mod","old-names",true,"new-mod","new-names",guard,resources,commit);
            check(String.Join("|",calls)=="settings|resource:new-mod:new-names:True"&&enabled.ResourceError==null,"enable-saves-before-resource");
            calls.Clear();ExecuteSmokeChange(true,false,"old-mod","old-names",true,"new mod","new-names",guard,resources,commit);
            check(String.Join("|",calls)=="settings|resource:new mod:new-names:True","enable-accepts-internal-space");
            inspection.Config.SmokeEnabled=false;inspection.Config.SmokeTargetMod=settingsDraft.SmokeTargetMod="中文模组";
            EditWorkspaceChoiceForVerification(row,1);
            draft=DraftSettings();
            check(draft.SmokeEnabled&&draft.SmokeTargetMod=="bf2"&&SmokeDraftChanged(),"direct-global-enable-normalizes-legacy-reference");
            calls.Clear();ExecuteSmokeChange(true,false,"中文模组","",true,"中文模组","",guard,resources,commit);
            check(String.Join("|",calls)=="settings|resource:bf2::True","global-enable-commits-with-unsupported-legacy-reference");
            check(SmokeNamesDocument.IsValidModName("中文模组"),"legacy-mod-name-remains-storable");
            calls.Clear();var legacyClosed=ExecuteSmokeChange(true,true,"旧模组","",false,"新模组","",guard,
                (mod,names,on)=>{calls.Add("resource:"+mod+":"+on);return SmokeResourceService.Apply(inspectedPhysicalPath,mod,names,on);},commit);
            string legacyStatus;
            check(String.Join("|",calls)=="guard|resource:旧模组:False|settings"&&legacyClosed.ResourceResult.Contains("未处理资源文件")&&
                !SmokeResourceService.Pending(inspectedPhysicalPath,"新模组","",false,out legacyStatus)&&legacyStatus.Contains("已关闭"),"legacy-unsupported-mod-can-be-closed-and-retargeted");
            string absentMod="fixture-removed-"+Guid.NewGuid().ToString("N");
            calls.Clear();var absentClosed=ExecuteSmokeChange(true,true,absentMod,"",false,absentMod,"",guard,
                (mod,names,on)=>{calls.Add("resource:"+mod+":"+on);return SmokeResourceService.Apply(inspectedPhysicalPath,mod,names,on);},commit);
            check(String.Join("|",calls)=="guard|resource:"+absentMod+":False|settings"&&absentClosed.ResourceResult.Contains("保留此前资源缓存")&&
                !SmokeResourceService.Pending(inspectedPhysicalPath,absentMod,"",false,out legacyStatus),"global-off-can-save-after-old-mod-removal");
            calls.Clear();var enableFailed=ExecuteSmokeChange(true,false,"old-mod","old-names",true,"new-mod","new-names",guard,(mod,names,on)=>{calls.Add("resource-failed");throw new IOException("fixture create failed");},commit);
            check(String.Join("|",calls)=="settings|resource-failed"&&enableFailed.ResourceError is IOException,"enable-resource-failure-reports-saved-setting");
            calls.Clear();bool commitFailed=false;try{ExecuteSmokeChange(true,true,"old-mod","old-names",false,"new-mod","new-names",guard,resources,()=>{calls.Add("settings-failed");throw new IOException("fixture settings failed");});}catch(InvalidOperationException ex){commitFailed=ex.Message.Contains("模组“old-mod”的烟雾资源关闭处理已完成")&&ex.Message.Contains("目标模组“new-mod”的设置尚未保存")&&ex.Message.Contains("fixture settings failed");}
            check(commitFailed&&String.Join("|",calls)=="guard|resource:old-mod:old-names:False|settings-failed","settings-failure-after-close-reports-partial-state");
            calls.Clear();ExecuteSmokeChange(false,true,"old-mod","old-names",true,"old-mod","old-names",guard,resources,commit);
            check(String.Join("|",calls)=="settings","unchanged-smoke-does-not-touch-resources");
            // A saved ON setting alone is not proof that its private archive
            // exists: applying again must repair this exact R45 failure state.
            inspection.Config.SmokeEnabled=true;inspection.Config.SmokeTargetMod="bf2";inspection.Config.SmokeUserNames="";
            settingsDraft.SmokeEnabled=true;settingsDraft.SmokeTargetMod="bf2";settingsDraft.SmokeUserNames="";
            PublishSmokeObservation(ReadSmokeObservation(inspectedPhysicalPath,"bf2","",true));
            check(!SmokeDraftChanged()&&observedSmokePending&&Pending(row)&&observedSmokeStatus.Contains("尚未准备"),"saved-on-missing-resource-is-pending");
            UpdateActions();check(smokeResourceStatus.Visible&&smokeResourceStatus.Text.Contains("尚未准备"),"missing-resource-is-visible");
            calls.Clear();ExecuteSmokeChange(SmokeDraftChanged()||ReadSmokeObservation(inspectedPhysicalPath,"bf2","",true).Pending,true,"bf2","",true,"bf2","",guard,resources,commit);
            check(String.Join("|",calls)=="settings|resource:bf2::True","apply-repairs-missing-resource-without-setting-change");
            smokeResourceApply=null;return passed;
        }
        public object TestFarBotCollisionUi(){
            var passed=new System.Collections.Generic.List<string>();
            Action<bool,string> check=(ok,name)=>{if(!ok)throw new Exception("Far Bot UI test: "+name);passed.Add(name);};
            ShowInTaskbar=false;Opacity=0;StartPosition=FormStartPosition.Manual;Location=new Point(-32000,-32000);Show();Application.DoEvents();processTimer.Stop();
            check(Ready,"owned-fixture-ready");SelectWorkspaceFeature("ai-enhancement");int aiRow=FeatureUiRows.Index("ai-enhancement");
            check(farBotCollisionPrecision.Visible&&farBotCollisionPrecision.Enabled&&!DraftSettings().FarBotCollisionPrecisionEnabled,"default-off-visible");
            check(farBotCollisionHint.Text.Contains("本地玩家 50 米")&&farBotCollisionHint.Text.Contains("站立 Bot")&&farBotCollisionHint.Text.Contains("细障碍"),"impact-scope-explained");
            farBotCollisionPrecision.Checked=true;check(DraftSettings().FarBotCollisionPrecisionEnabled&&Pending(aiRow)&&!DraftSettings().AiAsyncEnabled,"draft-enabled-and-pending-independent-async");
            EditWorkspaceChoiceForVerification(aiRow,0);check(farBotCollisionPrecision.Enabled&&DraftSettings().FarBotCollisionPrecisionEnabled&&!DraftSettings().AiEnhancementEnabled,"independent-of-ai-master");
            SelectWorkspaceFeature("slide");SelectWorkspaceFeature("ai-enhancement");check(DraftSettings().FarBotCollisionPrecisionEnabled,"draft-preserved-after-row-navigation");
            defaults.PerformClick();check(!DraftSettings().FarBotCollisionPrecisionEnabled,"restore-ai-default-clears-precision");
            Hide();return new{Passed=passed.Count,Cases=passed};
        }
#endif
    }
}
