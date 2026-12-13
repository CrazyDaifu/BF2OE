using System;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Text;

namespace BF2Patcher {
    internal static class SmokeIndependent {
        internal const int Magic=0x31474F46;
        internal static byte[] Encode(string names,int minMs,int axis,int radius,int delay,int lead) {
            var all=SmokeNamesDocument.BuiltinNames.Concat(SmokeNamesDocument.Read(names)).ToArray();
            if(all.Length>265 || minMs<1 || minMs>30000 || axis<1 || axis>200000 ||
               radius<1 || radius>10000 || delay<0 || delay>120000 || lead<0 || lead>120000)
                throw new ArgumentException("烟雾设置超出范围。");
            using(var s=new MemoryStream())using(var w=new BinaryWriter(s)){
                w.Write(Magic);w.Write(radius);w.Write(delay);w.Write(lead);
                w.Write(minMs);w.Write(axis);w.Write(all.Length);
                foreach(var name in all) {
                    if(!SmokeNamesDocument.IsValidName(name))throw new ArgumentException("烟雾模板名无效。");
                    var row=new byte[129];
                    Encoding.ASCII.GetBytes(name,0,name.Length,row,0);w.Write(row);
                }
                return s.ToArray();
            }
        }
        static void CheckPath(string path) {
            try{
                if((File.GetAttributes(path)&FileAttributes.ReparsePoint)!=0)
                    throw new IOException("烟雾资源路径包含重定向。");
            }catch(FileNotFoundException){}catch(DirectoryNotFoundException){}
        }
        static bool Sync(string path,byte[] data,bool write) {
            CheckPath(path);
            bool exists=File.Exists(path);
            if(exists && new FileInfo(path).Length==data.Length && File.ReadAllBytes(path).SequenceEqual(data))return true;
            if(!write)return false;
            string tmp=path+"."+Guid.NewGuid().ToString("N")+".tmp";
            try{
                File.WriteAllBytes(tmp,data);
                if(exists)File.Replace(tmp,path,null);else File.Move(tmp,path);
                return true;
            }finally{if(File.Exists(tmp))File.Delete(tmp);}
        }
        // Immutable assets first, publish settings last. Previous overlay ZIPs are untouched.
        internal static bool Ensure(string exe,byte[] cfg,bool write,Stream stream) {
            if(stream==null)throw new InvalidDataException("缺少公共烟雾网格包。");
            string root=Path.GetDirectoryName(Path.GetFullPath(exe));
            if(root.Length>370 || root.Any(c=>c<32||c>126))throw new IOException("当前游戏路径不支持原生烟雾资源。");
            foreach(string part in new[]{"BF2OE","resources"}) {
                root=Path.Combine(root,part);CheckPath(root);
                if(write)Directory.CreateDirectory(root);
                if(!Directory.Exists(root))return false;
            }
            using(var zip=new ZipArchive(stream,ZipArchiveMode.Read,true)) {
                var e=zip.GetEntry("shared/Smoke.zip");
                if(e==null || e.Length<1 || e.Length>32768)throw new InvalidDataException("公共网格包缺失或大小异常。");
                using(var src=e.Open())using(var data=new MemoryStream()){
                    src.CopyTo(data);
                    if(data.Length!=e.Length)throw new InvalidDataException("公共网格包不完整。");
                    if(!Sync(Path.Combine(root,"Smoke.zip"),data.ToArray(),write))return false;
                }
            }
            root=Path.Combine(root,"smoke-v1");CheckPath(root);
            if(write)Directory.CreateDirectory(root);
            if(!Directory.Exists(root))return false;
            return Sync(Path.Combine(root,"settings.bin"),cfg,write);
        }
        static Stream Archive(){return typeof(SmokeIndependent).Assembly.GetManifestResourceStream("SmokeSupport.zip");}
        internal static bool Pending(string path,string mod,string names,bool enabled,out string status,
                                     int minMs,int axis,int radius=200,int delay=1000,int lead=1000) {
            status="烟雾遮蔽已关闭。";
            if(!enabled)return false;
            try{
                using(var s=Archive()){
                    bool ok=Ensure(path,Encode(names,minMs,axis,radius,delay,lead),false,s);
                    status=ok?"公共网格和配置已就绪，实际遮蔽待游戏验证。":"公共网格或配置待更新。";
                    return !ok;
                }
            }catch(Exception ex){
                if(!(ex is IOException||ex is UnauthorizedAccessException||ex is InvalidDataException||ex is ArgumentException))throw;
                status="烟雾资源状态未知："+ex.Message;return true;
            }
        }
        internal static string Apply(string path,string mod,string names,bool enabled,int minMs,int axis,
                                     int radius=200,int delay=1000,int lead=1000) {
            if(!enabled)return "关闭后不加载公共网格。";
            if(!File.Exists(path))throw new IOException("请选择有效的 BF2.exe。");
            GameProcess.PrepareForModification(path);
            using(var s=Archive()){
                if(!Ensure(path,Encode(names,minMs,axis,radius,delay,lead),true,s))
                    throw new IOException("公共网格写入失败。");
            }
            return "已准备公共烟雾网格和配置。";
        }
    }
}
