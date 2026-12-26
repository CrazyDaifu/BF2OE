using System;
using System.IO;
using System.Linq;
using System.Collections.Generic;
using System.Drawing;
using System.Windows.Forms;


namespace BF2Patcher {
 public sealed partial class MainForm {
    static void ExpectReview(bool condition,string name){
        if(!condition)throw new Exception(name);
    }
    public static void CheckRows(string root){
        var stock=new Settings();
        var rules=new System.Web.Script.Serialization.JavaScriptSerializer().DeserializeObject(
            File.ReadAllText(Path.Combine(root,"rules.json"))) as Dictionary<string,object>;
        foreach(var rule in rules){
            var predicate=(Dictionary<string,object>)rule.Value;
            var field=SettingsRegistry.Fields.Single(f=>f.Key==(string)predicate["key"]);
            bool equal=predicate.ContainsKey("eq");
            object expected=predicate[equal?"eq":"ne"];
            object[] samples=field.TypeName=="bool"?new object[]{false,true}:
                new object[]{field.Minimum,field.Maximum,field.DefaultValue,expected};
            foreach(var sample in samples){
                if(!field.Accept(sample))continue;
                var draft=stock.Clone();
                field.Set(draft,sample);
                var normalized=draft.Clone();
                SettingsRegistry.NormalizeFixedFeatures(normalized);
                ExpectReview(SettingsRegistry.FeatureEnabled(rule.Key,draft)==
                    (Equals(field.Get(normalized),expected)==equal),"predicate "+rule.Key);
            }
        }
        Console.WriteLine("Checked {0} feature predicates",rules.Count);
        var sha=new string('a',64);
        var producer=new ProducerIdentity(ReleaseInfo.ProgramVersion,SettingsRegistry.ConfigVersion,sha,
            EmbeddedStock.Sha256,SettingsRegistry.Digest,sha);
        var fixturePath=typeof(MainForm).Assembly.Location;
        var image=File.ReadAllBytes(fixturePath);
        using(var form=new MainForm(String.Empty)){
            form.processTimer.Stop();
            ExpectReview(form.Text.Contains(ReleaseInfo.CandidateRevision)&&
                !form.Text.Contains(ReleaseInfo.ProgramVersion),"main title revision");
            form.inspectedPath=form.target.Text;
            form.inspection=new FeatureInspection{Supported=true,Config=stock};
            CheckThermalEnemyOnly(form,stock,image,producer);
            foreach(string key in new[]{"aim","sprint","crouch","ads-speed","ads-mouse","modern-reload","ads-fov-timing"}){
                int row=FeatureUiRows.Index(key);
                form.settingsDraft=stock.Clone();
                form.SetDraftThreshold(row,0);
                form.ResetDraftRow(row);
                ExpectReview(SettingsRegistry.Equal(stock,form.settingsDraft),"threshold "+key);
            }
            var groups=new[]{Settings.AiParameters,Settings.GestureParameters,Settings.SlideParameters,
                Settings.DiveParameters,Settings.HealthParameters,Settings.JetpackParameters};
            int[] counts={7,5,6,7,3,7};
            string[] rows={"ai-enhancement","radial-gestures","slide","prone-dive","health-regen","jetpack"};
            for(int i=0;i<groups.Length;i++){
                var group=groups[i];
                int row=FeatureUiRows.Index(rows[i]);
                ExpectReview(group.Length==counts[i],rows[i]);
                foreach(var field in group){
                    var draft=form.settingsDraft=stock.Clone();
                    object original=field.Get(stock);
                    object other=original is bool?(object)!(bool)original:
                        ((int)original==field.Maximum?field.Minimum:field.Maximum);
                    field.Set(draft,other);
                    ExpectReview(form.Pending(row)&&!draft.ParametersEqual(stock,group),"pending "+field.Key);
                    ExpectReview(SettingsRegistry.Equal(stock,form.WorkspaceDraftAfterUndo(field)),"undo "+field.Key);
                    var frozen=new ValidatedSettings(draft);
                    form.ResetDraftRow(row);
                    ExpectReview(!form.Pending(row)&&SettingsRegistry.Equal(stock,draft),"reset "+field.Key);
                    var saved=SettingsRecord.Append(image,frozen,producer);
                    var read=SettingsRecord.Read(saved);
                    ExpectReview(read.Report.Source=="current"&&Equals(field.Get(read.Copy()),other),"record "+field.Key);
                    saved[saved.Length-1]^=1;
                    ExpectReview(SettingsRecord.Read(saved).Report.Source!="current","damaged record "+field.Key);
                }
            }
        }
        using(var errorMonitor=new FullscreenErrorForm(fixturePath,root))
        using(var stateMonitor=new RuntimeDiagnosticsDialog(fixturePath,root)){
            ExpectReview(errorMonitor.Text.EndsWith(" — "+ReleaseInfo.CandidateRevision,StringComparison.Ordinal),
                "error diagnostic title revision");
            ExpectReview(stateMonitor.Text.EndsWith(" — "+ReleaseInfo.CandidateRevision,StringComparison.Ordinal),
                "state monitor title revision");
        }
        var order=new List<string>();
        var smoke=ExecuteSmokeChange(true,false,"bf2","",true,"bf2","",()=>{},
            (mod,names,on)=>{order.Add("resource");throw new IOException("missing");},
            ()=>{order.Add("settings");return null;});
        ExpectReview(smoke.ResourceError!=null&&String.Join(",",order)=="settings,resource","smoke retry");
        order.Clear();
        ExecuteSmokeChange(true,true,"bf2","",false,"bf2","",()=>{},
            (mod,names,on)=>{order.Add("resource");return "";},
            ()=>{order.Add("settings");return null;});
        ExpectReview(String.Join(",",order)=="resource,settings","disable smoke");
        var modes=new Settings();
        SettingsRegistry.SetAiComputeMode(modes,"bot-affinity",true);
        SettingsRegistry.SetAiComputeMode(modes,"ai-async",true);
        ExpectReview(modes.AiServiceRequired&&!modes.BotAffinity,"async wins");
        SettingsRegistry.SetAiComputeMode(modes,"bot-affinity",true);
        ExpectReview(!modes.AiServiceRequired&&modes.BotAffinity&&!modes.AiAsyncEnabled,"affinity wins");
        for(int bits=0;bits<4;bits++){
            bool parent=(bits&1)!=0,child=(bits&2)!=0;
            var settings=new Settings{AiEnhancementEnabled=parent,AiAsyncEnabled=child,
                LensRegionRecognitionEnabled=parent,InfantrySwimEnabled=child,AdsReloadEnabled=false};
            ExpectReview(settings.AiServiceRequired==(bits==3)&&settings.LensComponentRequired==(bits!=0),"flags");
            var snapshot=new TargetSnapshot(null,null,new byte[0]){AiServiceRootObserved=true};
            snapshot.Companions[ResourcePlanner.AiEnhancementDll]=new FileSnapshot{Exists=bits==1,Length=1,SHA256="ordinary"};
            snapshot.Companions[ResourcePlanner.AiAsyncDll]=new FileSnapshot{Exists=bits==3,Length=2,SHA256="bridge"};
            ExpectReview(ResourcePlanner.AiLayoutPending(snapshot,parent,child)==(bits==3),"missing service");
            snapshot.Companions[ResourcePlanner.LensMvpDll]=new FileSnapshot{Exists=bits!=0,Length=3,SHA256="lens"};
            ExpectReview(!ResourcePlanner.LensLayoutPending(snapshot,settings.LensComponentRequired),"lens");
            snapshot.Companions[ResourcePlanner.LensMvpDll].SHA256="bad";
            ExpectReview(ResourcePlanner.LensLayoutPending(snapshot,settings.LensComponentRequired)==(bits!=0),"lens corruption");
        }
        var reloadOnly=new Settings{LensRegionRecognitionEnabled=false,InfantrySwimEnabled=false,AdsReloadEnabled=true};
        ExpectReview(reloadOnly.LensComponentRequired,"ADS reload needs the shared component independently");
        var state=new TargetSnapshot(null,null,new byte[0]);
        state.Audio=new AudioEnhancementPreview{Compatible=true,Owned=false};
        ExpectReview(!ResourcePlanner.AudioLayoutPending(state,true)&&!ResourcePlanner.AudioLayoutPending(state,false),"custom audio");
        state.Audio.Owned=true;
        ExpectReview(ResourcePlanner.AudioLayoutPending(state,false),"owned audio removal");
        state.Audio.Compatible=false;
        ExpectReview(ResourcePlanner.AudioLayoutPending(state,true),"incomplete audio");
        state.Companions[HudBackendResources.Dll]=new FileSnapshot{Exists=true,Length=1,SHA256=""};
        ExpectReview(HudBackendResources.Pending(state,2),"missing loader");
        state.Companions[HudBackendResources.Loader]=new FileSnapshot{Exists=true,Length=1,SHA256=""};
        ExpectReview(!HudBackendResources.Pending(state,2)&&HudBackendResources.Pending(state,0),"paired HUD");
        state.ObservationErrors[HudBackendResources.Loader]="unreadable";
        ExpectReview(HudBackendResources.Pending(state,2),"unreadable loader");

        CheckDraftReread(root);
        CheckRowControls(root,image,producer);
        CheckReorderedRowControls(root);
        Console.WriteLine("PASS settings groups, records and component selection");
    }

    static void CheckThermalEnemyOnly(MainForm form,Settings stock,byte[] image,ProducerIdentity producer){
        const string key="lens.thermal-enemy-only";
        ExpectReview(stock.LensThermalEnemyOnly,"thermal enemy-only defaults on");
        var draft=form.settingsDraft=stock.Clone();
        using(var cancelled=new LensEffectsDialog(draft,WorkspaceLensPostProcessKey)){
            var checkbox=(CheckBox)cancelled.Controls.Find("lensThermalEnemyOnly",true).Single();
            ExpectReview(checkbox.Text=="只显示敌方"&&checkbox.Checked,"thermal enemy-only control");
            checkbox.Checked=false;
            cancelled.DialogResult=DialogResult.Cancel;
        }
        ExpectReview(SettingsRegistry.Equal(stock,draft),"cancel leaves the thermal draft intact");
        using(var dialog=new LensEffectsDialog(draft,WorkspaceLensPostProcessKey)){
            dialog.ShowInTaskbar=false;dialog.Opacity=0;
            dialog.Show();
            var checkbox=(CheckBox)dialog.Controls.Find("lensThermalEnemyOnly",true).Single();
            checkbox.Checked=false;
            ((Button)dialog.Controls.Find("lensEffectsDefaults",true).Single()).PerformClick();
            ExpectReview(checkbox.Checked,"thermal reset restores enemy-only");
            checkbox.Checked=false;
            dialog.CopyTo(draft);
        }
        var expected=stock.Clone();
        expected.LensThermalEnemyOnly=false;
        ExpectReview(form.LensPostProcessPending&&SettingsRegistry.Equal(draft,expected),
            "thermal checkbox affects only its own draft value");
        form.RefreshWorkspaceReview();
        var row=form.workspaceChanges.Single(item=>item.Key==key);
        ExpectReview(row.Title==WorkspaceLensPostProcessName+" · 热成像 · 只显示敌方"&&
            row.Feature==WorkspaceLensPostProcessKey&&row.Before=="开启"&&row.After=="关闭"&&
            SettingsRegistry.Equal(form.WorkspaceDraftAfterUndo(row.Field),stock),"thermal review and undo");
        var read=SettingsRecord.Read(SettingsRecord.Append(image,new ValidatedSettings(draft),producer));
        ExpectReview(read.Report.Source=="current"&&SettingsRegistry.Equal(read.Copy(),draft),
            "thermal enemy-only off reads back");
    }

    static InstallationBinding RowFixtureBinding(string root,string directory){
        var folder=Path.Combine(root,directory);
        Directory.CreateDirectory(folder);
        return InstallationBinding.ReadOriginalRestore(folder);
    }

    static FeatureInspection RowFixtureInspection(InstallationBinding binding,Settings settings){
        return new FeatureInspection{Supported=true,Config=settings,Snapshot=new TargetSnapshot(binding,null,new byte[0])};
    }

    static void CheckDraftReread(string root){
        var binding=RowFixtureBinding(root,"first");
        var another=RowFixtureBinding(root,"second");
        var saved=new Settings();
        var draft=saved.Clone();
        var disk=saved.Clone();
        disk.RealEquipmentDropMassMilli+=100;
        var pending=new PendingTargetDraft{Binding=binding,Applied=saved,Draft=draft};
        ExpectReview(pending.Rebase(RowFixtureInspection(another,disk))==null,"switch target drops retained draft");

        draft.RealEquipmentDropPhysicsDurationMs=5000;
        disk.RealEquipmentDropModelDurationMs=3000;
        var rebased=pending.Rebase(RowFixtureInspection(binding,disk));
        ExpectReview(rebased.RealEquipmentDropPhysicsDurationMs==5000&&rebased.RealEquipmentDropModelDurationMs==20000&&
            rebased.RealEquipmentDropMassMilli==disk.RealEquipmentDropMassMilli,"reread retains a valid draft duration pair");
        new ValidatedSettings(rebased);

        disk.RealEquipmentDropModelDurationMs=8000;
        rebased=pending.Rebase(RowFixtureInspection(binding,disk));
        ExpectReview(rebased.RealEquipmentDropPhysicsDurationMs==5000&&rebased.RealEquipmentDropModelDurationMs==8000,
            "reread keeps a compatible disk duration");

        draft.RealEquipmentDropPhysicsDurationMs=saved.RealEquipmentDropPhysicsDurationMs;
        draft.RealEquipmentDropModelDurationMs=6000;
        disk.RealEquipmentDropPhysicsDurationMs=8000;
        disk.RealEquipmentDropModelDurationMs=saved.RealEquipmentDropModelDurationMs;
        rebased=pending.Rebase(RowFixtureInspection(binding,disk));
        ExpectReview(rebased.RealEquipmentDropPhysicsDurationMs==2500&&rebased.RealEquipmentDropModelDurationMs==6000,
            "reread retains a shortened valid lifetime pair");
        new ValidatedSettings(rebased);
        Console.WriteLine("PASS same-directory reread merges independent settings and retains a valid duration pair");
    }

    static void CheckReorderedRowControls(string root){
        var canonical=(FeatureUiRow[])FeatureUiRows.All.Clone();
        bool originalLanguage=UiLanguage.IsEnglish;
        try{
            Array.Reverse(FeatureUiRows.All);
            foreach(bool english in new[]{false,true}){
                UiLanguage.SetEnglish(english);
                var binding=RowFixtureBinding(root,english?"reordered-en":"reordered-zh");
                var stock=new Settings();
                var catalog=new FeatureCatalog{Modules=FeatureUiRows.All.SelectMany(row=>row.Modules).Distinct()
                    .Select(id=>new PatchModule{Id=id,Description=id}).ToList()};
                var engine=(FeatureEngine)System.Runtime.Serialization.FormatterServices.GetUninitializedObject(typeof(FeatureEngine));
                typeof(FeatureEngine).GetField("Catalog").SetValue(engine,catalog);
                using(var form=new MainForm(binding.Target)){
                    form.ShowInTaskbar=false;form.Opacity=0;form.StartPosition=FormStartPosition.Manual;
                    form.Location=new Point(-32000,-32000);form.processTimer.Stop();form.targetReadGeneration++;
                    form.Show();
                    form.PublishTargetRead(new TargetReadResult{
                        Engine=engine,SelectedPath=binding.Target,PhysicalPath=binding.Target,
                        Inspection=RowFixtureInspection(binding,stock),Process=new ProcessReadResult{State=new GameProcessState()}
                    });
                    Application.DoEvents();
                    ExpectReview(form.Ready,"reordered fixture ready");
                    string[] keys={"prone-dive","jetpack","real-equipment-drop","radial-gestures","custom-kit"};
                    Control[] buttons={form.diveParameters,form.jetpackParameters,form.dropParameters,
                        form.gestureParameters,form.customKitParameters};
                    foreach(string key in keys){
                        form.SelectWorkspaceFeature(key);
                        for(int i=0;i<keys.Length;i++)
                            ExpectReview(buttons[i].Visible==(keys[i]==key),"reordered controls "+key+" "+keys[i]);
                    }
                    ExpectReview(form.customKitPythonRules.Visible&&form.customKitEquipmentRules.Visible&&form.customKitLayout.Visible,
                        "reordered kit actions");
                    form.SelectWorkspaceFeature("jetpack");
                    ExpectReview(form.parameterHint.Text.Contains(UiLanguage.Translate("默认燃料 4 秒；耗尽后等待 2 秒，落地后 2 秒回满。点击按钮可调。")),
                        "localized jetpack hint follows the feature");
                    form.SelectWorkspaceFeature("radial-gestures");
                    var field=Settings.GestureParameters.First(item=>item.PropertyName=="RadialGestureEnterPercent");
                    form.settingsDraft.RadialGestureEnterPercent=stock.RadialGestureEnterPercent+1;
                    form.UpdateActions();
                    ExpectReview(form.Pending(FeatureUiRows.Index("radial-gestures"))&&form.defaults.Enabled,"reordered gesture defaults");
                    form.OpenWorkspaceReview();
                    ExpectReview(form.workspaceChanges.Any(item=>item.Key==field.Key),"reordered gesture review");
                    ExpectReview(form.WorkspaceDraftAfterUndo(field).RadialGestureEnterPercent==stock.RadialGestureEnterPercent,
                        "reordered gesture undo");
                    ExpectReview(form.CaptureApplyRequest(false).Draft.RadialGestureEnterPercent==stock.RadialGestureEnterPercent+1,
                        "reordered gesture apply preview");
                    form.ReturnToWorkspaceEditor();
                    form.SelectWorkspaceFeature("radial-gestures");
                    form.defaults.PerformClick();
                    ExpectReview(!form.Pending(FeatureUiRows.Index("radial-gestures")),"reordered gesture reset");
                    form.Hide();
                }
            }
        }finally{
            Array.Copy(canonical,FeatureUiRows.All,canonical.Length);
            UiLanguage.SetEnglish(originalLanguage);
        }
        Console.WriteLine("PASS reordered feature rows in Chinese and English");
    }

    static void CheckRowControls(string root,byte[] image,ProducerIdentity producer){
        var binding=RowFixtureBinding(root,"ui");
        var stock=new Settings{HudWidescreenMode=0,InfantrySwimEnabled=false,LensRegionRecognitionEnabled=false,
            AiEnhancementEnabled=true,BotAffinity=true,AiAsyncEnabled=false,SmokeEnabled=false};
        var catalog=new FeatureCatalog{Modules=FeatureUiRows.All.SelectMany(row=>row.Modules).Distinct()
            .Select(id=>new PatchModule{Id=id,Description=id}).ToList()};
        // Use the catalog for real control updates without loading a PE template or applying files.
        var engine=(FeatureEngine)System.Runtime.Serialization.FormatterServices.GetUninitializedObject(typeof(FeatureEngine));
        typeof(FeatureEngine).GetField("Catalog").SetValue(engine,catalog);
        using(var form=new MainForm(binding.Target)){
            form.ShowInTaskbar=false;form.Opacity=0;
            form.StartPosition=FormStartPosition.Manual;form.Location=new Point(-32000,-32000);
            form.processTimer.Stop();
            form.targetReadGeneration++;
            form.Show();
            form.PublishTargetRead(new TargetReadResult{
                Engine=engine,SelectedPath=binding.Target,PhysicalPath=binding.Target,
                Inspection=RowFixtureInspection(binding,stock),Process=new ProcessReadResult{State=new GameProcessState()}
            });
            Application.DoEvents();
            ExpectReview(form.Ready,"visible owned controls ready");

            int ads=FeatureUiRows.Index("ads-speed");
            form.SelectWorkspaceFeature("ads-speed");
            ExpectReview(form.threshold.Minimum==0.25m&&form.threshold.Maximum==4m&&form.threshold.DecimalPlaces==2,
                "ADS multiplier control uses the speed row's range and units");
            form.threshold.Value=2.75m;
            var speedOnly=stock.Clone();
            speedOnly.AdsPercent=275;
            ExpectReview(form.Pending(ads)&&SettingsRegistry.Equal(speedOnly,form.settingsDraft),"ADS threshold writes only its own value");
            form.defaults.PerformClick();
            ExpectReview(SettingsRegistry.Equal(stock,form.settingsDraft)&&
                form.threshold.Value==stock.AdsPercent/100m&&!form.Pending(ads),"ADS multiplier reset refreshes the control");

            int slide=FeatureUiRows.Index("slide"),dive=FeatureUiRows.Index("prone-dive");
            form.SelectWorkspaceFeature("slide");
            form.sharedTrigger.Value=6.5m;
            form.slideSpeed.Value=2.4m;
            ExpectReview(form.settingsDraft.SharedTriggerSpeedMilliMps==6500&&form.settingsDraft.SlideSpeedPercent==240&&
                form.Pending(slide)&&form.Pending(dive),"movement controls edit the draft");
            form.SelectWorkspaceFeature("prone-dive");
            ExpectReview(form.sharedTrigger.Value==6.5m,"dive displays the same shared draft speed");
            form.defaults.PerformClick();
            ExpectReview(form.sharedTrigger.Value==5m&&form.settingsDraft.SharedTriggerSpeedMilliMps==5000&&
                form.settingsDraft.SlideSpeedPercent==240&&!form.Pending(dive)&&form.Pending(slide),
                "dive reset updates the shared control without resetting slide-only speed");

            form.SelectWorkspaceFeature("ai-enhancement");
            ExpectReview(form.aiTrajectory.Enabled&&!form.aiTrajectory.Checked,"trajectory defaults off on ordinary route");
            ExpectReview(EnglishText.Translate("Bot 弹道预测优化（实验）")=="Bot trajectory optimization (experimental)"&&
                EnglishText.Translate("Bot 弹道预测优化")=="Bot trajectory optimization","English trajectory labels");
            form.aiTrajectory.Checked=true;
            ExpectReview(form.settingsDraft.AiTrajectoryEnabled&&!form.settingsDraft.AiServiceRequired&&form.settingsDraft.BotAffinity&&
                form.Pending(FeatureUiRows.Index("ai-enhancement")),"trajectory does not start async or change affinity");
            form.OpenWorkspaceReview();
            ExpectReview(form.workspaceChanges.Any(item=>item.Key=="ai.trajectory.enabled"),
                "trajectory preference visible in review");
            form.ReturnToWorkspaceEditor();
            form.SelectWorkspaceFeature("ai-enhancement");
            var trajectoryRead=SettingsRecord.Read(SettingsRecord.Append(image,new ValidatedSettings(form.DraftSettings()),producer)).Copy();
            ExpectReview(trajectoryRead.AiTrajectoryEnabled&&SettingsRegistry.ConfigWords(trajectoryRead)[195]==1u,
                "trajectory record and native word");
            form.defaults.PerformClick();
            ExpectReview(!form.settingsDraft.AiTrajectoryEnabled,"AI reset clears trajectory");
            form.settingsDraft.BotAffinity=true;
            form.aiTrajectory.Checked=true;
            AiEnhancementComponentInfo.AsyncTrajectory=false;
            form.aiAsync.Checked=true;
            ExpectReview(!form.aiTrajectory.Enabled&&form.aiTrajectory.Checked,"unsupported bridge retains preference");
            AiEnhancementComponentInfo.AsyncTrajectory=true;
            ExpectReview(!form.aiAffinity.Checked&&form.settingsDraft.AiServiceRequired,"AI checkbox switches the draft compute mode");
            var ai=form.FindWorkspaceCatalogRow(FeatureUiRows.Index("ai-enhancement"));
            ai.Cells[2].Value=FeatureUiRows.SelectionValue(FeatureUiRows.Index("ai-enhancement"),0);
            ExpectReview(form.settingsDraft.AiAsyncEnabled&&!form.settingsDraft.AiServiceRequired&&!form.aiAsync.Enabled&&
                !form.aiTrajectory.Enabled&&form.settingsDraft.AiTrajectoryEnabled,
                "AI parent off retains the disabled child's preference");
            ai.Cells[2].Value=FeatureUiRows.SelectionValue(FeatureUiRows.Index("ai-enhancement"),1);
            ExpectReview(form.aiTrajectory.Enabled&&form.aiTrajectory.Checked,"trajectory retained on supported async route");
            form.aiTrajectory.Checked=false;
            form.OpenWorkspaceReview();
            var list=form.workspaceReviewList;
            var affinity=list.Items.Cast<ListViewItem>().Single(item=>((WorkspaceReviewItem)item.Tag).Key=="bot-affinity.enabled");
            var asyncRow=form.workspaceChanges.Single(item=>item.Key=="ai.async.enabled");
            ExpectReview(asyncRow.Before=="关闭"&&asyncRow.After=="开启","review shows the actual AI setting delta");
            affinity.Selected=affinity.Focused=true;
            Application.DoEvents();
            ExpectReview(form.workspaceReviewSelection.Text.Contains("撤销还会修改"),"review previews the companion undo");
            form.workspaceReviewUndo.PerformClick();
            ExpectReview(form.settingsDraft.BotAffinity&&!form.settingsDraft.AiAsyncEnabled&&
                form.workspaceChanges.All(item=>item.Key!="bot-affinity.enabled"&&item.Key!="ai.async.enabled")&&
                form.settingsDraft.SlideSpeedPercent==240,"visible undo restores AI pair and preserves unrelated draft");

            var retained=form.CapturePendingTargetDraft();
            var disk=stock.Clone();
            disk.JetpackFuelMs+=500;
            var observed=RowFixtureInspection(binding,disk);
            observed.SHA256=new string('b',64);
            ExpectReview(form.PublishTargetReadWithDraft(new TargetReadResult{
                Engine=engine,SelectedPath=binding.Target,PhysicalPath=binding.Target,Inspection=observed,
                Process=new ProcessReadResult{State=new GameProcessState()}
            },retained),"same-directory reread publishes");
            var slideItem=list.Items.Cast<ListViewItem>().Single(
                item=>((WorkspaceReviewItem)item.Tag).Key=="slide.speed-percent");
            ExpectReview(slideItem.SubItems[1].Text==stock.SlideSpeedPercent+"%"&&slideItem.SubItems[2].Text=="240%"&&
                form.workspaceChanges.All(item=>item.Key!="jetpack.fuel-ms"),
                "review distinguishes a retained draft from a disk edit");

            var request=form.CaptureApplyRequest(false);
            ExpectReview(request.Draft.SlideSpeedPercent==240&&request.Draft.JetpackFuelMs==disk.JetpackFuelMs&&
                request.Previous.SlideSpeedPercent==stock.SlideSpeedPercent&&
                request.ExpectedHash==observed.SHA256&&request.SelectedPath==binding.Target&&request.PhysicalPath==binding.Target&&
                request.TargetGeneration==form.TargetReadGeneration,"application freezes the reviewed draft and target");
            form.ReturnToWorkspaceEditor();
            form.SelectWorkspaceFeature("slide");
            form.slideSpeed.Value=2.6m;
            ExpectReview(form.settingsDraft.SlideSpeedPercent==260&&request.Draft.SlideSpeedPercent==240,
                "later control events cannot alter the captured request");
            var read=SettingsRecord.Read(SettingsRecord.Append(image,new ValidatedSettings(request.Draft),producer));
            ExpectReview(read.Report.Source=="current"&&SettingsRegistry.Equal(read.Copy(),request.Draft),
                "the saved record reads back the captured request");
            form.Hide();
        }
        Console.WriteLine("PASS WinForms movement defaults, AI preference, linked undo, visible review, request freeze and record readback");
    }
 }
}
