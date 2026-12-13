using System;using System.IO;
namespace BF2Patcher {
 internal static class AudioEnhancementReadiness {
  // Build-time availability is not evidence of Windows/private-host/gameplay acceptance.
  internal const bool Ready=true;
  internal const string Windows7Warning="音频组件要求 Windows 7 SP1 或更高版本";
  internal const string Description="随附 AudioRedux 1.3.0：保留 HRTF 定位；开启 HRTF 时为适用声源补偿近处低频，并在预设、对象或设备事件中重试暂时失败的 EAX 设置。沿用其他兼容组件时，以其实际功能为准。\r\n\r\n默认关闭；应用后下次启动生效。保留现有音频配置和 alsoft.ini；诊断日志默认关闭。System OpenAL 选项使用本组件的默认设备。关闭后沿用游戏根目录已有的音频组件。\r\n\r\n普通应用保留兼容的现有私有三件；未知身份显示为自定义 / 未确认兼容。需要替换为本版配套组件时，使用“升级 / 修复音频组件”，修改器会更新整组三件。关闭时移除有安装记录且内容完整匹配的三件，保留用户自放或修改过的组件。\r\n\r\n音频三件以 Windows 7 SP1 为目标构建；这不代表整个修改器或其他组件均已通过 Win7 实测。实际设备、模组音效和性能仍需实机确认。";
  internal static bool SupportsSystem(Version version) {
   return version!=null&&(version.Major>6||(version.Major==6&&(version.Minor>1||(version.Minor==1&&version.Build>=7601))));
  }
  internal static bool CanSelectOn {
   get {try{return SupportsSystem(Environment.OSVersion.Version);}catch{return false;}}
  }
  internal static void RequireForApply(Settings settings) {
   // OFF returns before OS queries, private file inspection, or any loader work.
   if(!settings.AudioEnhancementEnabled)return;
   Version version;try{version=Environment.OSVersion.Version;}catch{throw new InvalidOperationException("无法确认系统支持，音频修复增强未启用；未提交文件。");}
   if(!SupportsSystem(version))throw new InvalidOperationException(Windows7Warning+"；音频修复增强未启用，未提交文件。");
   AudioEnhancementComponents.VerifyEmbedded();
  }
 }
}
