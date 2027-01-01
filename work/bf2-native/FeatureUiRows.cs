using System;using System.IO;using System.Linq;using System.Collections.Generic;
namespace BF2Patcher {
internal sealed class FeatureUiRow {
internal readonly string Key,Name;internal readonly string[] Choices,Modules;internal readonly Func<Settings,int> Read;
internal FeatureUiRow(string key,string name,string[] choices,string[] modules,Func<Settings,int> read){Key=key;Name=name;Choices=choices;Modules=modules;Read=read;}
}
internal static class FeatureUiRows {
internal static readonly FeatureUiRow[] All=new FeatureUiRow[]{
new FeatureUiRow("aim","瞄准",new string[]{"单击切换（原版）","按住瞄准","混合瞄准"},new string[]{"hybrid-aim","hold-aim","hybrid-aim"},v=>v.AimMode),
new FeatureUiRow("sprint","奔跑",new string[]{"按住奔跑（原版）","混合奔跑","切换奔跑"},new string[]{"hybrid-sprint","hybrid-sprint","toggle-sprint"},v=>v.SprintMode),
new FeatureUiRow("crouch","蹲下",new string[]{"按住蹲下（原版）","混合蹲下","切换蹲下"},new string[]{"hybrid-crouch","hybrid-crouch","toggle-crouch"},v=>v.CrouchMode),
new FeatureUiRow("mouse-fix","鼠标跳帧修复",new string[]{"关闭","开启"},new string[]{"mouse-fix","mouse-fix"},v=>v.MouseFix),
new FeatureUiRow("large-address","大内存声明",new string[]{"关闭","开启"},new string[]{"large-address","large-address"},v=>v.LargeAddressAware?1:0),
new FeatureUiRow("direction","奔跑方向",new string[]{"原版方向","允许斜向奔跑","全向奔跑"},new string[]{"omni-sprint","diagonal-sprint","omni-sprint"},v=>v.DirectionMode),
new FeatureUiRow("ads-speed","ADS 移速倍率调整",new string[]{"原版速度","自定义倍率"},new string[]{"ads-speed","ads-speed"},v=>v.AdsMode),
new FeatureUiRow("prone-reload","换弹动画保护",new string[]{"关闭","趴下／起身保留换弹"},new string[]{"prone-reload","prone-reload"},v=>v.ProneReload?1:0),
new FeatureUiRow("direct-switch","装备切换",new string[]{"选中后确认（原版）","选择即切换"},new string[]{"direct-switch","direct-switch"},v=>v.DirectSwitch?1:0),
new FeatureUiRow("two-weapon","下一把武器",new string[]{"全部装备循环（原版）","仅主副武器"},new string[]{"two-weapon","two-weapon"},v=>v.TwoWeapon?1:0),
new FeatureUiRow("quick-grenade","快速投雷",new string[]{"切换后投掷（原版）","快捷投雷并回切"},new string[]{"quick-grenade","quick-grenade"},v=>v.QuickGrenade?1:0),
new FeatureUiRow("quick-melee","快速近战",new string[]{"仅切换（原版）","快捷出刀并回切"},new string[]{"quick-melee","quick-melee"},v=>v.QuickMelee?1:0),
new FeatureUiRow("quick-fast","快捷投雷节奏",new string[]{"保留原版时序","利落（分阶段调节）"},new string[]{"quick-fast","quick-fast"},v=>v.QuickFast?1:0),
new FeatureUiRow("melee-fast","快捷出刀节奏",new string[]{"保留原版时序","利落（分阶段调节）"},new string[]{"melee-fast","melee-fast"},v=>v.MeleeFast?1:0),
new FeatureUiRow("hold-reload-idle","长按换弹键触发空闲／检视动作",new string[]{"关闭","开启"},new string[]{"hold-reload-idle","hold-reload-idle"},v=>v.HoldReloadIdle?1:0),
new FeatureUiRow(WeaponActionModule.Key,"武器动作系统",new[]{"可选动作全关","自定义组合","可选动作全开"},new[]{"modern-reload","modern-reload","modern-reload"},v=>WeaponActionModule.Choice(v)),
new FeatureUiRow("fine-rpm","射速精确匹配",new string[]{"原版射速","精确匹配设定 RPM"},new string[]{"fine-rpm","fine-rpm"},v=>v.FineRpm?1:0),
new FeatureUiRow("vehicle-ai-spawn","强制所有载具变成复活点",new string[]{"原版","强制所有载具变成复活点"},new string[]{"vehicle-ai-spawn","vehicle-ai-spawn"},v=>v.VehicleAiSpawn?1:0),
new FeatureUiRow("ai-commander","修复 AI 指挥官",new string[]{"关闭","开启"},new string[]{"ai-commander","ai-commander"},v=>v.AiCommanderFix?1:0),
new FeatureUiRow("weapon-unlock","解锁武器",new string[]{"关闭","开启"},new string[]{"weapon-unlock","weapon-unlock"},v=>v.WeaponUnlock?1:0),
new FeatureUiRow("aim-mode-switch","双瞄准模式切换",new string[]{"关闭","开启（装备栏 1 的近战快捷键）"},new string[]{"aim-mode-switch","aim-mode-switch"},v=>v.AimModeSwitch?1:0),
new FeatureUiRow("ads-mouse","ADS 鼠标 FOV 匹配",new string[]{"原版灵敏度","FOV 比例匹配"},new string[]{"ads-mouse","ads-mouse"},v=>v.AdsMouseMode),
new FeatureUiRow("slide","原生滑铲",new string[]{"关闭","开启"},new string[]{"slide","slide"},v=>v.SlideEnabled?1:0),
new FeatureUiRow("prone-dive","跑动飞扑",new string[]{"关闭","开启"},new string[]{"prone-dive","prone-dive"},v=>v.DiveEnabled?1:0),
new FeatureUiRow("health-regen","呼吸回血",new string[]{"原版生命规则","四段式回血（默认）","COD式完全回血"},new string[]{"health-regen","health-regen","health-regen"},v=>v.HealthRegenMode),
new FeatureUiRow("jetpack","喷气背包",new string[]{"关闭","开启"},new string[]{"jetpack","jetpack"},v=>v.JetpackEnabled?1:0),
new FeatureUiRow("bot-affinity","AI运算分离",new string[]{"关闭","开启"},new string[]{"bot-affinity","bot-affinity"},v=>v.BotAffinity?1:0),
new FeatureUiRow("real-equipment-drop","真实装备掉落",new string[]{"关闭","开启"},new string[]{"real-equipment-drop","real-equipment-drop"},v=>v.RealEquipmentDropEnabled?1:0),
new FeatureUiRow("ads-reload","ADS 换弹",new string[]{"关闭","开启"},new string[]{"ads-reload","ads-reload"},v=>v.AdsReloadEnabled?1:0),
new FeatureUiRow("fire-ads","开火时自由切换瞄准",new string[]{"关闭","开启"},new string[]{"fire-ads","fire-ads"},v=>v.FireAdsEnabled?1:0),
new FeatureUiRow("crawl","匍匐动作改善",new string[]{"关闭","开启"},new string[]{"crawl","crawl"},v=>v.CrawlEnabled?1:0),
new FeatureUiRow("radial-gestures","命令轮盘手势",new string[]{"关闭","开启"},new string[]{"radial-gestures","radial-gestures"},v=>v.RadialGesturesEnabled?1:0),
new FeatureUiRow("custom-kit","自定义兵种配装",new[]{"关闭","开启"},new[]{"custom-kit","custom-kit"},v=>v.CustomKitEnabled?1:0),
new FeatureUiRow("equipment-lifecycle","手持装备首次部署动作",new[]{"关闭","开启"},new[]{"equipment-lifecycle","equipment-lifecycle"},v=>v.EquipmentLifecycleEnabled?1:0),
new FeatureUiRow("fullscreen-native-error","全屏报错弹窗",new[]{"关闭","开启"},new[]{"fullscreen-native-error","fullscreen-native-error"},v=>v.FullscreenErrorHandlingEnabled?1:0),
new FeatureUiRow("modern-reload","换弹分支",new string[]{"关闭","开启"},new string[]{"modern-reload","modern-reload"},v=>v.ModernReload?1:0),
new FeatureUiRow("ads-fov-timing","ADS FOV 延后曲线 [实验性]",new[]{"关闭","开启"},new[]{"ads-fov-timing","ads-fov-timing"},v=>v.AdsFovTimingEnabled?1:0),
new FeatureUiRow("first-person-transition","1P 移动过渡曲线 [实验]",new[]{"关闭","开启"},new[]{"first-person-transition","first-person-transition"},v=>v.FirstPersonTransitionEnabled?1:0),
new FeatureUiRow("missing-texture-fallback","缺失贴图容错",new[]{"关闭","开启"},new[]{"missing-texture-fallback","missing-texture-fallback"},v=>v.MissingTextureFallbackEnabled?1:0),
new FeatureUiRow("lens-magnification-prototype","镜内效果-放大",new[]{"关闭放大","开启放大"},new[]{"lens-magnification-prototype","lens-magnification-prototype"},v=>v.LensMagnificationPrototypeEnabled?1:0),
new FeatureUiRow("ai-enhancement","AI增强",new[]{"关闭","开启（下次启动）"},new[]{"ai-enhancement","ai-enhancement"},v=>v.AiEnhancementEnabled?1:0),
new FeatureUiRow("audio-enhancement","音频修复增强",new[]{"关闭","开启"},new[]{"audio-enhancement","audio-enhancement"},v=>v.AudioEnhancementEnabled?1:0),
new FeatureUiRow("mcx-chamber","膛内留弹",new[]{"关闭","开启"},new[]{"mcx-chamber","mcx-chamber"},v=>v.McxChamberEnabled?1:0),
new FeatureUiRow("dynamic-crosshair","\u771f\u5b9e\u52a8\u6001\u5341\u5b57\u51c6\u661f",new[]{"\u5173\u95ed","\u5f00\u542f"},new[]{"dynamic-crosshair","dynamic-crosshair"},v=>v.DynamicCrosshairEnabled?1:0),
// Append-only canonical draft rows; hidden by the weapon-actions aggregate.
new FeatureUiRow("force-recoil-return","强制原生后座回中",new[]{"关闭","开启"},new[]{"force-recoil-return","force-recoil-return"},v=>v.ForceRecoilReturnEnabled?1:0),
new FeatureUiRow("sprint-fire","允许奔跑开火",new[]{"关闭","开启"},new[]{"sprint-fire","sprint-fire"},v=>v.SprintFireEnabled?1:0),
new FeatureUiRow("jump-fire","允许跳跃开火",new[]{"关闭","开启"},new[]{"jump-fire","jump-fire"},v=>v.JumpFireEnabled?1:0),
new FeatureUiRow("persistent-weapon-crosshair","HUD准星持续显示",new[]{"关闭","开启"},new[]{"persistent-weapon-crosshair","persistent-weapon-crosshair"},v=>v.PersistentWeaponCrosshairEnabled?1:0),
new FeatureUiRow("hud-widescreen","宽屏 HUD 适配",new[]{"关闭","开启"},new[]{"hud-widescreen","hud-widescreen"},v=>HudBackendResources.UiChoice(v.HudWidescreenMode)),
new FeatureUiRow("smoke","烟雾遮蔽",new[]{"关闭","开启"},new[]{"smoke","smoke"},v=>v.SmokeEnabled?1:0),
new FeatureUiRow("generic-holster","手持装备通用收起动作",new[]{"关闭","开启"},new[]{"equipment-lifecycle","equipment-lifecycle"},v=>v.GenericHolsterEnabled?1:0),
new FeatureUiRow("infantry-vault","步兵翻越",new[]{"关闭","开启"},new[]{"infantry-vault","infantry-vault"},v=>v.InfantryVaultEnabled?1:0),
new FeatureUiRow("infantry-swim","步兵游泳",new[]{"关闭","开启"},new[]{"infantry-swim","infantry-swim"},v=>v.InfantrySwimEnabled?1:0),
new FeatureUiRow("handheld-ammo-counting","手持武器弹药计数方式",new[]{"原版弹匣计数","子弹总数计数"},new[]{"modern-reload","modern-reload"},v=>v.HandheldAmmoCountingMode),
new FeatureUiRow("infinite-sprint-stamina","无限奔跑耐力",new[]{"关闭","开启"},new[]{"infinite-sprint-stamina","infinite-sprint-stamina"},v=>v.InfiniteSprintStamina?1:0),
new FeatureUiRow("coop-bot-cap","COOP模式BOT数量可调最大255个",new[]{"关闭","开启"},new[]{"coop-bot-cap","coop-bot-cap"},v=>v.CoopBotCapEnabled?1:0),
new FeatureUiRow("weapon-multi-zoom","多级变焦（默认 V + 滚轮）",new[]{"关闭","开启"},new[]{"weapon-multi-zoom","weapon-multi-zoom"},v=>v.WeaponMultiZoomEnabled?1:0),
};
internal static int Index(string key){int found=Array.FindIndex(All,x=>x.Key==key);if(found<0)throw new InvalidDataException("Unknown UI row: "+key);return found;}
internal static bool IsAudio(int row){return All[row].Key=="audio-enhancement";}
internal static object SelectionValue(int row,int choice){return IsAudio(row)?(object)(choice==1):All[row].Choices[choice];}
internal static int SelectionChoice(int row,object value){return IsAudio(row)?(Convert.ToBoolean(value)?1:0):Array.IndexOf(All[row].Choices,Convert.ToString(value));}
internal static void Validate(IEnumerable<string> modules){var allowed=new HashSet<string>(modules);allowed.Add("audio-enhancement");allowed.Add("smoke");if(All.Select(x=>x.Key).Distinct().Count()!=All.Length)throw new InvalidDataException("Duplicate UI row");foreach(var row in All)if(row.Choices.Length<2||row.Choices.Length!=row.Modules.Length||row.Modules.Any(x=>!allowed.Contains(x)))throw new InvalidDataException("Invalid UI row: "+row.Key);foreach(string key in WeaponActionModule.Keys)if(!All.Any(row=>row.Key==key))throw new InvalidDataException("Missing weapon-action draft row: "+key);if(!allowed.SetEquals(All.SelectMany(x=>x.Modules)))throw new InvalidDataException("Catalog/UI coverage mismatch");}
} }
