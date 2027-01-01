using System;using System.Linq;
namespace BF2Patcher {
internal sealed class WeaponActionCapability {
 internal readonly string Key,Name,Hint;
 internal WeaponActionCapability(string key,string name,string hint){Key=key;Name=name;Hint=hint;}
}
// One user-facing module, retaining the accepted per-capability gates and wire keys.
internal static class WeaponActionModule {
 internal const string Key="weapon-actions";
 internal const string FastReloadReuseLabel="快换复用速度倍率（倍）";
 internal const string FastReloadReuseHint="默认 1.50 倍。仅快换借用非空仓动作时按此倍率播放，时长随倍率缩短；专用快换动作按配置时长或动作自身时长播放。";
 internal const string MultiZoomWheelThresholdLabel="滚轮切档阈值（格，默认 2）";
 internal const string MultiZoomWheelThresholdNote="每格按标准滚轮 120 增量计；累计滚动达到此距离才切换一档。默认 2 比旧的 1 格更稳；范围 1–5。只影响按住变焦键时的滚轮切档，不影响普通滚轮切枪。修改在应用并重新启动游戏后生效。";
 internal const string MultiZoomWheelDiscardLabel="切档后丢弃超出部分（默认开启）";
 internal const string MultiZoomWheelDiscardNote="开启时：切一档后丢弃全部累计量，并进入下方的固定等待；等待期间滚轮量丢弃，等待结束后即使持续滚动也可重新累计。关闭时：切档后扣减阈值并保留余量，等待时间完全不生效，累计达到阈值即可继续切档。";
 internal const string MultiZoomWheelWaitLabel="每次切档等待时间（秒，默认 0.30）";
 internal const string MultiZoomWheelWaitNote="范围 0.00–5.00 秒（两位小数），箭头步进 0.05；仅在上方“切档后丢弃超出部分”开启且多级变焦可用时可调；0.00 表示切档后无等待。";
 internal static readonly WeaponActionCapability[] Capabilities={
  new WeaponActionCapability("force-recoil-return","强制原生后座回中","默认开启；对正常原生后座曲线固定回中标志为1，使用原有反向曲线补偿，不保证绝对像素回中。关闭遵循模组原配置，不强制为0。"),
  new WeaponActionCapability("sprint-fire","允许奔跑开火","默认开启；放开原生奔跑开火消息门并协调切换／混合奔跑输入。保留方向、姿态及换弹／无弹限制；关闭恢复原生门和开火取消奔跑规则。武器 INI 可填 Fire.sprint on 或 off，留空跟随全局。"),
  new WeaponActionCapability("jump-fire","允许跳跃开火","默认开启；仅取消已受理跳跃后的专用禁火等待，不清除其它姿态、换弹或组件限制。关闭使用原生实时等待值。武器 INI 可填 Fire.jump on 或 off，留空跟随全局。"),
  new WeaponActionCapability("mcx-chamber","膛内留弹","支持的本地弹匣武器非空仓换弹保留一发。Ammo.chamber 留空按下方两项容量设置判断，默认 7–75 发，含两端。填 off 关闭。填 on 可跳过容量范围，仍需满足原生弹匣和装填条件。"),
  new WeaponActionCapability("equipment-lifecycle","手持装备首次部署动作","优先使用武器的首次部署动作。可选择仅出生部署触发，或出生部署和捡起兵种装备都触发。普通切枪只走普通拿出动作。"),
  new WeaponActionCapability("generic-holster","手持装备通用收起动作","默认开启。受支持的第一人称手持装备切换前按可调轨迹收起。显示帧不可用或正在执行其它机械动作时沿用原生切换。"),
  new WeaponActionCapability("aim-mode-switch","主/侧瞄与组合镜","已有双瞄动画图的武器可通过 INI 接入侧瞄；符合条件的普通武器使用进瞄半程作为通用侧瞄。通用侧瞄在填写了 Aim.side.zoomFov（含 0）时按该值；留空或省略时，单档主瞄按当前主瞄计算并受下方上限约束，多档主瞄（至少 2 个 ADS 档）统一用 1× 腰射视野。下移仅用于通用动作。通用侧瞄可为原本没有腰射准星的武器补充十字准星。"),
  new WeaponActionCapability("fine-rpm","精确射速匹配","沿用原精确射速实现，使受支持武器的实际射速匹配设定 RPM；不增加射速参数或改动武器模板。"),
  new WeaponActionCapability("fire-ads","开火中自由进出瞄准","持续开火时可进入或退出瞄准，保留原有射速、弹药与换弹限制。"),
  new WeaponActionCapability("weapon-multi-zoom","多级变焦（默认 V + 滚轮）","默认开启。仅在“瞄准”为单击切换（原版）或按住瞄准时可用；启用混合瞄准时不可用。开启后，在 ADS 下按住变焦键（默认 V）并滚动鼠标滚轮，按武器原生档位放大／缩小；按住期间滚轮不会切换武器，变焦键原有绑定暂不生效。滚轮需累计达到设置的阈值（默认 2 格，范围 1–5）才切一档；可设置是否丢弃切档超出部分（默认开启）与每次切档等待时间（默认 0.30 秒，范围 0.00–5.00）。开启丢弃时，切一档后丢弃全部累计量并开始等待，等待期间滚轮量丢弃，等待结束后即使持续滚动也可重新累计；关闭丢弃时，切档后扣减阈值并保留余量，累计达到阈值即可继续切档，等待时间完全不生效。单击切换瞄准时，ADS 中再次点击右键直接退出 ADS。可在下方更换按键、阈值和两项滚轮选项。侧瞄可从任意主瞄档位进入，返回主瞄时恢复原主档；退出 ADS 后按当前武器保留主瞄档位，复活、换图或切换兵种后清空。"),
  new WeaponActionCapability("modern-reload","换弹分支","有弹时短按换弹，首次松开后 180 ms 内再次按下，再短按松开可请求快换。空仓使用 BF2 原生换弹的动作、声音和时长。"+FastReloadReuseHint),
  new WeaponActionCapability("ads-reload","ADS 换弹","默认开启。受支持的第一人称武器换弹时可保持、进入或退出瞄准。武器 INI 可填 Reload.ads off 单独关闭，留空跟随全局。"),
  new WeaponActionCapability("prone-reload","姿态切换保留换弹","趴下或起身时保留正在进行的换弹动作。"),
  new WeaponActionCapability("hold-reload-idle","长按换弹键触发空闲／检视动作","短按仍换弹。长按优先播放可用的空闲／检视动作，缺少可用检视动作时才播放原生快慢机动作，实际开火模式保持原样。")
 };
 internal static readonly string[] SectionTitles={"瞄准与开火","换弹、检视与弹药","取枪与收枪"};
 internal static int SectionIndex(string key){
  switch(key){
   case "modern-reload":case "prone-reload":case "hold-reload-idle":case "mcx-chamber":case "ads-reload":return 1;
   case "equipment-lifecycle":case "generic-holster":return 2;
   default:return 0;
  }
 }
 internal static string[] Keys {get{return Capabilities.Select(x=>x.Key).ToArray();}}
 internal static bool Enabled(Settings s,string key){return SettingsRegistry.FeatureEnabled(key,s);}
 internal static int Choice(Settings s){var optional=Keys.Where(k=>!SettingsRegistry.IsFixedFeature(k)).ToArray();int count=optional.Count(k=>Enabled(s,k));return count==0?0:count==optional.Length?2:1;}
 internal static void SetAll(Settings s,bool enabled){foreach(string key in Keys)s.Set(key,SettingsRegistry.IsFixedFeature(key)||enabled);}
 internal static void ResetDefaults(Settings s){
  var d=new Settings();foreach(string key in Keys)s.Set(key,Enabled(d,key));
  s.CopyGenericHolsterParameters(d);s.CopyAdsReloadParameters(d);s.CopyDefaultSideParameters(d);s.FirstDeployTriggerMode=d.FirstDeployTriggerMode;s.InspectMs=d.InspectMs;
  s.ChamberCapacityThreshold=d.ChamberCapacityThreshold;
  s.ChamberCapacityMaximum=d.ChamberCapacityMaximum;
  s.FastReloadReusePercent=d.FastReloadReusePercent;
  s.WeaponMultiZoomKey=d.WeaponMultiZoomKey;
  s.WeaponMultiZoomWheelThreshold=d.WeaponMultiZoomWheelThreshold;
  s.WeaponMultiZoomWheelDiscardExcess=d.WeaponMultiZoomWheelDiscardExcess;
  s.WeaponMultiZoomWheelStepWaitMs=d.WeaponMultiZoomWheelStepWaitMs;
 }
 internal static bool Available(Settings settings,string key){
  return key!="weapon-multi-zoom"||settings.AimMode!=2;
 }
 internal const string MultiZoomHybridWarning="当前“瞄准”为混合瞄准：多级变焦不可用。请先在主界面将“瞄准”改为“单击切换（原版）”或“按住瞄准”。";
 internal const string MultiZoomKeyConflictWarning="此按键与热成像开关按键相同：多级变焦不可用。请更换变焦按键，或先修改热成像开关按键。";
 internal static string Summary(Settings settings){
  var optional=Keys.Where(key=>!SettingsRegistry.IsFixedFeature(key)).ToArray();
  int count=optional.Count(key=>Enabled(settings,key));
  string zoomNote="";
  if(Enabled(settings,"weapon-multi-zoom")){
   if(!Available(settings,"weapon-multi-zoom"))
    zoomNote=UiLanguage.IsEnglish?" Multi-level zoom is unavailable while Hybrid aim is active.":" 混合瞄准启用时，多级变焦不可用。";
   else if(settings.WeaponMultiZoomKey==settings.LensThermalToggleKey)
    zoomNote=UiLanguage.IsEnglish?" Multi-level zoom is unavailable because its zoom key matches the thermal toggle key.":" 变焦按键与热成像开关按键相同，多级变焦不可用。";
  }
  if(UiLanguage.IsEnglish){
   string shown=count==0?"all optional actions off":count==optional.Length?"all optional actions on":"some optional actions on";
   return "Core actions are always enabled; "+shown+(count==0?"":" ("+count+" / "+optional.Length+")")+zoomNote;
  }
  string summary=count==0?"可选动作全关":(count==optional.Length?"可选动作全开":"可选动作部分开启")+"（"+count+" / "+optional.Length+"）";
  return "基础功能固定开启；"+summary+zoomNote;
 }
 internal static bool Contains(string key){return Keys.Contains(key);}
 internal const string Description="武器动作系统管理拿出、瞄准、开火、换弹、检视和收枪。\r\n\r\n拿出 → 持枪 ⇄ 瞄准／开火 ⇄ 换弹 → 持枪 → 收枪 → 切换装备。\r\n\r\n收枪进行时先完成当前动作再切换装备；开火、真实换弹与切枪优先于检视。换弹按弹匣状态、短按／双击和瞄准状态选择已有分支，支持时允许换弹中进出瞄准。\r\n\r\n点击「配置武器动作」按用途选择能力。标为内置的能力保持开启，相关参数仍可调。动态准星和 HUD 准星持续显示在「HUD 与镜片」调整。ADS 换弹和手持装备通用收起动作默认开启，可独立关闭。配置后点击主窗口「确认并应用」保存。";
 internal const string Help="后座回中、奔跑开火和跳跃开火默认开启，可分别关闭。武器 INI 中的 Fire.sprint 和 Fire.jump 可单独设为 on 或 off，留空跟随全局。动态准星与 HUD 准星持续显示在「HUD 与镜片」设置。\r\n\r\n首次部署动作默认在出生部署及捡起兵种装备时触发，也可改为仅出生部署。普通切枪使用普通拿出动作。通用收枪默认开启，显示不可用或机械动作忙碌时沿用原生切换。\r\n\r\n主／侧瞄使用游戏当前装备栏 1 的近战快捷键。MCX 在 ADS 中短按切换主／侧瞄，长按 400 ms 翻镜；腰射翻镜使用当前武器键。换弹期间不接受翻镜请求。\r\n\r\n有弹时短按换弹，首次松开后 180 ms 内再次按下，再短按松开可请求快换。缺少专用快换动作时可复用非空仓动作，速度默认 1.50 倍。空仓使用原生换弹资源。长按换弹键优先播放可用的检视动作，没有候选时播放原生快慢机动作，实际开火模式不变。ADS 换弹默认开启；武器 INI 的 Reload.ads 填 off 可单独关闭，留空跟随全局。\r\n\r\n膛内留弹适用于支持的本地弹匣武器：非空仓换弹时保留一发。原生弹匣容量高于低容量阈值且不超过容量上限时适用，默认 7–75 发，含两端。两项都可调整。上限不高于低容量阈值时，留空的武器不触发。Ammo.chamber 填 off 可单独关闭，填 on 可跳过容量范围。逐发装填及不支持的状态沿用原生。\r\n\r\n逐武器配置放在武器文件夹的 BF2OE 子目录，文件名与 .tweak 同名，例如 xxx.tweak 对应 BF2OE/xxx.ini。配置字段、动作和音效要求见内置武器动作教程；自定义动作需要武器本身支持。关闭可选能力不会清除已选参数，恢复默认只重置本系统的开关和参数。";
}}
