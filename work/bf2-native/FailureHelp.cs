using System;
using System.IO;
using System.Runtime.InteropServices;
namespace BF2Patcher {
    public static class FailureHelp {
        public const string GameHint="请选择实际运行游戏的 EXE（也可能叫 bf2unlocks.exe），不是启动器；自动定位仅供参考。";
        public const string RuntimeUrl="https://dotnet.microsoft.com/zh-cn/download/dotnet-framework/net48";
        public static string Help {
            get {
                if(UiLanguage.IsEnglish)return "Select the executable that actually runs the game (it may be named bf2unlocks.exe), not a launcher. Automatic discovery is only a guide. Check your shortcut's target; changing one EXE does not update other copies.\r\n\r\nThe modifier uses .NET Framework 4.x. Install Microsoft .NET Framework 4.8 Runtime; Windows 7 requires SP1 and Framework 4.8, not 4.8.1. Neither .NET 6/8 nor the SDK is required.\r\n"+RuntimeUrl+"\r\n\r\nIf the runtime is missing, Windows may prevent the window from opening. Follow the system prompt or use Microsoft's repair tool. If the modifier opens but cannot write, check the reported path, whether the game has exited, permissions, disk space, and patch compatibility. The modifier does not need to remain open after applying changes.";
                return GameHint+"\r\n可查看游戏快捷方式的目标；若目标是启动器，请确认它实际启动的游戏程序。修改一个 EXE 不会同步修改其他 EXE。\r\n\r\n修改器使用 .NET Framework 4.x，建议安装微软 .NET Framework 4.8 Runtime（运行时）。Windows 7 请使用 SP1，并安装 .NET Framework 4.8（不是 4.8.1）。不是 .NET 6/8，也不需要 SDK。\r\n"+RuntimeUrl+"\r\n\r\n若缺少运行环境，程序可能在窗口出现前就被 Windows 拦下，无法显示自己的错误提示。请按系统提示安装；已安装时可使用微软修复工具排查。\r\n\r\n已能打开修改器时，写入失败通常不是缺少 Framework。请按错误详情检查文件路径、游戏是否退出、文件权限、磁盘空间和补丁兼容性。\r\n运行时只供修改器使用，修改完成后无需保持修改器运行。";
            }
        }
        public static string Describe(Exception exception,string action,string target) {
            Exception e=exception;
            while((e is System.Reflection.TargetInvocationException || e is TypeInitializationException) && e.InnerException!=null)e=e.InnerException;
            int code=Marshal.GetHRForException(e)&0xffff;
            string hint;
            if(UiLanguage.IsEnglish) {
                if(e is DllNotFoundException || e is TypeLoadException || e is FileLoadException || (e is FileNotFoundException && ((FileNotFoundException)e).FileName!=null && ((FileNotFoundException)e).FileName.StartsWith("System.",StringComparison.OrdinalIgnoreCase)))
                    hint="A runtime component could not be loaded. Install or repair .NET Framework 4.8 Runtime and check the modifier files: "+RuntimeUrl;
                else if(e is UnauthorizedAccessException)hint="Check the file and directory permissions, read-only attributes, and any security software. Protected folders may require administrator access.";
                else if(e is FileNotFoundException || e is DirectoryNotFoundException)hint="The file or directory was not found. Select the actual game EXE and check that it has not been moved or deleted.";
                else if(e is IOException && (code==32 || code==33))hint="The file is in use. Exit the selected game and any launcher or modifier using the file, then reload disk state.";
                else if(e is IOException && (code==112 || code==39))hint="Free disk space for the game file and temporary transaction files, then retry.";
                else if(e is BadImageFormatException || e is InvalidDataException)hint="The file format check failed. Verify that the selected file is the game EXE.";
                else hint=null;
                return UiLanguage.Translate(action)+" did not complete.\r\n"+(String.IsNullOrEmpty(target)?"":"File: "+target+"\r\n")+
                    "\r\nReason: "+UiLanguage.TranslateError(e.Message)+(hint==null?"":"\r\n\r\n"+hint)+"\r\nError type: "+e.GetType().Name+" (0x"+Marshal.GetHRForException(e).ToString("X8")+")";
            }
            if(e is DllNotFoundException || e is TypeLoadException || e is FileLoadException || (e is FileNotFoundException && ((FileNotFoundException)e).FileName!=null && ((FileNotFoundException)e).FileName.StartsWith("System.",StringComparison.OrdinalIgnoreCase)))
                hint="运行组件无法加载。请安装或修复 .NET Framework 4.8 Runtime，并确认修改器 EXE 完整。下载："+RuntimeUrl;
            else if(e is UnauthorizedAccessException)
                hint="文件或目标目录没有写入权限。请检查只读属性和目录权限；受保护目录可尝试以管理员身份运行。若安全软件拦截，请查看其记录。";
            else if(e is FileNotFoundException || e is DirectoryNotFoundException)
                hint="找不到文件或目录。请重新浏览选择实际启动游戏的 EXE，确认文件未被移动或删除。";
            else if(e is IOException && (code==32 || code==33))
                hint="文件正被占用。退出所选 EXE 对应的游戏，以及可能占用文件的启动器或其他修改器，再重新读取状态。";
            else if(e is IOException && (code==112 || code==39))
                hint="磁盘空间不足。请为游戏文件及本次写入的暂存文件腾出空间后重试。";
            else if(e is BadImageFormatException || e is InvalidDataException)
                hint="文件格式检查未通过，请确认选择的是实际游戏 EXE。";
            else hint=null;
            return action+"未完成。\r\n"+(String.IsNullOrEmpty(target)?"":"文件："+target+"\r\n")+"\r\n原因："+e.Message+(hint==null?"":"\r\n\r\n"+hint)+"\r\n错误类型："+e.GetType().Name+"（0x"+Marshal.GetHRForException(e).ToString("X8")+"）";
        }
    }
}
