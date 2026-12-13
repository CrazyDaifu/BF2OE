using System;using System.IO;using System.Text;using System.Diagnostics;using System.Threading.Tasks;
namespace BF2Patcher {
 internal static class ProfilePreflight {
  internal static string Check(string profile,string graph){
   if(!String.Equals(Path.GetExtension(profile),".ini",StringComparison.OrdinalIgnoreCase))
    throw new InvalidDataException("请选择与武器 .tweak 同名的 .ini 配置文件。");
   if(!File.Exists(profile)||new FileInfo(profile).Length>16384)throw new InvalidDataException("Profile 文件不存在或超过 16384 字节："+profile);
   byte[] bytes;using(var source=typeof(ProfilePreflight).Assembly.GetManifestResourceStream("BF2OE.ProfileCheck.exe")){if(source==null)throw new InvalidDataException("缺少本版本离线预检工具，请重新构建完整源码包。");using(var m=new MemoryStream()){source.CopyTo(m);bytes=m.ToArray();}}
   string hash=PatchEngine.Hash(bytes),folder=Path.Combine(Path.GetTempPath(),"BF2OE.ProfileCheck",hash);Directory.CreateDirectory(folder);string tool=Path.Combine(folder,"BF2OE.ProfileCheck.exe");
   if(!File.Exists(tool))using(var output=new FileStream(tool,FileMode.CreateNew,FileAccess.Write,FileShare.Read))output.Write(bytes,0,bytes.Length);
   if(PatchEngine.Hash(File.ReadAllBytes(tool))!=hash)throw new InvalidDataException("离线预检工具内容已改变；停止执行。");
   var info=new ProcessStartInfo(tool,Quote(Path.GetFullPath(profile))+(String.IsNullOrEmpty(graph)?"":" "+Quote(Path.GetFullPath(graph)))){UseShellExecute=false,CreateNoWindow=true,RedirectStandardOutput=true,RedirectStandardError=true,StandardOutputEncoding=Encoding.UTF8,StandardErrorEncoding=Encoding.UTF8};
   using(var process=Process.Start(info)){Task<string> stdout=process.StandardOutput.ReadToEndAsync(),stderr=process.StandardError.ReadToEndAsync();if(!process.WaitForExit(10000)){process.Kill();throw new IOException("离线预检超时；未改动 Profile 或游戏文件。");}return "离线检查退出码："+process.ExitCode+"\r\n"+stdout.Result+stderr.Result;}
  }
  static string Quote(string value){if(value.IndexOf('"')>=0)throw new ArgumentException("文件路径含无效引号。");return "\""+value+"\"";}
 }
}
