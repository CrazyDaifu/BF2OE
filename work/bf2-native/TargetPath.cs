using System;
using System.Linq;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using Microsoft.Win32.SafeHandles;
namespace BF2Patcher {
    internal static class TargetPath {
        [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)]
        static extern uint GetFinalPathNameByHandle(SafeFileHandle handle,StringBuilder path,uint size,uint flags);
        public static string Resolve(string path) {
            path=Path.GetFullPath(path);
            using(var stream=new FileStream(path,FileMode.Open,FileAccess.Read,FileShare.ReadWrite|FileShare.Delete))
                return ResolveHandle(stream.SafeFileHandle);
        }
        internal static string ResolveHandle(SafeFileHandle handle) {
            var result=new StringBuilder(32768);
            uint size=GetFinalPathNameByHandle(handle,result,(uint)result.Capacity,0);
            if(size==0||size>=result.Capacity)throw new IOException("无法核验实际文件路径。",new System.ComponentModel.Win32Exception(Marshal.GetLastWin32Error()));
            string final=result.ToString();
            if(final.StartsWith(@"\\?\UNC\",StringComparison.OrdinalIgnoreCase))final=@"\\"+final.Substring(8);
            else if(final.StartsWith(@"\\?\"))final=final.Substring(4);
            return Path.GetFullPath(final);
        }
        public static bool Same(string a,string b){return String.Equals(a,b,StringComparison.OrdinalIgnoreCase);}
    }
    public static class Bf2150Identity {
        static int I(byte[] b,int o){return BitConverter.ToInt32(b,o);}
        public static bool CanReplace(byte[] b){
            if(b==null||b.Length<256||b.Length>128*1024*1024||b[0]!='M'||b[1]!='Z')return false;
            int p=I(b,60);if(p<64||p>b.Length-24||I(b,p)!=0x4550||BitConverter.ToUInt16(b,p+4)!=0x14c)return false;
            int optional=BitConverter.ToUInt16(b,p+20);
            if(optional<96||optional>b.Length-p-24||BitConverter.ToUInt16(b,p+24)!=0x10b)return false;
            // These retained windows identify BF2 independently of the settings
            // overlay. A damaged section table can still be rebuilt safely.
            int matches=0;
            for(int i=0;i<FamilyAnchorInfo.Offsets.Length;i++){
                int offset=FamilyAnchorInfo.Offsets[i];var expected=Anchors[i];
                if(offset>b.Length-expected.Length)continue;
                int j=0;while(j<expected.Length&&b[offset+j]==expected[j])++j;
                if(j==expected.Length)++matches;
            }
            return matches>=2;
        }
        static readonly byte[][] Anchors=FamilyAnchorInfo.Hex.Select(PatchEngine.DecodeHex).ToArray();
        public static bool Recognized(byte[] b){return CanReplace(b);}
        internal static void Require(byte[] b){if(!CanReplace(b))throw new InvalidDataException("请选择有效的32位战地2游戏EXE。");}
        internal static void RequireName(string path){if(!String.Equals(Path.GetFileName(path),"BF2.exe",StringComparison.OrdinalIgnoreCase))throw new InvalidDataException("请选择名称为 BF2.exe 的战地2 1.5游戏文件。");}
        internal static string VersionDescription(string path){
            var version=System.Diagnostics.FileVersionInfo.GetVersionInfo(path);
            bool fileKnown=!String.IsNullOrWhiteSpace(version.FileVersion)||version.FileMajorPart!=0||version.FileMinorPart!=0||version.FileBuildPart!=0||version.FilePrivatePart!=0;
            bool productKnown=!String.IsNullOrWhiteSpace(version.ProductVersion)||version.ProductMajorPart!=0||version.ProductMinorPart!=0||version.ProductBuildPart!=0||version.ProductPrivatePart!=0;
            // Retail BF2 1.5 and modified images may have no VERSIONINFO at all.
            // Absence is unknown, not evidence of an incompatible game version.
            if(!fileKnown&&!productKnown)return "版本信息不可读取；按 BF2 1.5 目标处理。";
            int major=fileKnown?version.FileMajorPart:version.ProductMajorPart,minor=fileKnown?version.FileMinorPart:version.ProductMinorPart;
            string text=fileKnown?version.FileVersion:version.ProductVersion;
            if(major!=1||(minor!=5&&minor!=50))throw new InvalidDataException("所选 BF2.exe 的版本资源为 "+(text??major+"."+minor)+"；仅支持战地2 1.5。");
            return "版本资源："+(text??major+"."+minor)+"。";
        }
    }
    internal static class EmbeddedStock {
        public const string Sha256="2f08d8fced27d8512fc0d0681c33a0eb066947af08d156b191744cc89f4ac257";
        internal static byte[] Inflate(Stream resource) {
            const int expected=6556160;
            using(var gzip=new System.IO.Compression.GZipStream(resource,System.IO.Compression.CompressionMode.Decompress)) {
                byte[] bytes=new byte[expected];int used=0;while(used<expected){int n=gzip.Read(bytes,used,expected-used);if(n==0)throw new InvalidDataException("内置原版 BF2.exe 解压长度不足。");used+=n;}
                if(gzip.ReadByte()!=-1)throw new InvalidDataException("内置原版 BF2.exe 解压超出长度限制。");
                if(!String.Equals(PatchEngine.Hash(bytes),Sha256,StringComparison.OrdinalIgnoreCase))throw new InvalidDataException("内置原版 BF2.exe 校验失败。");return bytes;
            }
        }
        public static byte[] Read() {
            using(var resource=System.Reflection.Assembly.GetExecutingAssembly().GetManifestResourceStream("stock-bf2-150-gzip")) {
                if(resource==null||resource.Length>16*1024*1024)throw new InvalidDataException("缺少内置原版 BF2.exe 或资源过大。");return Inflate(resource);
            }
        }
    }
}

