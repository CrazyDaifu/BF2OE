using System;using System.IO;using System.Linq;
namespace BF2Patcher {
    internal static class HudWidescreenReadiness {
        internal static readonly bool PrivateBackendSupported=HudBackendResources.EmbeddedReady;
        internal const string BlockReason="HUD 纠正组件缺失、身份不匹配或设置值无效。";
        internal static bool CanSelect(int mode){return mode==0||mode==2&&PrivateBackendSupported;}
        internal static bool CanSelectUi(int choice){return choice==0||choice==1&&PrivateBackendSupported;}
        internal static void RequireSupported(Settings settings){if(!CanSelect(settings.HudWidescreenMode))throw new InvalidDataException(BlockReason);}
    }

    public sealed partial class Settings {
        static readonly SettingDefinition[] LensParameters=SettingsRegistry.Fields.Where(field=>
            field.Feature=="lens-magnification-prototype"&&field.Key!="lens-magnification-prototype.enabled"&&
            field.Key!="lens.fov-transition-ms"&&field.Key!="lens.mask-refresh-frames"&&field.Key!="lens.mask-resolution-mode").ToArray();
        static readonly SettingDefinition[] LensMagnificationParameters=LensParameters.Where(field=>!IsLensThermalParameter(field)&&!IsLensRegionParameter(field)&&
            !IsLensEnemyHighlightParameter(field)).ToArray();
        static readonly SettingDefinition[] LensRegionParameters=LensParameters.Where(IsLensRegionParameter).ToArray();
        static readonly SettingDefinition[] LensThermalParameters=LensParameters.Where(IsLensThermalParameter).ToArray();
        internal static bool RequiresAiService(bool enabled,bool asyncRequested){return enabled&&asyncRequested;}
        internal bool AiServiceRequired {get{return RequiresAiService(AiEnhancementEnabled,AiAsyncEnabled);}}

        // The mode is handled by SetDraftChoice. Keep parameter reset and review on the same fields.
        static SettingDefinition[] RowParameters(string feature,string mode,string extraFeature=null){
            return SettingsRegistry.Fields.Where(f=>f.PropertyName!=mode&&
                (f.Feature==feature||(extraFeature!=null&&f.Feature==extraFeature))).ToArray();
        }
        internal static readonly SettingDefinition[] AiParameters=RowParameters("ai-enhancement","AiEnhancementEnabled","bot-affinity");
        internal static readonly SettingDefinition[] GestureParameters=RowParameters("radial-gestures","RadialGesturesEnabled");
        internal static readonly SettingDefinition[] SlideParameters=RowParameters("slide","SlideEnabled","slide;prone-dive");
        internal static readonly SettingDefinition[] DiveParameters=RowParameters("prone-dive","DiveEnabled","slide;prone-dive");
        internal static readonly SettingDefinition[] HealthParameters=RowParameters("health-regen","HealthRegenMode");
        internal static readonly SettingDefinition[] JetpackParameters=RowParameters("jetpack","JetpackEnabled");
        internal void ResetParameters(SettingDefinition[] fields){
            foreach(var field in fields)field.Set(this,field.DefaultValue);
        }
        internal bool ParametersEqual(Settings other,SettingDefinition[] fields){
            foreach(var field in fields)if(!Object.Equals(field.Get(this),field.Get(other)))return false;
            return true;
        }
        internal bool LensComponentRequired {get{return LensRegionRecognitionEnabled||InfantrySwimEnabled||AdsReloadEnabled||DebugHotkeysEnabled;}}
        internal static bool IsLensRegionParameter(SettingDefinition field){
            switch(field.PropertyName){
                case "LensRegionRecognitionEnabled":case "LensAdsReticleClipEnabled":case "LensMaximumComponentExtentPercent":
                case "LensPreserveDetailsEnabled":return true;
                default:return false;
            }
        }
        internal bool LensRegionParametersEqual(Settings other){
            return LensRegionParameters.All(field=>Object.Equals(field.Get(this),field.Get(other)));
        }
        internal static bool IsLensThermalParameter(SettingDefinition field){
            return field.Key.StartsWith("lens.thermal-",StringComparison.Ordinal);
        }
        internal static bool IsLensEnemyHighlightParameter(SettingDefinition field){return field.Key=="lens.enemy-highlight-color";}
        internal void CopyLensParameters(Settings source){
            foreach(var field in LensParameters)field.Set(this,field.Get(source));
        }
        internal void CopyLensMagnificationParameters(Settings source){
            foreach(var field in LensMagnificationParameters)field.Set(this,field.Get(source));
        }
        internal bool LensParametersEqual(Settings other){
            return LensRegionParametersEqual(other)&&LensMagnificationParametersEqual(other)&&LensThermalParametersEqual(other)&&
                LensEnemyHighlightColor==other.LensEnemyHighlightColor;
        }
        internal bool LensMagnificationParametersEqual(Settings other){
            return LensMagnificationParameters.All(field=>Object.Equals(field.Get(this),field.Get(other)));
        }
        internal bool LensThermalParametersEqual(Settings other){
            return LensThermalParameters.All(field=>Object.Equals(field.Get(this),field.Get(other)));
        }
public int CrawlSlot(int slot){return (int)GetType().GetProperty("CrawlSlot"+slot+"Mode").GetValue(this,null);}
public void SetCrawlSlot(int slot,int mode){GetType().GetProperty("CrawlSlot"+slot+"Mode").SetValue(this,mode,null);}
public void CopyCrawlParameters(Settings other){CrawlMode=other.CrawlMode;for(int i=1;i<=8;i++)SetCrawlSlot(i,other.CrawlSlot(i));}
public static bool CrawlParametersEqual(Settings a,Settings b){return a.CrawlMode==b.CrawlMode&&System.Linq.Enumerable.Range(1,8).All(i=>a.CrawlSlot(i)==b.CrawlSlot(i));}
        public void CopyCustomKitParameters(Settings other){CustomKitIncludeEnemyEquipment=other.CustomKitIncludeEnemyEquipment;CustomKitRestrictClass=other.CustomKitRestrictClass;CustomKitLauncherX=other.CustomKitLauncherX;CustomKitLauncherY=other.CustomKitLauncherY;CustomKitBotMode=other.CustomKitBotMode;CustomKitNameMode=other.CustomKitNameMode;CustomKitBackgroundOpacity=other.CustomKitBackgroundOpacity;CustomKitBackgroundColor=other.CustomKitBackgroundColor;CustomKitTextColor=other.CustomKitTextColor;CustomKitPanelOffsetX=other.CustomKitPanelOffsetX;CustomKitPanelOffsetY=other.CustomKitPanelOffsetY;CustomKitHeaderColor=other.CustomKitHeaderColor;CustomKitHeaderOpacity=other.CustomKitHeaderOpacity;CustomKitSidebarColor=other.CustomKitSidebarColor;CustomKitSidebarOpacity=other.CustomKitSidebarOpacity;CustomKitSlotTextColor=other.CustomKitSlotTextColor;CustomKitWeaponTextColor=other.CustomKitWeaponTextColor;CustomKitMetaTextColor=other.CustomKitMetaTextColor;CustomKitHintTextColor=other.CustomKitHintTextColor;CustomKitActionTextColor=other.CustomKitActionTextColor;CustomKitEditorDocument=other.CustomKitEditorDocument;CustomKitUnlockRules=other.CustomKitUnlockRules;}
        public static bool CustomKitParametersEqual(Settings a,Settings b){return a.CustomKitIncludeEnemyEquipment==b.CustomKitIncludeEnemyEquipment&&a.CustomKitRestrictClass==b.CustomKitRestrictClass&&a.CustomKitLauncherX==b.CustomKitLauncherX&&a.CustomKitLauncherY==b.CustomKitLauncherY&&a.CustomKitBotMode==b.CustomKitBotMode&&a.CustomKitNameMode==b.CustomKitNameMode&&a.CustomKitBackgroundOpacity==b.CustomKitBackgroundOpacity&&a.CustomKitBackgroundColor==b.CustomKitBackgroundColor&&a.CustomKitTextColor==b.CustomKitTextColor&&a.CustomKitPanelOffsetX==b.CustomKitPanelOffsetX&&a.CustomKitPanelOffsetY==b.CustomKitPanelOffsetY&&a.CustomKitHeaderColor==b.CustomKitHeaderColor&&a.CustomKitHeaderOpacity==b.CustomKitHeaderOpacity&&a.CustomKitSidebarColor==b.CustomKitSidebarColor&&a.CustomKitSidebarOpacity==b.CustomKitSidebarOpacity&&a.CustomKitSlotTextColor==b.CustomKitSlotTextColor&&a.CustomKitWeaponTextColor==b.CustomKitWeaponTextColor&&a.CustomKitMetaTextColor==b.CustomKitMetaTextColor&&a.CustomKitHintTextColor==b.CustomKitHintTextColor&&a.CustomKitActionTextColor==b.CustomKitActionTextColor&&a.CustomKitEditorDocument==b.CustomKitEditorDocument&&a.CustomKitUnlockRules==b.CustomKitUnlockRules;}
        public bool GrenadeFastParametersEqual(Settings b){return QuickFastPercent==b.QuickFastPercent&&QuickDrawPercent==b.QuickDrawPercent&&QuickRecoverPercent==b.QuickRecoverPercent;}
        public bool MeleeFastParametersEqual(Settings b){return MeleeFastPercent==b.MeleeFastPercent&&MeleeDrawPercent==b.MeleeDrawPercent&&MeleeRecoverPercent==b.MeleeRecoverPercent;}
        public bool SlideParametersEqual(Settings b){return ParametersEqual(b,SlideParameters);}
        public bool DiveParametersEqual(Settings b){return ParametersEqual(b,DiveParameters);}
        public bool HealthParametersEqual(Settings b){return HealthRegenMode==b.HealthRegenMode&&ParametersEqual(b,HealthParameters);}
        public bool JetpackParametersEqual(Settings b){return JetpackEnabled==b.JetpackEnabled&&ParametersEqual(b,JetpackParameters);}
        public bool HealthRegen {get{return HealthRegenMode!=0;} set{if(!value)HealthRegenMode=0;else if(HealthRegenMode==0)HealthRegenMode=1;}}
        public bool OmniSprint { get {return DirectionMode==2;} set {DirectionMode=value?2:0;} }
        public Settings() {ParameterSchema.Initialize(this);}
        public bool AdsReloadParametersEqual(Settings b){return AdsReloadPlanePercent==b.AdsReloadPlanePercent&&AdsReloadDepthPercent==b.AdsReloadDepthPercent&&AdsReloadRollPercent==b.AdsReloadRollPercent&&AdsReloadRollCapMilliDegrees==b.AdsReloadRollCapMilliDegrees&&AdsReloadAntiClipPlaneMm==b.AdsReloadAntiClipPlaneMm&&AdsReloadAntiClipDepthMm==b.AdsReloadAntiClipDepthMm&&AdsReloadAntiClipEnabled==b.AdsReloadAntiClipEnabled&&AdsReloadAntiClipAngleCapMilliDegrees==b.AdsReloadAntiClipAngleCapMilliDegrees&&AdsReloadBlendMs==b.AdsReloadBlendMs;}
        public void CopyAdsReloadParameters(Settings b){AdsReloadPlanePercent=b.AdsReloadPlanePercent;AdsReloadDepthPercent=b.AdsReloadDepthPercent;AdsReloadRollPercent=b.AdsReloadRollPercent;AdsReloadRollCapMilliDegrees=b.AdsReloadRollCapMilliDegrees;AdsReloadAntiClipPlaneMm=b.AdsReloadAntiClipPlaneMm;AdsReloadAntiClipDepthMm=b.AdsReloadAntiClipDepthMm;AdsReloadAntiClipEnabled=b.AdsReloadAntiClipEnabled;AdsReloadAntiClipAngleCapMilliDegrees=b.AdsReloadAntiClipAngleCapMilliDegrees;AdsReloadBlendMs=b.AdsReloadBlendMs;}
        public Settings Clone(){return (Settings)MemberwiseClone();}
        internal bool HasValidEquipmentDropDurations {get{return RealEquipmentDropModelDurationMs>=RealEquipmentDropPhysicsDurationMs;}}
        internal void CopyEquipmentDropDurations(Settings source) {
            RealEquipmentDropPhysicsDurationMs=source.RealEquipmentDropPhysicsDurationMs;
            RealEquipmentDropModelDurationMs=source.RealEquipmentDropModelDurationMs;
        }
        public void CopyEquipmentDropParameters(Settings s){RealEquipmentDropMassMilli=s.RealEquipmentDropMassMilli;RealEquipmentDropUpMilli=s.RealEquipmentDropUpMilli;RealEquipmentDropSideMilli=s.RealEquipmentDropSideMilli;RealEquipmentDropSpinGainMilli=s.RealEquipmentDropSpinGainMilli;CopyEquipmentDropDurations(s);RealEquipmentDropMotionEnabled=s.RealEquipmentDropMotionEnabled;}
        public static bool EquipmentDropParametersEqual(Settings a,Settings b){return a.RealEquipmentDropMassMilli==b.RealEquipmentDropMassMilli&&a.RealEquipmentDropUpMilli==b.RealEquipmentDropUpMilli&&a.RealEquipmentDropSideMilli==b.RealEquipmentDropSideMilli&&a.RealEquipmentDropSpinGainMilli==b.RealEquipmentDropSpinGainMilli&&a.RealEquipmentDropPhysicsDurationMs==b.RealEquipmentDropPhysicsDurationMs&&a.RealEquipmentDropModelDurationMs==b.RealEquipmentDropModelDurationMs&&a.RealEquipmentDropMotionEnabled==b.RealEquipmentDropMotionEnabled;}
        public void CopyGenericHolsterParameters(Settings s){GenericHolsterDurationMs=s.GenericHolsterDurationMs;GenericHolsterPitchMilliDegrees=s.GenericHolsterPitchMilliDegrees;GenericHolsterAdsRollMilliDegrees=s.GenericHolsterAdsRollMilliDegrees;GenericHolsterScreenRollMilliDegrees=s.GenericHolsterScreenRollMilliDegrees;GenericHolsterLoweringMm=s.GenericHolsterLoweringMm;GenericHolsterRetreatMm=s.GenericHolsterRetreatMm;GenericHolsterRotationLeadPercent=s.GenericHolsterRotationLeadPercent;GenericHolsterLoweringExponent=s.GenericHolsterLoweringExponent;GenericHolsterRetreatExponent=s.GenericHolsterRetreatExponent;}
        public bool GenericHolsterParametersEqual(Settings s){return GenericHolsterDurationMs==s.GenericHolsterDurationMs&&GenericHolsterPitchMilliDegrees==s.GenericHolsterPitchMilliDegrees&&GenericHolsterAdsRollMilliDegrees==s.GenericHolsterAdsRollMilliDegrees&&GenericHolsterScreenRollMilliDegrees==s.GenericHolsterScreenRollMilliDegrees&&GenericHolsterLoweringMm==s.GenericHolsterLoweringMm&&GenericHolsterRetreatMm==s.GenericHolsterRetreatMm&&GenericHolsterRotationLeadPercent==s.GenericHolsterRotationLeadPercent&&GenericHolsterLoweringExponent==s.GenericHolsterLoweringExponent&&GenericHolsterRetreatExponent==s.GenericHolsterRetreatExponent;}
        public void CopyDefaultSideParameters(Settings s){DefaultSideRollMilliDegrees=s.DefaultSideRollMilliDegrees;DefaultSideHorizontalMm=s.DefaultSideHorizontalMm;DefaultSideLoweringMm=s.DefaultSideLoweringMm;DefaultSideMaxMagnificationPermille=s.DefaultSideMaxMagnificationPermille;DefaultSideDirectionLimitEnabled=s.DefaultSideDirectionLimitEnabled;DefaultSideDirectionLimitMilliDegrees=s.DefaultSideDirectionLimitMilliDegrees;DefaultSideCrosshairEnabled=s.DefaultSideCrosshairEnabled;}
        public bool DefaultSideParametersEqual(Settings s){return DefaultSideRollMilliDegrees==s.DefaultSideRollMilliDegrees&&DefaultSideHorizontalMm==s.DefaultSideHorizontalMm&&DefaultSideLoweringMm==s.DefaultSideLoweringMm&&DefaultSideMaxMagnificationPermille==s.DefaultSideMaxMagnificationPermille&&DefaultSideDirectionLimitEnabled==s.DefaultSideDirectionLimitEnabled&&DefaultSideDirectionLimitMilliDegrees==s.DefaultSideDirectionLimitMilliDegrees&&DefaultSideCrosshairEnabled==s.DefaultSideCrosshairEnabled;}
        public bool Any { get { return InfantryVaultEnabled || HudWidescreenMode!=0 || ForceRecoilReturnEnabled || SprintFireEnabled || JumpFireEnabled || PersistentWeaponCrosshairEnabled || WeaponMultiZoomEnabled || HandheldAmmoCountingMode==1 || DynamicCrosshairEnabled || AudioEnhancementEnabled || (LensRegionRecognitionEnabled&&LensDisableModPostProcessZoomEnabled) || AiEnhancementEnabled || FarBotCollisionPrecisionEnabled || LensComponentRequired || MissingTextureFallbackEnabled || FirstPersonTransitionEnabled || AdsFovTimingEnabled || FullscreenNativeErrorEnabled || EquipmentLifecycleEnabled || CustomKitEnabled || RadialGesturesEnabled || CrawlEnabled || AdsReloadEnabled || FireAdsEnabled || RealEquipmentDropEnabled || BotAffinity || ModernReload || FineRpm || VehicleAiSpawn || AiCommanderFix || WeaponUnlock || AimModeSwitch || HoldReloadIdle || QuickFast || MeleeFast || AimMode!=0 || SprintMode!=0 || MouseFix!=0 || CrouchMode!=0 || DirectionMode!=0 || AdsMode!=0 || AdsMouseMode!=0 || SlideEnabled || DiveEnabled || HealthRegen || JetpackEnabled || ProneReload || DirectSwitch || TwoWeapon || QuickGrenade || QuickMelee; } }
        public bool Enabled(string id) {return SettingsRegistry.FeatureEnabled(id,this);}
        public int Threshold(string id) { return id=="modern-reload"?FastReloadReusePercent:id=="hold-reload-idle"?InspectMs:id=="quick-fast"?QuickFastPercent:id=="melee-fast"?MeleeFastPercent:(id=="quick-grenade"||id=="grenade-return")?GrenadeMs:id=="ads-speed"?AdsPercent:id=="ads-mouse"?AdsMousePercent:id=="hybrid-aim"?AimMs:id=="hybrid-sprint"?SprintMs:CrouchMs; }
        public void Parameter(string id,int value) {
            if(id=="modern-reload"){if(value<100||value>300)throw new InvalidDataException("快换复用倍率范围为 1.00–3.00 倍。");FastReloadReusePercent=value;return;}
            if(id=="hold-reload-idle"){if(value<200||value>1000)throw new InvalidDataException("长按换弹阈值范围为 200–1000 ms。");InspectMs=value;return;}
            if(id=="quick-fast"||id=="melee-fast"){
                if(value!=0&&(value<100||value>300))throw new InvalidDataException("动画倍率范围为 0（跳过）或 1.00–3.00×。");
                if(id=="quick-fast")QuickFastPercent=value;else MeleeFastPercent=value;return;
            }
            if(id=="ads-speed") {if(value<25||value>400)throw new InvalidDataException("ADS 移速应为 25–400%。");AdsPercent=value;return;}
            if(id=="ads-mouse") {if(value<25||value>200)throw new InvalidDataException("ADS 鼠标灵敏度应为 25–200%。");AdsMousePercent=value;return;}
            if(value<50||value>1000) throw new InvalidDataException("短按判定时间应为 50–1000 ms。");
            switch(id) {case "grenade-return":case "quick-grenade":GrenadeMs=value;break;case "hybrid-aim":AimMs=value;break;case "hybrid-sprint":SprintMs=value;break;case "hybrid-crouch":CrouchMs=value;break;
            default:throw new InvalidDataException("此项目没有可调参数。"); }
        }
        internal const string InvalidVaultHeightMessage="最低障碍高度必须小于最高障碍高度。";
        internal bool HasValidVaultHeightRange {get{return VaultMinHeightMm<VaultMaxHeightMm;}}
        internal void CopyVaultHeightRange(Settings source) {
            VaultMinHeightMm=source.VaultMinHeightMm;
            VaultMaxHeightMm=source.VaultMaxHeightMm;
        }
        internal bool FullscreenErrorHandlingEnabled {get{return FullscreenNativeErrorEnabled||MissingTextureFallbackEnabled;}}
        internal void SetFullscreenErrorHandling(bool enabled) {
            FullscreenNativeErrorEnabled=enabled;
            MissingTextureFallbackEnabled=enabled;
        }
        public void CopyVaultParameters(Settings source) {
            CopyVaultHeightRange(source);
            VaultReachMm=source.VaultReachMm;
            VaultLandingRiseMm=source.VaultLandingRiseMm;
            VaultLandingDropMm=source.VaultLandingDropMm;
            VaultHandShiftMm=source.VaultHandShiftMm;
            VaultHandLowerMm=source.VaultHandLowerMm;
            VaultHandRetreatMm=source.VaultHandRetreatMm;
            VaultHandDipMilliDegrees=source.VaultHandDipMilliDegrees;
            VaultHandRaiseMilliDegrees=source.VaultHandRaiseMilliDegrees;
            VaultHandRollMilliDegrees=source.VaultHandRollMilliDegrees;
        }
        public bool VaultParametersEqual(Settings other) {
            return VaultMinHeightMm==other.VaultMinHeightMm&&VaultMaxHeightMm==other.VaultMaxHeightMm&&
                VaultReachMm==other.VaultReachMm&&VaultLandingRiseMm==other.VaultLandingRiseMm&&
                VaultLandingDropMm==other.VaultLandingDropMm&&VaultHandShiftMm==other.VaultHandShiftMm&&
                VaultHandLowerMm==other.VaultHandLowerMm&&VaultHandRetreatMm==other.VaultHandRetreatMm&&
                VaultHandDipMilliDegrees==other.VaultHandDipMilliDegrees&&VaultHandRaiseMilliDegrees==other.VaultHandRaiseMilliDegrees&&
                VaultHandRollMilliDegrees==other.VaultHandRollMilliDegrees;
        }
        public void Set(string id,bool on) {
            if(id=="infinite-sprint-stamina"){InfiniteSprintStamina=on;return;}
            if(id=="infantry-swim"){InfantrySwimEnabled=on;return;}
            if(id=="infantry-vault"){InfantryVaultEnabled=on;return;}
            if(SettingsRegistry.IsFixedFeature(id)){SettingsRegistry.NormalizeFixedFeatures(this);return;}
            switch(id) {case "smoke":SmokeEnabled=on;break;case "hud-widescreen":HudWidescreenMode=HudBackendResources.DraftMode(on?1:0);break;case "force-recoil-return":ForceRecoilReturnEnabled=on;break;case "sprint-fire":SprintFireEnabled=on;break;case "jump-fire":JumpFireEnabled=on;break;case "persistent-weapon-crosshair":PersistentWeaponCrosshairEnabled=on;break;case "weapon-multi-zoom":WeaponMultiZoomEnabled=on;break;case "dynamic-crosshair":DynamicCrosshairEnabled=on;break;case "mcx-chamber":McxChamberEnabled=on;break;case "audio-enhancement":AudioEnhancementEnabled=on;break;case "ai-enhancement":AiEnhancementEnabled=on;break;case "lens-magnification-prototype":LensMagnificationPrototypeEnabled=on;break;case "missing-texture-fallback":SetFullscreenErrorHandling(on);break;case "first-person-transition":FirstPersonTransitionEnabled=on;break;case "ads-fov-timing":AdsFovTimingEnabled=on;break;case "fullscreen-native-error":SetFullscreenErrorHandling(on);break;case "generic-holster":GenericHolsterEnabled=on;break;case "custom-kit":CustomKitEnabled=on;break;case "radial-gestures":RadialGesturesEnabled=on;break;case "crawl":CrawlEnabled=on;break; case "ads-reload":AdsReloadEnabled=on;break;case "fire-ads":FireAdsEnabled=on;break;case "real-equipment-drop":RealEquipmentDropEnabled=on;break;case "modern-reload":ModernReload=on;break;case "fine-rpm":FineRpm=on;break;case "vehicle-ai-spawn":VehicleAiSpawn=on;break;case "ai-commander":AiCommanderFix=on;break;case "weapon-unlock":WeaponUnlock=on;break;case "aim-mode-switch":AimModeSwitch=on;break;case "hold-reload-idle":HoldReloadIdle=on;break;case "quick-fast":QuickFast=on;break;case "melee-fast":MeleeFast=on;break;case "quick-melee":QuickMelee=on;break;case "grenade-return":QuickGrenade=GrenadeReturn=on;break;case "quick-grenade":QuickGrenade=GrenadeReturn=on;break;case "two-weapon":TwoWeapon=on;break;case "direct-switch":DirectSwitch=on;break;case "prone-reload":ProneReload=on;break;case "diagonal-sprint":DirectionMode=on?1:0;break;case "ads-speed":AdsMode=on?1:0;break;case "ads-mouse":AdsMouseMode=on?1:0;break;case "slide":SlideEnabled=on;break;case "prone-dive":DiveEnabled=on;break;case "health-regen":if(!on)HealthRegenMode=0;else if(HealthRegenMode==0)HealthRegenMode=1;break;case "jetpack":JetpackEnabled=on;break;case "omni-sprint":OmniSprint=on;break;case "large-address":LargeAddressAware=on;break;case "bot-affinity":case "ai-async":SettingsRegistry.SetAiComputeMode(this,id,on);break;case "hold-aim":AimMode=on?1:0;break;case "hybrid-aim":AimMode=on?2:0;break;
            case "mouse-fix":MouseFix=on?1:0;break;case "hybrid-sprint":SprintMode=on?1:0;break;case "toggle-sprint":SprintMode=on?2:0;break;case "hybrid-crouch":CrouchMode=on?1:0;break;case "toggle-crouch":CrouchMode=on?2:0;break;
            default:throw new InvalidDataException("未知修改项目。"); }
        }
        public void Validate() {
            if(!HasValidVaultHeightRange)throw new InvalidDataException(InvalidVaultHeightMessage);
            SettingsRegistry.NormalizeAiComputeModes(this);
            SettingsRegistry.NormalizeFixedFeatures(this);
            ParameterSchema.Validate(this);
            GrenadeReturn=QuickGrenade;
            if(!HasValidEquipmentDropDurations)throw new InvalidDataException("装备包寿命不能短于物理运动时间。");
        }
    }
}
