using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using Microsoft.Win32;
namespace BF2Patcher {
    public sealed class GameLocation {
        public string Path { get; set; }
        public string Source { get; set; }
        public override string ToString() { return Path; }
    }
    public static class GameLocator {
        static void Add(List<GameLocation> list,string value,string source) {
            if(String.IsNullOrWhiteSpace(value))return;
            try {
                string path=Environment.ExpandEnvironmentVariables(value.Trim().Trim('"'));
                if(!path.EndsWith(".exe",StringComparison.OrdinalIgnoreCase))path=System.IO.Path.Combine(path,"BF2.exe");
                path=System.IO.Path.GetFullPath(path);
                if(File.Exists(path)&&System.IO.Path.GetFileName(path).Equals("BF2.exe",StringComparison.OrdinalIgnoreCase)&&
                    !list.Any(x=>x.Path.Equals(path,StringComparison.OrdinalIgnoreCase)))list.Add(new GameLocation{Path=path,Source=source});
            }catch(ArgumentException){}catch(NotSupportedException){}catch(IOException){}
        }
        public static List<GameLocation> ScanDirectories(params string[] roots) {
            var result=new List<GameLocation>();
            foreach(string root in roots) {
                try {
                    string directory=System.IO.Path.GetFullPath(root);
                    if(directory.Length>System.IO.Path.GetPathRoot(directory).Length)
                        directory=directory.TrimEnd(System.IO.Path.DirectorySeparatorChar,System.IO.Path.AltDirectorySeparatorChar);
                    string parent=System.IO.Path.GetDirectoryName(directory);
                    if(parent!=null)Add(result,parent,"修改器上一层目录");
                    Add(result,directory,"修改器所在目录");
                    foreach(string sub in Directory.GetDirectories(directory).OrderBy(x=>x,StringComparer.OrdinalIgnoreCase).ThenBy(x=>x,StringComparer.Ordinal)) {
                        if((File.GetAttributes(sub)&FileAttributes.ReparsePoint)!=0)continue;
                        Add(result,sub,"修改器下一层目录");
                    }
                }catch(IOException){}catch(UnauthorizedAccessException){}catch(ArgumentException){}catch(NotSupportedException){}catch(System.Security.SecurityException){}
            }
            return result;
        }
        public static List<GameLocation> Discover() {
            var result=ScanDirectories(System.IO.Path.GetDirectoryName(typeof(GameLocator).Assembly.Location));
            foreach(var hive in new[]{RegistryHive.LocalMachine,RegistryHive.CurrentUser})
            foreach(var view in new[]{RegistryView.Registry32,RegistryView.Registry64}) {
                try {
                    using(var root=RegistryKey.OpenBaseKey(hive,view)) {
                        foreach(string key in new[]{@"SOFTWARE\Electronic Arts\EA Games\Battlefield 2",@"SOFTWARE\EA Games\Battlefield 2",@"SOFTWARE\Microsoft\Windows\CurrentVersion\App Paths\BF2.exe"})
                        using(var entry=root.OpenSubKey(key,false)) if(entry!=null)
                            foreach(string value in new[]{"InstallDir","InstallPath","InstallLocation","Path",""})
                                Add(result,entry.GetValue(value) as string,"注册表 "+view);
                    }
                }catch(System.Security.SecurityException){}catch(UnauthorizedAccessException){}catch(IOException){}catch(ArgumentException){}
            }
            return result;
        }
    }
}
