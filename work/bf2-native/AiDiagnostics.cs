using System;using System.IO;using System.Linq;using System.Diagnostics;using System.Runtime.InteropServices;
namespace BF2Patcher {
    internal static class AiDiagnostics {
        [DllImport("kernel32.dll",SetLastError=true)]static extern IntPtr OpenProcess(uint access,bool inherit,int pid);
        [DllImport("kernel32.dll",SetLastError=true)]static extern bool ReadProcessMemory(IntPtr handle,IntPtr address,byte[] buffer,UIntPtr count,out UIntPtr read);
        [DllImport("kernel32.dll")]static extern bool CloseHandle(IntPtr handle);
        static byte[] Read(IntPtr h,IntPtr b,int rva,int size){var data=new byte[size];UIntPtr n;if(!ReadProcessMemory(h,new IntPtr(b.ToInt64()+rva),data,(UIntPtr)(uint)size,out n)||n.ToUInt64()!=(ulong)size)throw new System.ComponentModel.Win32Exception(Marshal.GetLastWin32Error());return data;}
        static string Hex(byte[] data){return BitConverter.ToString(data).Replace("-","");}
        static uint[] Words(byte[] data,uint magic){if(BitConverter.ToUInt32(data,0)!=magic)throw new InvalidDataException("运行时诊断标记不匹配；未读取其它版本状态。");return Enumerable.Range(0,data.Length/4).Select(i=>BitConverter.ToUInt32(data,i*4)).ToArray();}
        internal static string Interpret(uint attempts,uint bound,uint avoid,uint disabled,uint group,uint restore,uint fallback){
            if(group==3||group==4)return "已回退原回调：处理器组不适用或组检查 API 不可用。";
            if(disabled!=0)return "故障停用：恢复失败 "+restore+" 次，备用恢复失败 "+fallback+" 次。请正常退出并重启游戏；停用不等于恢复成功。";
            if(attempts==0)return "已写入，但尚未进入 Bot 回调；进入有 Bot 的对局后再读取。";
            if(bound==0)return "回调已进入，但没有确认成功绑定目标 CPU。";
            if(avoid==10)return "AI 更新阶段绑定已成功；同一线程同步串行执行，未改 CPU Sets。";
            if(avoid==2)return "核心绑定已成功，默认 CPU Sets 避让已完成一次读回确认。";
            if(avoid==0)return "核心绑定已尝试；软避让尚未确认初始化。";
            return "核心绑定已成功；软避让状态 "+avoid+"："+(avoid==3?"系统 API 不可用":avoid==4?"保留已有外部默认集合":avoid==5?"处理器组/可用核心余量不适用":avoid==6?"API 调用失败":avoid==7?"枚举数据无效":avoid==8?"设置后读回不明":avoid==9?"写前发现外部集合改变":"未知状态");
        }
        public static string Inspect(FeatureEngine engine,string selected){
            var binding=InstallationBinding.Read(selected);
            selected=binding.Target;
            const int imageLimit=128*1024*1024;
            byte[] image;
            var observed=WindowsFileOps.Read(selected,imageLimit,out image);
            if(!observed.Exists)throw new FileNotFoundException("诊断目标已不存在。",selected);
            var state=engine.InspectObservedImage(image,observed.SHA256,PythonRuntimeUpgradeService.ResolveObservedApplyRoute(binding,image));
            if(!state.RuntimeDiagnosticsCapability)return "请先使用本构建应用 AI运算分离并启动游戏；旧候选不共用诊断地址。";
            if(!state.Config.BotAffinity)return "所选 EXE 未开启 AI运算分离。";
            var processes=GameProcess.Inspect(selected);if(processes.Unknown.Count>0)return "有游戏进程无法核对身份；停止诊断。可使用管理员身份运行修改器后重试。";
            if(processes.Matches.Count!=1)return "需要唯一一个正在运行的所选游戏进程；当前匹配 "+processes.Matches.Count+" 个。";
            using(var p=Process.GetProcessById(processes.Matches[0].Id)){
                var creation=p.StartTime.ToUniversalTime();var module=p.MainModule;
                if(!TargetPath.Same(TargetPath.Resolve(module.FileName),selected))throw new IOException("运行路径与所选目标不同。");
                IntPtr h=OpenProcess(0x1010,false,p.Id);if(h==IntPtr.Zero)throw new System.ComponentModel.Win32Exception(Marshal.GetLastWin32Error());
                try{
                    var prefix=Enumerable.Range(0,AiDiagnosticInfo.WrapperHex.Length/2).Select(i=>Convert.ToByte(AiDiagnosticInfo.WrapperHex.Substring(i*2,2),16)).ToArray();
                    foreach(int offset in AiDiagnosticInfo.WrapperRelocations){uint value=unchecked((uint)(BitConverter.ToUInt32(prefix,offset)+module.BaseAddress.ToInt64()-0x400000));Array.Copy(BitConverter.GetBytes(value),0,prefix,offset,4);}
                    if(Hex(Read(h,module.BaseAddress,AiDiagnosticInfo.CallRva,AiDiagnosticInfo.CallHex.Length/2))!=AiDiagnosticInfo.CallHex.ToUpperInvariant()||Hex(Read(h,module.BaseAddress,AiDiagnosticInfo.WrapperRva,64))!=Hex(prefix))throw new InvalidDataException("加载代码与本候选不一致，未解释运行状态。");
                    var affinity=Words(Read(h,module.BaseAddress,AiDiagnosticInfo.AffinityRva,64),0x30504941);var avoid=Words(Read(h,module.BaseAddress,AiDiagnosticInfo.AvoidRva,32),0x31535043);var recovery=Words(Read(h,module.BaseAddress,AiDiagnosticInfo.RecoveryRva,16),0x32524341);var group=Words(Read(h,module.BaseAddress,AiDiagnosticInfo.GroupRva,16),0x31505247);
                    if(p.HasExited||p.StartTime.ToUniversalTime()!=creation)throw new IOException("采样期间进程身份改变，请重读。");
                    WindowsFileOps.RequireMatch(selected,observed,imageLimit);
                    string summary=Interpret(affinity[1],affinity[2],avoid[2],recovery[3],group[1],recovery[1],recovery[2]);
                    return "诊断目标："+selected+"\r\n"+summary+"\r\nPID："+p.Id+"；进程组："+group[2]+"；线程组："+group[3]+"\r\nCPU Sets：本实现不修改\r\n回调进入/绑定成功："+affinity[1]+" / "+affinity[2]+"；策略标记："+avoid[2]+"\r\n本次仅一次性只读；计数不是原子快照，不证明性能改善。";
                }finally{CloseHandle(h);}
            }
        }
    }
}
