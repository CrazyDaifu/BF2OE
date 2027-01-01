using System;
using System.Collections.Generic;
using System.Drawing;
using System.Globalization;
using System.Linq;
using System.Windows.Forms;

namespace BF2Patcher {
    public sealed partial class MainForm {
        sealed class WorkspaceReviewItem {
            internal string Key, Feature, Title, Before, After, Note;
            internal SettingDefinition Field;
            internal bool CanUndo;
        }

        readonly List<WorkspaceReviewItem> workspaceChanges = new List<WorkspaceReviewItem>();
        ListView workspaceReviewList;
        Label workspaceReviewHeading, workspaceReviewSummary, workspaceReviewSelection;
        Button workspaceReviewLocate, workspaceReviewUndo;
        bool workspaceReviewOtherWork;

        int WorkspaceChangeCount { get { return workspaceChanges.Count; } }
        bool WorkspaceOnlySavedSmokeWork { get { return Ready&&observedSmokePending&&WorkspaceChangeCount==0&&!workspaceReviewOtherWork; } }
        bool WorkspaceReviewRetriesSavedSmoke { get { return workspaceSmokeReview||(!workspaceRepairAudio&&WorkspaceOnlySavedSmokeWork); } }
        bool WorkspaceReviewHasApplyWork {
            get { return Ready&&(workspaceSmokeReview||WorkspaceChangeCount>0||workspaceReviewOtherWork||observedSmokePending); }
        }
        int WorkspaceGroupChangeCount(WorkspaceGroup group) {
            return workspaceChanges.Count(item=>WorkspaceGroupForFeature(item.Feature)==group);
        }

        Control BuildWorkspaceReview() {
            var panel=new TableLayoutPanel {
                Name="workspaceReview", Dock=DockStyle.Fill, ColumnCount=1, RowCount=4,
                Margin=Padding.Empty, Padding=new Padding(16,10,16,10), BackColor=WorkspacePaperColor
            };
            panel.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));
            panel.RowStyles.Add(new RowStyle(SizeType.AutoSize));
            panel.RowStyles.Add(new RowStyle(SizeType.AutoSize));
            panel.RowStyles.Add(new RowStyle(SizeType.Percent,100));
            panel.RowStyles.Add(new RowStyle(SizeType.AutoSize));
            workspaceReviewHeading=new Label {
                Name="workspaceReviewHeading", Text=UiLanguage.Translate("确认待应用项"), AutoSize=true, Font=new Font(Font,FontStyle.Bold),
                ForeColor=WorkspaceNavColor, Margin=new Padding(0,2,0,6)
            };
            panel.Controls.Add(workspaceReviewHeading,0,0);
            workspaceReviewSummary=new Label { Name="workspaceReviewSummary", AutoSize=true, Dock=DockStyle.Fill, Margin=new Padding(0,0,0,8) };
            panel.Controls.Add(workspaceReviewSummary,0,1);
            workspaceReviewList=new ListView {
                Name="workspaceReviewList", AccessibleName=UiLanguage.Translate("磁盘与待应用项差异"), Dock=DockStyle.Fill,
                View=View.Details, FullRowSelect=true, MultiSelect=false, HideSelection=false, HeaderStyle=ColumnHeaderStyle.Nonclickable,
                ShowItemToolTips=true, BackColor=Color.White, Margin=Padding.Empty
            };
            foreach(string heading in new[]{UiLanguage.Translate("项目"),UiLanguage.Translate("磁盘已读值"),UiLanguage.Translate("应用草稿值"),UiLanguage.Translate("说明")})workspaceReviewList.Columns.Add(heading);
            workspaceReviewList.Resize+=(s,e)=>SizeWorkspaceReviewColumns();
            workspaceReviewList.SelectedIndexChanged+=(s,e)=>UpdateWorkspaceReviewSelection();
            workspaceReviewList.ItemActivate+=(s,e)=>LocateWorkspaceReviewSelection();
            panel.Controls.Add(workspaceReviewList,0,2);
            var actions=new FlowLayoutPanel {
                Dock=DockStyle.Fill, AutoSize=true, WrapContents=true, Margin=new Padding(0,6,0,0)
            };
            workspaceReviewLocate=new Button { Name="workspaceReviewLocate", Text=UiLanguage.Translate("定位到功能"), AutoSize=true, Enabled=false };
            workspaceReviewUndo=new Button { Name="workspaceReviewUndo", Text=UiLanguage.Translate("撤销所选草稿"), AutoSize=true, Enabled=false };
            workspaceReviewLocate.Click+=(s,e)=>LocateWorkspaceReviewSelection();
            workspaceReviewUndo.Click+=(s,e)=>UndoWorkspaceReviewSelection();
            workspaceReviewSelection=new Label {
                Name="workspaceReviewSelection", AutoSize=true, ForeColor=Color.DimGray, Margin=new Padding(3,6,0,0)
            };
            actions.Controls.Add(workspaceReviewLocate);
            actions.Controls.Add(workspaceReviewUndo);
            actions.SetFlowBreak(workspaceReviewUndo,true);
            actions.Controls.Add(workspaceReviewSelection);
            panel.Controls.Add(actions,0,3);
            SizeWorkspaceReviewColumns();
            return panel;
        }

        void SizeWorkspaceReviewColumns() {
            int available=Math.Max(80,workspaceReviewList.ClientSize.Width-SystemInformation.VerticalScrollBarWidth-4);
            int[] weights={34,20,20,26};
            for(int i=0;i<weights.Length;i++)workspaceReviewList.Columns[i].Width=available*weights[i]/100;
            if(workspaceReviewSelection!=null)workspaceReviewSelection.MaximumSize=new Size(Math.Max(80,available-8),0);
        }

        WorkspaceReviewItem SelectedWorkspaceReviewItem {
            get {
                return workspaceReviewList!=null&&workspaceReviewList.SelectedItems.Count>0
                    ?workspaceReviewList.SelectedItems[0].Tag as WorkspaceReviewItem:null;
            }
        }

        void UpdateWorkspaceReviewSelection() {
            if(workspaceReviewLocate==null)return;
            var row=SelectedWorkspaceReviewItem;
            bool enabled=!applyInProgress&&Ready&&row!=null;
            workspaceReviewLocate.Enabled=enabled&&row.Feature!=null;
            workspaceReviewUndo.Enabled=enabled&&row.CanUndo;
            workspaceReviewSelection.Text=workspaceReviewUndo.Enabled?WorkspaceUndoNote(row):row==null?"":row.Note;
        }

        string WorkspaceUndoNote(WorkspaceReviewItem row) {
            var after=WorkspaceDraftAfterUndo(row.Field);
            var changes=new List<string>();
            foreach(var field in SettingsRegistry.Fields){
                if(field.Key==row.Key||!ShowsWorkspaceSetting(field.Key))continue;
                object before=field.Get(settingsDraft),next=field.Get(after);
                if(Object.Equals(before,next))continue;
                string feature=WorkspaceFeatureForField(field);
                var nativeRow=FeatureUiRows.All.FirstOrDefault(x=>x.Key==feature);
                    changes.Add(WorkspaceReviewTitle(field,nativeRow)+" ("+WorkspaceReviewValue(field,nativeRow,before)
                    +" → "+WorkspaceReviewValue(field,nativeRow,next)+")");
            }
            if(changes.Count>0)return UiLanguage.Translate("撤销还会修改 ")+String.Join(UiLanguage.IsEnglish?", ":"、",changes)+(UiLanguage.IsEnglish?".":"。");
            return Object.Equals(row.Field.Get(settingsDraft),row.Field.Get(after))?UiLanguage.Translate("撤销后草稿没有变化。"):row.Note;
        }

        void LocateWorkspaceReviewSelection() {
            var row=SelectedWorkspaceReviewItem;
            if(applyInProgress||!Ready||row==null||row.Feature==null)return;
            SelectWorkspaceFeature(row.Feature);
            string visible=WorkspaceVisibleFeatureKey(row.Feature);
            if(visible==QuickEquipmentDialog.Key)ShowQuickEquipmentParameters(row.Feature);
            else if(IsWorkspaceLensFeature(visible))ShowLensEffectsParameters(visible);
            else if(visible==WeaponActionModule.Key&&WeaponActionModule.Contains(row.Feature))ShowWeaponActionsParameters(row.Feature);
        }

        void UndoWorkspaceReviewSelection() {
            var row=SelectedWorkspaceReviewItem;
            if(applyInProgress||!Ready||row==null||!row.CanUndo)return;
            var draft=WorkspaceDraftAfterUndo(row.Field);
            bool previousSync=syncing;
            syncing=true;
            try{LoadTargetDraft(draft);}
            finally{syncing=previousSync;}
            UpdateActions();
            workspaceReviewList.Focus();
        }

        Settings WorkspaceDraftAfterUndo(SettingDefinition field) {
            var draft=DraftSettings();
            var baseline=inspection.Config;
            if(field.Key=="ai.async.enabled"||field.Key=="bot-affinity.enabled"){
                SettingsRegistry.SetAiComputeMode(draft,field.Key=="ai.async.enabled"?"ai-async":"bot-affinity",(bool)field.Get(baseline));
            }else{
                field.Set(draft,field.Get(baseline));
                if(field.Key=="quick-grenade.enabled"){
                    draft.GrenadeReturn=draft.QuickGrenade;
                    if(!draft.QuickGrenade)draft.QuickFast=false;
                }
                if(field.Key=="quick-melee.enabled"&&!draft.QuickMelee)draft.MeleeFast=false;
                if(field.Key=="fullscreen-native-error.enabled"||field.Key=="missing-texture-fallback.enabled")
                    draft.SetFullscreenErrorHandling(baseline.FullscreenErrorHandlingEnabled);
                if((field.Key=="real-equipment-drop.physics-duration-ms"||field.Key=="real-equipment-drop.total-duration-ms")&&
                    !draft.HasValidEquipmentDropDurations)
                    draft.CopyEquipmentDropDurations(baseline);
                if((field.Key=="infantry-vault.min-height-mm"||field.Key=="infantry-vault.max-height-mm")&&
                    !draft.HasValidVaultHeightRange)
                    draft.CopyVaultHeightRange(baseline);
            }
            return draft;
        }

        void RefreshWorkspaceReview() {
            workspaceChanges.Clear();
            workspaceReviewOtherWork=false;
            var maintenance=new List<WorkspaceReviewItem>();
            if(Ready){
                var draft=DraftSettings();
                var baseline=inspection.Config;
                foreach(var field in SettingsRegistry.Fields){
                    object original=field.Get(baseline),next=field.Get(draft);
                    if(Object.Equals(original,next)||!ShowsWorkspaceSetting(field.Key))continue;
                    string feature=WorkspaceFeatureForField(field);
                    var nativeRow=FeatureUiRows.All.FirstOrDefault(x=>x.Key==feature);
                    string before=WorkspaceReviewValue(field,nativeRow,original);
                    string after=WorkspaceReviewValue(field,nativeRow,next);
                    string note=field.Key=="ai.async.enabled"||field.Key=="bot-affinity.enabled"?UiLanguage.Translate("两种 AI 计算模式互斥"):UiLanguage.Translate("草稿修改");
                    if(before==after)note+=UiLanguage.Translate("，内容有变化");
                    workspaceChanges.Add(new WorkspaceReviewItem{
                        Key=field.Key,Feature=feature,Field=field,Title=WorkspaceReviewTitle(field,nativeRow),
                        Before=before,After=after,Note=note,CanUndo=true
                    });
                }
                if(!workspaceSmokeReview){
                    if(inspection.RequiresRebuild)maintenance.Add(ReviewOperation("upgrade",null,UiLanguage.Translate("更新 BF2OE 实现"),UiLanguage.Translate("现有实现"),UiLanguage.Translate("本版实现"),UiLanguage.Translate("确认后按当前草稿，从内置原版重建 BF2.exe。")));
                    if(observedLayoutPending)maintenance.Add(ReviewOperation("layout",null,UiLanguage.Translate("整理 BF2OE 资源目录"),UiLanguage.Translate("待整理"),UiLanguage.Translate("核对并整理"),UiLanguage.Translate("确认后整理当前安装的受管配套资源。")));
                    if(workspaceRepairAudio)maintenance.Add(ReviewOperation("audio","audio-enhancement",UiLanguage.Translate("升级／修复音频组件"),UiLanguage.Translate("当前音频组件"),UiLanguage.Translate("更新配套文件"),UiLanguage.Translate("继续前如涉及覆盖，会按原流程确认。")));
                    var hud=inspection.Snapshot!=null&&HudBackendResources.Pending(inspection.Snapshot,inspection.Config.HudWidescreenMode);
                    if(hud&&!observedLayoutPending&&workspaceChanges.All(x=>x.Key!="hud-widescreen.mode"))
                        maintenance.Add(ReviewOperation("hud","hud-widescreen",UiLanguage.Translate("核对宽屏 HUD 组件"),UiLanguage.Translate("资源待应用"),UiLanguage.Translate("同步组件"),UiLanguage.Translate("沿用当前 HUD 方案，核对受管资源。")));
                    // Some existing resource and default-normalization paths are
                    // pending without a changed setting. Preserve their Apply path.
                    if(maintenance.Count==0&&workspaceChanges.Count==0&&otherPendingCount>0)
                        maintenance.Add(ReviewOperation("resources",null,UiLanguage.Translate("更新当前设置及配套文件"),UiLanguage.Translate("待应用"),UiLanguage.Translate("依照磁盘与草稿核对"),UiLanguage.Translate("确认后同步当前方案所需的设置与配套文件。")));
                }
                workspaceReviewOtherWork=maintenance.Count>0;
                if(workspaceSmokeReview||observedSmokePending||SmokeDraftChanged()) {
                    bool saved=workspaceSmokeReview||!SmokeDraftChanged();
                    string mod=(saved?inspection.Config.SmokeEnabled:draft.SmokeEnabled)?UiLanguage.Translate("已安装模组"):inspection.Config.SmokeTargetMod;
                    string resourceNote=saved?UiLanguage.Translate("使用已保存的全局名称和过滤条件，检查已安装模组。"):UiLanguage.Translate("按应用顺序处理资源，回读分别报告配置与资源结果。");
                    var impact=saved?"":SmokeCloseImpact(inspection.Config.SmokeEnabled,inspection.Config.SmokeTargetMod,draft.SmokeEnabled,draft.SmokeTargetMod);
                    maintenance.Add(ReviewOperation("smoke","smoke",saved?UiLanguage.Translate("重试已保存的烟雾资源"):UiLanguage.Translate("应用烟雾资源"),
                        saved?observedSmokeStatus:inspection.Config.SmokeTargetMod,mod,resourceNote+impact));
                }
            }
            if(workspaceReviewList==null||!workspaceReviewOpen)return;
            bool smokeOnly=WorkspaceReviewRetriesSavedSmoke;
            workspaceReviewHeading.Text=smokeOnly?UiLanguage.Translate("核对烟雾资源"):WorkspaceChangeCount>0?UiLanguage.Translate("确认待应用项"):UiLanguage.Translate("核对待处理维护");
            workspaceReviewSummary.Text=smokeOnly?UiLanguage.Translate("本次只处理磁盘已保存的烟雾资源，其他草稿仍保留。")
                :!Ready?UiLanguage.Translate("等待可信的磁盘回读，或返回编辑查看当前安装。")
                :WorkspaceChangeCount==0?maintenance.Count+UiLanguage.Translate(" 项待处理维护")
                :WorkspaceChangeCount+UiLanguage.Translate(" 个设置字段 · ")+maintenance.Count+UiLanguage.Translate(" 项独立操作");
            var rows=smokeOnly?maintenance:workspaceChanges
                .OrderBy(x=>WorkspaceGroupForFeature(x.Feature)).ThenBy(x=>x.Feature,StringComparer.Ordinal)
                .Concat(maintenance).ToList();
            string key=SelectedWorkspaceReviewItem==null?null:SelectedWorkspaceReviewItem.Key;
            int selected=workspaceReviewList.SelectedIndices.Count>0?workspaceReviewList.SelectedIndices[0]:0;
            workspaceReviewList.BeginUpdate();
            try{
                workspaceReviewList.Items.Clear();
                foreach(var row in rows){
                    var item=new ListViewItem(new[]{row.Title,row.Before,row.After,row.Note}){Tag=row,
                        ToolTipText=row.Title+Environment.NewLine+row.Before+" → "+row.After+Environment.NewLine+row.Note};
                    if(row.CanUndo)item.SubItems[2].ForeColor=WorkspaceAccentColor;
                    if(row.CanUndo)item.UseItemStyleForSubItems=false;
                    workspaceReviewList.Items.Add(item);
                }
                if(rows.Count>0){
                    int match=rows.FindIndex(item=>item.Key==key);
                    if(match<0)match=Math.Min(selected,rows.Count-1);
                    workspaceReviewList.Items[match].Selected=true;
                    workspaceReviewList.Items[match].Focused=true;
                    if(workspaceReviewList.IsHandleCreated)workspaceReviewList.Items[match].EnsureVisible();
                }
            }
            finally{workspaceReviewList.EndUpdate();}
            UpdateWorkspaceReviewSelection();
        }

        static WorkspaceReviewItem ReviewOperation(string key,string feature,string title,string before,string after,string detail) {
            return new WorkspaceReviewItem {Key=key,Feature=feature,Title=title,Before=before,After=after,Note=detail};
        }

        static bool ShowsWorkspaceSetting(string key){
            return key!="legacy.quick-grenade.return-alias"&&key!="lens.fov-transition-ms";
        }
        static string WorkspaceFeatureForField(SettingDefinition field) {
            if(field.Key.StartsWith("equipment-lifecycle.generic-holster.",StringComparison.Ordinal))return "generic-holster";
            if(field.Key=="handheld-ammo.counting-mode")return "handheld-ammo-counting";
            if(Settings.IsLensRegionParameter(field))return WorkspaceLensRegionKey;
            if(Settings.IsLensThermalParameter(field)||Settings.IsLensEnemyHighlightParameter(field))return WorkspaceLensPostProcessKey;
            switch(field.Feature){
                case "hold-aim;hybrid-aim":return "aim";
                case "toggle-sprint;hybrid-sprint":return "sprint";
                case "toggle-crouch;hybrid-crouch":return "crouch";
                case "diagonal-sprint;omni-sprint":return "direction";
                case "slide;prone-dive":return "slide";
                default:return field.Feature;
            }
        }

        static string WorkspaceReviewValue(SettingDefinition field,FeatureUiRow nativeRow,object value) {
            if(value is bool){
                if(field.Key=="weapon-multi-zoom.wheel-discard-excess")return (bool)value?UiLanguage.Translate("开启"):UiLanguage.Translate("关闭");
                if(field.Feature=="quick-fast"||field.Feature=="melee-fast")return (bool)value?UiLanguage.Translate("利落节奏"):UiLanguage.Translate("原版节奏");
                return (bool)value?UiLanguage.Translate("开启"):UiLanguage.Translate("关闭");
            }
            if(value is string) {
                string text=(string)value;
                if(field.Key=="custom-kit.editor-document"||field.Key=="custom-kit.unlock-rules")return text.Length==0?UiLanguage.Translate("空"):UiLanguage.Translate("已配置（")+text.Length+UiLanguage.Translate(" 字符）");
                if(field.Key=="smoke.user-names"){
                    return SmokeNamesDocument.Summary(text,UiLanguage.IsEnglish);
                }
                return String.IsNullOrEmpty(text)?UiLanguage.Translate("空"):text;
            }
            if(!(value is int))return Convert.ToString(value,CultureInfo.CurrentCulture);
            int number=(int)value;
            string key=field.Key;
            if(key=="hud-widescreen.mode")return number==0?UiLanguage.Translate("关闭"):number==1?UiLanguage.Translate("旧原生修正"):UiLanguage.Translate("统一纠正后端");
            if(key=="handheld-ammo.counting-mode")return number==0?UiLanguage.Translate("原版弹匣计数"):UiLanguage.Translate("子弹总数计数");
            if(key=="chamber.capacity-threshold"||key=="chamber.capacity-maximum")return number.ToString(CultureInfo.CurrentCulture)+UiLanguage.Translate(" 发");
            if(key=="modern-reload.fast-reuse-percent")return (number/100m).ToString("0.00",CultureInfo.CurrentCulture)+UiLanguage.Translate(" 倍");
            if(key=="lens.thermal-palette")return UiLanguage.Translate(LensEffectsDialog.ThermalPaletteName(number));
            if(key=="weapon-multi-zoom.key")return WeaponActionsDialog.ZoomKeyLabel(number);
            if(key=="weapon-multi-zoom.wheel-threshold")return number.ToString(CultureInfo.CurrentCulture)+UiLanguage.Translate(" 格");
            if(key=="weapon-multi-zoom.wheel-step-wait-ms")return (number/1000m).ToString("0.00",CultureInfo.CurrentCulture)+UiLanguage.Translate(" 秒");
            if(nativeRow!=null&&(key.EndsWith(".mode",StringComparison.Ordinal)||key=="movement.sprint-direction-mode")&&
                key!="crawl.mode"&&number>=0&&number<nativeRow.Choices.Length)
                return UiLanguage.Translate(nativeRow.Choices[number]);
            if(key.EndsWith("-millidegrees",StringComparison.Ordinal))return (number/1000m).ToString("0.###",CultureInfo.CurrentCulture)+"°";
            if(key.EndsWith("-milli-mps",StringComparison.Ordinal))return (number/1000m).ToString("0.###",CultureInfo.CurrentCulture)+" m/s";
            if(key.EndsWith("-permille",StringComparison.Ordinal))return (number/1000m).ToString("0.###",CultureInfo.CurrentCulture)+" ×";
            if(key.EndsWith("-percent",StringComparison.Ordinal))return number+"%";
            if(key.EndsWith("-ms",StringComparison.Ordinal))return number+UiLanguage.Translate(" 毫秒");
            if(key.EndsWith("-mm",StringComparison.Ordinal))return number+UiLanguage.Translate(" 毫米");
            if(key.EndsWith("-mps",StringComparison.Ordinal))return number+" m/s";
            if(key.EndsWith("-color",StringComparison.Ordinal))return "#"+number.ToString("X6",CultureInfo.InvariantCulture);
            return number.ToString(CultureInfo.CurrentCulture);
        }

        static string WorkspaceReviewTitle(SettingDefinition field,FeatureUiRow row) {
            if(field.Feature==WorkspaceDebugHotkeysKey)return UiLanguage.Translate(WorkspaceDebugHotkeysName);
            if(field.Key=="equipment-lifecycle.generic-holster.enabled")return UiLanguage.Translate(row.Name);
            if(field.Feature=="quick-fast"||field.Feature=="melee-fast"){
                string action=QuickEquipmentDialog.IsMelee(field.Feature)?UiLanguage.Translate("快速近战"):UiLanguage.Translate("快速投雷");
                string phase=field.Key.Substring(field.Key.LastIndexOf('.')+1);
                string phaseLabel;
                return action+" · "+(phase=="enabled"?UiLanguage.Translate("动作节奏"):workspaceReviewSuffixNames.TryGetValue(phase,out phaseLabel)?UiLanguage.Translate(phaseLabel):field.PropertyName);
            }
            if(field.Key=="lens.region-recognition-enabled")return UiLanguage.Translate(WorkspaceLensRegionName);
            if(field.Key=="lens.ads-reticle-clip-enabled")return UiLanguage.Translate(WorkspaceLensRegionName)+UiLanguage.Translate(" · 瞄准时 HUD 准星仅在镜片内显示");
            if(field.Key=="handheld-ammo.counting-mode")return UiLanguage.Translate(row.Name);
            if(field.Key=="weapon-multi-zoom.key")return UiLanguage.Translate(row.Name)+UiLanguage.Translate(" · 变焦按键");
            if(field.Key=="weapon-multi-zoom.wheel-threshold")return UiLanguage.Translate(row.Name)+UiLanguage.Translate(" · 滚轮阈值");
            if(field.Key=="weapon-multi-zoom.wheel-discard-excess")return UiLanguage.Translate(row.Name)+UiLanguage.Translate(" · 丢弃切档超出部分");
            if(field.Key=="weapon-multi-zoom.wheel-step-wait-ms")return UiLanguage.Translate(row.Name)+UiLanguage.Translate(" · 切档等待");
            if(field.Key=="movement.infinite-sprint-stamina")return UiLanguage.Translate(row.Name);
            if(field.Key=="ads-fov-timing.delay-percent")return UiLanguage.Translate(row.Name)+UiLanguage.Translate(" · 入瞄延后比例");
            if(Settings.IsLensEnemyHighlightParameter(field))return UiLanguage.Translate(WorkspaceLensPostProcessName)+UiLanguage.Translate(" · 敌人高亮颜色");
            string name=Settings.IsLensRegionParameter(field)?UiLanguage.Translate(WorkspaceLensRegionName):Settings.IsLensThermalParameter(field)?UiLanguage.Translate(WorkspaceLensPostProcessName)+UiLanguage.Translate(" · 热成像"):row==null?field.Feature:UiLanguage.Translate(row.Name);
            string label;
            if(workspaceReviewFieldNames.TryGetValue(field.Key,out label))return name+" · "+UiLanguage.Translate(label);
            string suffix=field.Key.Substring(field.Key.LastIndexOf('.')+1);
            if(workspaceReviewSuffixNames.TryGetValue(suffix,out label))return name+" · "+UiLanguage.Translate(label);
            if(field.Key==field.Feature+".enabled"||field.Key==field.Feature+".mode")return name;
            if(suffix.StartsWith("slot-",StringComparison.Ordinal)&&suffix.EndsWith("-mode",StringComparison.Ordinal)&&suffix.Length==11)
                return name+UiLanguage.Translate(" · 槽位 ")+suffix[5]+UiLanguage.Translate(" 方式");
            return name+" · "+field.PropertyName;
        }

        static readonly Dictionary<string,string> workspaceReviewSuffixNames=new Dictionary<string,string>(StringComparer.Ordinal){
            {"threshold-ms","按住判定时长"},{"duration-ms","时长"},{"speed-percent","速度倍率"},{"fov-percent","视野倍率"},
            {"percent","倍率"},{"return-percent","回切速度"},{"draw-percent","拔出速度"},{"recover-percent","恢复速度"},
            {"fast-reuse-percent","快换复用倍率"},
            {"launcher-x","入口水平位置"},{"launcher-y","入口垂直位置"},{"bot-mode","Bot 规则"},{"name-mode","名称样式"},
            {"panel-offset-x","面板水平偏移"},{"panel-offset-y","面板垂直偏移"},{"background-opacity","背景透明度"},
            {"background-color","背景颜色"},{"text-color","正文颜色"},{"header-color","标题背景颜色"},{"header-opacity","标题背景透明度"},
            {"sidebar-color","侧栏背景颜色"},{"sidebar-opacity","侧栏背景透明度"},{"slot-text-color","槽位文字颜色"},
            {"weapon-text-color","装备名称颜色"},{"meta-text-color","次要信息颜色"},{"hint-text-color","提示颜色"},{"action-text-color","操作文字颜色"},
            {"include-enemy-equipment","可选敌方装备"},{"restrict-class","限制装备类型"},{"editor-document","界面配置"},{"unlock-rules","解锁与 Python 规则"},
            {"offset-x-mm","水平偏移"},{"offset-y-mm","竖直偏移"},{"offset-z-mm","深度偏移"},{"enter-percent","进入轮盘阈值"},{"exit-percent","退出轮盘阈值"},
            {"plane-percent","平面补偿"},{"depth-percent","深度补偿"},{"roll-percent","滚转补偿"},{"roll-cap-millidegrees","滚转上限"},
            {"anti-clip-plane-mm","防穿模平面阈值"},{"anti-clip-depth-mm","防穿模深度阈值"},{"blend-ms","补偿过渡"},
            {"anti-clip-enabled","换弹防穿模"},{"anti-clip-angle-cap-millidegrees","防穿模角度上限"},
            {"physics-duration-ms","物理运动时间"},{"total-duration-ms","装备包寿命"},{"mass-milli","质量"},{"up-velocity-milli","向上速度"},
            {"side-velocity-milli","侧向速度"},{"spin-gain-milli","旋转倍率"},{"natural-motion-enabled","自然掉落运动"},
            {"vertical-speed-milli-mps","竖直速度"},{"horizontal-cap-milli-mps","水平速度上限"},{"camera-height-percent","视点高度"},
            {"shared-trigger-speed-milli-mps","滑铲／飞扑触发速度"},{"shared-impact-speed-mps","着地冲击速度阈值"},
            {"fuel-ms","燃料时长"},{"recharge-ms","充能时间"},{"recharge-delay-ms","开始充能延迟"},{"rise-percent","上升推力倍率"},
            {"horizontal-speed","水平速度"},{"turn-ms","转向时间"},{"fast-fall-acceleration","快速下降加速度"},
            {"delay-ms","回血等待"},{"segment-ms","每段回血时间"},{"delay-percent","FOV 延后比例"},{"budget-factor-permille","AI 更新预算倍率"},
            {"debug-enabled","AI 异步诊断"},{"target-mod","烟雾目标模组"},{"user-names","烟雾名称清单"},
            {"magnification-permille","镜内放大倍率"},{"minimum-magnification-permille","最低镜内放大倍率"},{"region-scale-percent","镜片范围缩放"},
            {"fov-compensation-percent","FOV 补偿强度"},{"mask-refresh-frames","遮罩刷新帧数"},
            {"mask-resolution-mode","遮罩分辨率"},{"spatial-edge-transition-percent","镜片边缘过渡"},{"final-magnification-coefficient-permille","最终放大系数"},
            {"maximum-component-extent-percent","候选最大范围"},{"default-lowering-mm","侧瞄下移"},{"default-max-magnification-permille","侧瞄倍率上限"},
            {"default-roll-millidegrees","侧瞄滚转"},{"default-horizontal-mm","侧瞄水平偏移"},{"capacity-threshold","排除的低弹匣容量"},{"capacity-maximum","弹匣容量上限"},
            {"counting-mode","手持武器弹药计数"},{"pitch-millidegrees","收枪俯仰"},{"ads-roll-millidegrees","瞄准收枪滚转"},{"screen-roll-millidegrees","屏幕滚转"},
            {"lowering-mm","收枪下沉距离"},{"retreat-mm","收枪后移距离"},{"rotation-lead-percent","收枪旋转提前量"},{"lowering-exponent","下沉加速度曲线"},
            {"retreat-exponent","后移加速度曲线"},{"first-deploy-trigger-mode","首次拔枪触发情形"},{"default-direction-limit-enabled","限制侧瞄方向差"},
            {"default-direction-limit-millidegrees","侧瞄方向差上限"},{"default-crosshair-enabled","侧瞄默认准星"}
        };

        static readonly Dictionary<string,string> workspaceReviewFieldNames=new Dictionary<string,string>(StringComparer.Ordinal){
            {"input.aim.mode","操作方式"},{"input.sprint.mode","操作方式"},{"input.crouch.mode","操作方式"},
            {"movement.sprint-direction-mode","方向方案"},{"crawl.mode","默认方案"},
            {"equipment-lifecycle.generic-holster.duration-ms","时长"},
            {"ai.follow.enabled","Bot 增强跟随"},{"ai.trajectory.enabled","Bot 弹道预测优化"},{"ai.async.enabled","AI 异步寻路"},{"ai.collision.far-bot.enabled","远距 Bot 碰撞精度优化"},
            {"smoke.start-delay-ms","烟雾延迟开启（毫秒）"},{"smoke.end-lead-ms","烟雾提前关闭（毫秒）"},{"smoke.min-lifetime-ms","烟雾总寿命下限（毫秒）"},{"smoke.min-axis-mm","烟雾各轴尺寸下限（毫米）"},{"smoke.mesh-radius-meters","烟雾网格距离（米）"},{"smoke.enabled","烟雾遮蔽"},{"lens.preserve-details.enabled","保留镜片细节"},{"lens.fov-coupling.enabled","镜片 FOV 联动"},
            {"lens.disable-mod-postprocess-zoom.enabled","屏蔽模组后处理放大"},{"health-regen.kill-skip-delay.enabled","击杀跳过回血等待"},
            {"lens.maximum-component-extent-percent","镜片尺寸上限"},{"lens.region-scale-percent","作用范围缩放"},
            {"lens.spatial-edge-transition-percent","内侧过渡宽度"},{"lens.mask-refresh-frames","遮罩刷新间隔"},
            {"lens.mask-resolution-mode","遮罩分辨率"},{"lens.magnification-permille","镜内放大倍率"},
            {"lens.minimum-magnification-permille","武器放大触发倍率"},{"lens.final-magnification-coefficient-permille","最终放大系数"},
            {"lens.fov-compensation-percent","FOV 补偿强度"},
            {"lens.thermal-palette","色板"},{"lens.thermal-contrast-percent","背景对比度"},
            {"lens.thermal-strength-percent","热源强度"},{"lens.thermal-detail-percent","细节强度"},
            {"lens.thermal-enemy-only","只显示敌方"},
            {"infantry-vault.min-height-mm","最低障碍高度"},{"infantry-vault.max-height-mm","最高障碍高度"},
            {"infantry-vault.reach-mm","向前探测距离"},{"infantry-vault.landing-rise-mm","越墙后最大升高"},{"infantry-vault.landing-drop-mm","越墙后最大下降"},
            {"infantry-vault.hand-shift-mm","右手侧移距离"},{"infantry-vault.hand-lower-mm","右手下移距离"},{"infantry-vault.hand-retreat-mm","右手后移距离"},
            {"infantry-vault.hand-dip-millidegrees","右手下压角度"},{"infantry-vault.hand-raise-millidegrees","右手上抬角度"},{"infantry-vault.hand-roll-millidegrees","右手滚转角度"}
        };
    }
}
