using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Text;
using System.Runtime.InteropServices;
namespace BF2Patcher {
    public sealed class GameProcessEntry {
        public int Id {get;set;}
        public long StartTicks {get;set;}
    }
    public sealed class GameProcessState {
        public List<GameProcessEntry> Matches=new List<GameProcessEntry>();
        public List<int> Unknown=new List<int>();
        public bool SafeToModify {get{return Matches.Count==0&&Unknown.Count==0;}}
    }
    public static class GameProcess {
        [DllImport("kernel32.dll",SetLastError=true)]static extern IntPtr OpenProcess(uint access,bool inherit,int pid);
        [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)]static extern bool QueryFullProcessImageName(IntPtr handle,uint flags,StringBuilder name,ref uint size);
        [DllImport("kernel32.dll")]static extern bool CloseHandle(IntPtr handle);
        static string QueryPath(int pid){
            IntPtr handle=OpenProcess(0x1000,false,pid);
            if(handle==IntPtr.Zero){
                int error=Marshal.GetLastWin32Error();
                if(error==87)return null; // The PID from the process snapshot has exited.
                throw new System.ComponentModel.Win32Exception(error);
            }
            try{
                var name=new StringBuilder(32768);
                uint size=(uint)name.Capacity;
                if(!QueryFullProcessImageName(handle,0,name,ref size))
                    throw new System.ComponentModel.Win32Exception(Marshal.GetLastWin32Error());
                return name.ToString();
            }finally{CloseHandle(handle);}
        }
        static string ResolveProcessPath(string path){
            try{return TargetPath.Resolve(path);}
            catch(FileNotFoundException){}
            catch(DirectoryNotFoundException){}
            // The process can still hold its image after the directory entry was
            // removed. Bind that name to its actual parent without opening the EXE.
            string full=Path.GetFullPath(path);
            return Path.Combine(WindowsFileOps.ResolveDirectoryPath(Path.GetDirectoryName(full)),Path.GetFileName(full));
        }
        static bool SamePath(string a,string b){return TargetPath.Same(ResolveProcessPath(a),ResolveProcessPath(b));}
        public static GameProcessState Inspect(string path){
            var state=new GameProcessState();path=Path.GetFullPath(path);
            foreach(var p in Process.GetProcessesByName(Path.GetFileNameWithoutExtension(path)))using(p){
                try{
                    if(p.Id==Process.GetCurrentProcess().Id)continue;
                    string actual=QueryPath(p.Id);
                    if(actual!=null&&SamePath(actual,path))state.Matches.Add(new GameProcessEntry{Id=p.Id,StartTicks=p.StartTime.ToUniversalTime().Ticks});
                }catch(InvalidOperationException){}
                catch(System.ComponentModel.Win32Exception){state.Unknown.Add(p.Id);}
                catch(IOException){state.Unknown.Add(p.Id);}
                catch(UnauthorizedAccessException){state.Unknown.Add(p.Id);}
            }
            return state;
        }
        public static void RequireStopped(string path){
            var state=Inspect(path);
            if(state.Matches.Count>0)throw new InvalidOperationException("游戏正在运行，请先退出游戏后再修改。");
            if(state.Unknown.Count>0)throw new InvalidOperationException("无法确认同名进程路径，请先退出游戏后再修改。");
        }
        public static void RequireDirectoryStopped(string path){
            if(SamePath(Process.GetCurrentProcess().MainModule.FileName,path))throw new IOException("所选文件是修改器自身，请选择游戏 EXE。");
            string root=Path.GetDirectoryName(ResolveProcessPath(path));
            string selected=Path.GetFileNameWithoutExtension(path);
            foreach(var p in Process.GetProcesses())using(p){
                string name;
                try{
                    if(p.Id==Process.GetCurrentProcess().Id)continue;
                    name=p.ProcessName;
                }catch(InvalidOperationException){continue;}
                catch(System.ComponentModel.Win32Exception){continue;}
                if(!name.StartsWith("BF2",StringComparison.OrdinalIgnoreCase)&&!String.Equals(name,selected,StringComparison.OrdinalIgnoreCase))continue;
                string actual;
                try{
                    // The image query only needs limited rights, including for elevated processes.
                    actual=QueryPath(p.Id);
                    if(actual==null)continue;
                    actual=ResolveProcessPath(actual);
                }catch(InvalidOperationException){continue;}
                catch(Exception error){
                    if(!(error is System.ComponentModel.Win32Exception)&&!(error is IOException)&&!(error is UnauthorizedAccessException))throw;
                    throw new IOException("无法确认游戏进程目录，请正常退出游戏后再修改。",error);
                }
                if(TargetPath.Same(Path.GetDirectoryName(actual),root))throw new IOException("此游戏目录仍有运行中的进程，请正常退出后再修改。");
            }
        }
        public static void PrepareForModification(string path){
            if(SamePath(Process.GetCurrentProcess().MainModule.FileName,path))throw new IOException("所选文件是修改器自身，请选择游戏 EXE。");
            RequireStopped(path);RequireDirectoryStopped(path);
        }
        public static void Terminate(string path,IEnumerable<GameProcessEntry> selected){
            foreach(var entry in selected){
                Process p;
                try{p=Process.GetProcessById(entry.Id);}catch(ArgumentException){continue;}
                using(p){
                    if(p.Id==Process.GetCurrentProcess().Id||p.HasExited)continue;
                    if(p.StartTime.ToUniversalTime().Ticks!=entry.StartTicks||!SamePath(p.MainModule.FileName,path))
                        throw new InvalidOperationException("进程身份已变化，已停止终止操作；请刷新状态。");
                    p.Kill();if(!p.WaitForExit(10000))throw new IOException("等待游戏进程退出超时，未执行修改。");
                }
            }
        }
#if VERIFICATION
        public static object Test(){
            string root=Path.Combine(Path.GetTempPath(),"bf2-process-test-"+Guid.NewGuid().ToString("N"));
            string name="BF2Probe"+Guid.NewGuid().ToString("N")+".exe";
            var paths=new[]{Path.Combine(root,"a",name),Path.Combine(root,"b",name)};
            var children=new List<Process>();var passed=new List<string>();
            Action<bool,string> check=(ok,label)=>{if(!ok)throw new Exception("Process test: "+label);passed.Add(label);};
            try{
                foreach(string path in paths){Directory.CreateDirectory(Path.GetDirectoryName(path));File.Copy(System.Reflection.Assembly.GetExecutingAssembly().Location,path);children.Add(Process.Start(new ProcessStartInfo(path,"--process-fixture"){UseShellExecute=false,CreateNoWindow=true,WindowStyle=ProcessWindowStyle.Hidden}));}
                var state=Inspect(paths[0]);check(state.Matches.Count==1&&state.Matches[0].Id==children[0].Id,"same-name-different-path-filter");
                bool rejected=false;try{RequireStopped(paths[0]);}catch(InvalidOperationException){rejected=true;}check(rejected,"running-blocks-write");
                rejected=false;try{Terminate(paths[1],state.Matches);}catch(InvalidOperationException){rejected=true;}check(rejected&&!children[0].HasExited&&!children[1].HasExited,"wrong-path-kill-refused");
                var stale=new[]{new GameProcessEntry{Id=state.Matches[0].Id,StartTicks=0}};
                rejected=false;try{Terminate(paths[0],stale);}catch(InvalidOperationException){rejected=true;}check(rejected&&!children[0].HasExited,"PID-reuse-identity-refused");
                Terminate(paths[0],state.Matches);check(children[0].WaitForExit(3000)&&!children[1].HasExited,"terminate-only-selected-instance");
                check(Inspect(paths[0]).SafeToModify,"stopped-state-restores-write");
                return new{Passed=passed.Count,Cases=passed,Scope="isolated test processes only; no game termination"};
            }finally{
                foreach(var p in children)using(p){if(!p.HasExited)p.Kill();p.WaitForExit(3000);}
                foreach(string path in paths){if(File.Exists(path))File.Delete(path);if(Directory.Exists(Path.GetDirectoryName(path)))Directory.Delete(Path.GetDirectoryName(path));}
                if(Directory.Exists(root))Directory.Delete(root);
            }
        }
#endif
    }
}
