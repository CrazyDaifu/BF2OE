using System;
using System.IO;
using System.Collections.Generic;
using System.IO.Compression;
using System.Linq;
using System.Text;

namespace BF2Patcher {
    internal static class SmokeIndependent {
        internal const int Magic=0x32474F46;
        internal static byte[] Encode(string names,int minMs,int axis,int radius,int delay,int lead,List<SmokeAliasResolver.Row> aliases=null) {
            var doc=SmokeNamesDocument.Parse(names);
            var all=SmokeNamesDocument.BuiltinNames.Concat(doc.Custom).ToArray();
            if(all.Length>265 || minMs<1 || minMs>30000 || axis<1 || axis>200000 ||
               radius<1 || radius>10000 || delay<0 || delay>120000 || lead<0 || lead>120000)
                throw new ArgumentException("烟雾设置超出范围。");
            using(var s=new MemoryStream())using(var w=new BinaryWriter(s)){
                w.Write(Magic);w.Write(radius);w.Write(delay);w.Write(lead);
                w.Write(minMs);w.Write(axis);w.Write(all.Length);w.Write(doc.MaxMs);
                foreach(var name in all) {
                    if(!SmokeNamesDocument.IsValidName(name))throw new ArgumentException("烟雾模板名无效。");
                    var opt=doc.For(name);
                    w.Write(opt.Xmm);w.Write(opt.Ymm);w.Write(opt.Zmm);w.Write(opt.LifeMs);w.Write(opt.OffsetMm);
                    var row=new byte[132];
                    Encoding.ASCII.GetBytes(name,0,name.Length,row,0);w.Write(row);
                }
                // Prefix is deterministic, independent of mod enumeration. Aliases are local to one mod.
                if(aliases!=null)foreach(var alias in aliases) {
                    int index=Array.FindIndex(all,n=>String.Equals(n,alias.name,StringComparison.OrdinalIgnoreCase));
                    if(index<0 || !SmokeNamesDocument.IsValidModName(alias.mod) || !SmokeNamesDocument.IsValidName(alias.effect)) continue;
                    w.Write(index);w.Write(Encoding.UTF8.GetBytes(alias.mod));w.Write((byte)0);
                    w.Write(Encoding.ASCII.GetBytes(alias.effect));w.Write((byte)0);
                }
                if(s.Length>262140)throw new IOException(UiLanguage.IsEnglish?"Too many smoke aliases.":"烟雾别名过多。");
                w.Write(Digest(s.GetBuffer(),(int)s.Length));
                return s.ToArray();
            }
        }
        static uint Digest(byte[] data,int n){
            uint h=2166136261u;
            for(int i=0;i<n;i++)h=unchecked((h^data[i])*16777619u);
            return h;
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
            if(root.Length>370 || root.Any(c=>c<32))throw new IOException("当前游戏路径不支持原生烟雾资源。");
            foreach(string part in new[]{"BF2OE","resources"}) {
                root=Path.Combine(root,part);CheckPath(root);
                if(write)Directory.CreateDirectory(root);
                if(!Directory.Exists(root))return false;
            }
            using(var zip=new ZipArchive(stream,ZipArchiveMode.Read,true)) {
                var e=zip.GetEntry("shared/Smoke.zip");
                if(e==null || e.Length<1 || e.Length>131072)throw new InvalidDataException("公共网格包缺失或大小异常。");
                using(var src=e.Open())using(var data=new MemoryStream()){
                    src.CopyTo(data);
                    if(data.Length!=e.Length)throw new InvalidDataException("公共网格包不完整。");
                    if(!Sync(Path.Combine(root,"Smoke.zip"),data.ToArray(),write))return false;
                }
            }
            root=Path.Combine(root,"smoke-v1");CheckPath(root);
            if(write)Directory.CreateDirectory(root);
            if(!Directory.Exists(root))return false;
            string target=Path.Combine(root,"settings.bin");
            if(write)return Sync(target,cfg,true);
            CheckPath(target);
            if(!File.Exists(target)||new FileInfo(target).Length>262144)return false;
            byte[] actual=File.ReadAllBytes(target);
            return actual.Length>=cfg.Length && actual.Take(cfg.Length-4).SequenceEqual(cfg.Take(cfg.Length-4)) &&
                   BitConverter.ToUInt32(actual,actual.Length-4)==Digest(actual,actual.Length-4);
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
            var custom=SmokeNamesDocument.Read(names);
            List<SmokeAliasResolver.Row> aliases=null;
            string warning="";
            byte[] cfg;
            try {
                if(custom.Count!=0)aliases=SmokeAliasResolver.Resolve(path,custom);
                cfg=Encode(names,minMs,axis,radius,delay,lead,aliases);
            } catch(IOException) {
                warning=UiLanguage.IsEnglish?" Alias scan failed. Direct effects remain enabled.":" 别名扫描失败，仍按直接效果名生效。";
                cfg=Encode(names,minMs,axis,radius,delay,lead);
            }
            using(var s=Archive()){
                if(!Ensure(path,cfg,true,s))
                    throw new IOException("公共网格写入失败。");
            }
            return (UiLanguage.IsEnglish?"Smoke grids and settings are ready.":"已准备公共烟雾网格和配置。")+warning;
        }
    }
}
