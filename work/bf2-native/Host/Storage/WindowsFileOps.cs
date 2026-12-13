using System;using System.IO;using System.Text;using System.Linq;using System.Threading;using System.ComponentModel;using System.Globalization;using System.Runtime.InteropServices;using System.Security.AccessControl;using Microsoft.Win32.SafeHandles;
namespace BF2Patcher {
    internal sealed class FileIdentity {
        public string Volume,Index;public int Links;
        internal string Key {get{return Volume+":"+Index;}}
        internal bool Same(FileIdentity other){return other!=null&&Volume==other.Volume&&Index==other.Index&&Links==other.Links;}
    }
    internal sealed class FileSnapshot {
        public bool Exists;public FileIdentity Identity;public int Length,Attributes;public string SHA256,CreationFileTime,WriteFileTime,AclSHA256;
        internal string Differences(FileSnapshot other){
            if(other==null)return "snapshot missing";
            var differences=new System.Collections.Generic.List<string>();
            if(Exists!=other.Exists)differences.Add("Exists");
            if(Length!=other.Length)differences.Add("Length "+Length+" -> "+other.Length);
            if(SHA256!=other.SHA256)differences.Add("SHA256 "+SHA256+" -> "+other.SHA256);
            if(Attributes!=other.Attributes)differences.Add("Attributes 0x"+Attributes.ToString("X8")+" -> 0x"+other.Attributes.ToString("X8"));
            if(CreationFileTime!=other.CreationFileTime)differences.Add("CreationFileTime "+CreationFileTime+" -> "+other.CreationFileTime);
            if(WriteFileTime!=other.WriteFileTime)differences.Add("WriteFileTime "+WriteFileTime+" -> "+other.WriteFileTime);
            if(AclSHA256!=other.AclSHA256)differences.Add("ACL "+AclSHA256+" -> "+other.AclSHA256);
            return String.Join("; ",differences);
        }
        internal bool SameFileState(FileSnapshot other,bool identity){
            if(other==null||Exists!=other.Exists)return false;if(!Exists)return true;
            return (!identity||Identity!=null&&Identity.Same(other.Identity))&&Length==other.Length&&Attributes==other.Attributes&&CreationFileTime==other.CreationFileTime&&WriteFileTime==other.WriteFileTime;
        }
        internal bool Same(FileSnapshot other,bool identity){return SameFileState(other,identity)&&(!Exists||SHA256==other.SHA256&&AclSHA256==other.AclSHA256);}
    }
    internal sealed class InstallationBinding {
        public string Root,SelectedName;public FileIdentity RootIdentity;
        internal string VersionDescription {get;private set;}
        bool requirePhysicalPath;
        internal string Target {get{return Path.Combine(Root,SelectedName);}}
        internal static InstallationBinding Read(string selected){
            Bf2150Identity.RequireName(selected);
            return FromResolvedTarget(TargetPath.Resolve(selected));
        }
        internal static InstallationBinding FromResolvedTarget(string physical){
            Bf2150Identity.RequireName(physical);
            string version=Bf2150Identity.VersionDescription(physical),root=Path.GetDirectoryName(physical);
            var binding=new InstallationBinding{Root=root,SelectedName=Path.GetFileName(physical),RootIdentity=WindowsFileOps.DirectoryIdentity(root),VersionDescription=version};
            WindowsFileOps.ValidateRelative(binding,binding.SelectedName,false);
            return binding;
        }
        internal static InstallationBinding ReadOriginalRestore(string selected){
            string path=Path.GetFullPath(selected);
            if(path.Length>Path.GetPathRoot(path).Length)
                path=path.TrimEnd(Path.DirectorySeparatorChar,Path.AltDirectorySeparatorChar);
            string root=TargetPath.Same(Path.GetFileName(path),"BF2.exe")?Path.GetDirectoryName(path):path;
            return new InstallationBinding{
                Root=root,SelectedName="BF2.exe",RootIdentity=WindowsFileOps.DirectoryIdentity(root,true),
                requirePhysicalPath=true
            };
        }
        internal void Verify(){
            if(!RootIdentity.Same(WindowsFileOps.DirectoryIdentity(Root,requirePhysicalPath)))
                throw new IOException("安装目录身份已改变，请重新选择。");
        }
    }
    internal sealed class TargetSnapshot {
        internal readonly InstallationBinding Binding;internal readonly FileSnapshot File;readonly byte[] bytes;
        internal AudioEnhancementPreview Audio;
        internal bool GesturePackCurrent;
        internal bool AiServiceRootObserved;
        internal FileIdentity AiServiceRootIdentity;
        internal readonly System.Collections.Generic.Dictionary<string,FileSnapshot> Companions=new System.Collections.Generic.Dictionary<string,FileSnapshot>(StringComparer.OrdinalIgnoreCase);
        internal readonly System.Collections.Generic.Dictionary<string,string> ObservationErrors=new System.Collections.Generic.Dictionary<string,string>(StringComparer.OrdinalIgnoreCase);
        internal TargetSnapshot(InstallationBinding binding,FileSnapshot file,byte[] content){Binding=binding;File=file;bytes=(byte[])content.Clone();}
        internal byte[] Copy(){return (byte[])bytes.Clone();}
    }
    internal static class WindowsFileOps {
        [StructLayout(LayoutKind.Sequential)]struct HandleInfo {
            public uint Attributes;public System.Runtime.InteropServices.ComTypes.FILETIME Creation,Access,Write;
            public uint Volume,SizeHigh,SizeLow,Links,IndexHigh,IndexLow;
        }
        [StructLayout(LayoutKind.Sequential,CharSet=CharSet.Unicode)]struct StreamInfo {public long Size;[MarshalAs(UnmanagedType.ByValTStr,SizeConst=296)]public string Name;}
        [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)]static extern SafeFileHandle CreateFileW(string path,uint access,uint share,IntPtr security,uint disposition,uint flags,IntPtr template);
        [DllImport("kernel32.dll",SetLastError=true)]static extern bool GetFileInformationByHandle(SafeFileHandle file,out HandleInfo info);
        [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)]static extern IntPtr FindFirstStreamW(string file,int level,out StreamInfo data,uint flags);
        [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)]static extern bool FindNextStreamW(IntPtr find,out StreamInfo data);
        [DllImport("kernel32.dll")]static extern bool FindClose(IntPtr handle);
        [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)]static extern bool SetFileAttributesW(string path,uint attributes);
        [StructLayout(LayoutKind.Sequential)]struct DeleteInfo {[MarshalAs(UnmanagedType.Bool)]public bool Delete;}
        [DllImport("kernel32.dll",SetLastError=true)]static extern bool SetFileInformationByHandle(SafeFileHandle file,int kind,ref DeleteInfo info,uint size);
        internal static void ValidateAttributes(FileAttributes attributes,string path){
            // These are storage-policy hints on an otherwise ordinary file.
            // Keep them in the snapshot and copy them, rather than clearing
            // the original or ignoring attribute drift. Links, offline/recall,
            // sparse, compressed and encrypted files still fail this policy.
            const FileAttributes storageHints=(FileAttributes)0x001a0000; // NO_SCRUB_DATA | PINNED | UNPINNED
            const FileAttributes allowed=FileAttributes.Archive|FileAttributes.Hidden|FileAttributes.System|FileAttributes.Normal|FileAttributes.ReadOnly|FileAttributes.NotContentIndexed|storageHints;
            if((attributes&~allowed)!=0)throw new IOException("文件含本版未管理的特殊属性："+path+" (0x"+((uint)attributes).ToString("X8")+")");
        }
        internal static void SetPreservedAttributes(string path,int attributes){
            ValidateAttributes((FileAttributes)attributes,path);
            if(!SetFileAttributesW(path,unchecked((uint)attributes)))throw new Win32Exception(Marshal.GetLastWin32Error(),"无法完整保留文件属性："+path);
        }
        static HandleInfo Info(SafeFileHandle handle){HandleInfo info;if(!GetFileInformationByHandle(handle,out info))throw new Win32Exception(Marshal.GetLastWin32Error());return info;}
        static FileIdentity Identity(HandleInfo info){return new FileIdentity{Volume=info.Volume.ToString("x8",CultureInfo.InvariantCulture),Index=info.IndexHigh.ToString("x8",CultureInfo.InvariantCulture)+info.IndexLow.ToString("x8",CultureInfo.InvariantCulture),Links=(int)info.Links};}
        static string Time(System.Runtime.InteropServices.ComTypes.FILETIME value){return (((long)value.dwHighDateTime<<32)|(uint)value.dwLowDateTime).ToString(CultureInfo.InvariantCulture);}
        static SafeFileHandle OpenDirectory(string path,bool followLinks){
            uint flags=followLinks?0x02000000u:0x02200000u;
            var handle=CreateFileW(path,0x80,7,IntPtr.Zero,3,flags,IntPtr.Zero);
            if(handle.IsInvalid){
                int error=Marshal.GetLastWin32Error();
                handle.Dispose();
                throw new Win32Exception(error,"无法核对安装或事务目录："+path);
            }
            return handle;
        }
        internal static FileIdentity DirectoryIdentity(string path,bool requirePhysicalPath=false){
            using(var handle=OpenDirectory(path,false)){
                var info=Info(handle);
                if((info.Attributes&(uint)(FileAttributes.Directory|FileAttributes.ReparsePoint))!=(uint)FileAttributes.Directory||
                    requirePhysicalPath&&!TargetPath.Same(path,TargetPath.ResolveHandle(handle)))
                    throw new IOException("安装或事务目录不是明确的物理目录："+path);
                return Identity(info);
            }
        }
        internal static string ResolveDirectoryPath(string path){
            using(var handle=OpenDirectory(path,true)){
                if((Info(handle).Attributes&(uint)FileAttributes.Directory)==0)
                    throw new IOException("游戏进程上级路径不是目录："+path);
                return TargetPath.ResolveHandle(handle);
            }
        }
        static FileAttributes? ReadAttributes(string path){
            try{return File.GetAttributes(path);}
            catch(FileNotFoundException){return null;}
            catch(DirectoryNotFoundException){return null;}
        }
        internal static string Relative(InstallationBinding binding,string path){
            string full=Path.GetFullPath(path),prefix=binding.Root.TrimEnd(Path.DirectorySeparatorChar)+Path.DirectorySeparatorChar;
            if(!full.StartsWith(prefix,StringComparison.OrdinalIgnoreCase))throw new IOException("事务文件超出选定安装。");return full.Substring(prefix.Length).Replace('\\','/');
        }
        internal static string ValidateRelativeSyntax(InstallationBinding binding,string relative){
            if(String.IsNullOrWhiteSpace(relative)||relative.Length>30000||relative.IndexOf('\\')>=0||relative.IndexOf(':')>=0||Path.IsPathRooted(relative))throw new IOException("事务相对路径无效。");
            string[] parts=relative.Split('/');if(parts.Any(s=>s.Length==0||s=="."||s==".."||s.IndexOfAny(Path.GetInvalidFileNameChars())>=0||s.EndsWith(" ",StringComparison.Ordinal)||s.EndsWith(".",StringComparison.Ordinal)))throw new IOException("事务路径分量无效。");
            return Path.Combine(binding.Root,relative.Replace('/',Path.DirectorySeparatorChar));
        }
        internal static string ValidateRelative(InstallationBinding binding,string relative,bool absent){
            bool exists;
            return ValidateRelative(binding,relative,absent,out exists);
        }
        internal static bool ExistsValidated(InstallationBinding binding,string relative){
            bool exists;
            ValidateRelative(binding,relative,true,out exists);
            return exists;
        }
        static string ValidateRelative(InstallationBinding binding,string relative,bool absent,out bool exists){
            ValidateRelativeSyntax(binding,relative);string[] parts=relative.Split('/');binding.Verify();string path=binding.Root;
            FileAttributes? attributes=null;
            foreach(string part in parts){
                path=Path.Combine(path,part);
                attributes=ReadAttributes(path);
                if(attributes.HasValue&&(attributes.Value&FileAttributes.ReparsePoint)!=0)throw new IOException("拟写路径含链接："+path);
            }
            exists=attributes.HasValue;
            if(!absent&&(!attributes.HasValue||(attributes.Value&FileAttributes.Directory)!=0))throw new IOException("拟写文件不存在或不是文件："+path);
            return path;
        }
        // Distinguish a missing private directory from a denied read, file, or
        // directory redirect. Hold each checked parent across the next lookup.
        internal static FileIdentity ObserveDirectory(InstallationBinding binding,string relative){
            ValidateRelativeSyntax(binding,relative);
            var directories=new System.Collections.Generic.List<SafeFileHandle>();
            string path=binding.Root;
            FileIdentity identity=null;
            try{
                foreach(string part in new[]{""}.Concat(relative.Split('/'))){
                    if(part.Length!=0)path=Path.Combine(path,part);
                    var handle=CreateFileW(path,0x80,3,IntPtr.Zero,3,0x02200000,IntPtr.Zero);
                    if(handle.IsInvalid){
                        int error=Marshal.GetLastWin32Error();handle.Dispose();
                        if(part.Length!=0&&(error==2||error==3))return null;
                        throw new Win32Exception(error,"无法核对目录："+path);
                    }
                    directories.Add(handle);
                    var info=Info(handle);
                    const uint directory=(uint)FileAttributes.Directory,reparse=(uint)FileAttributes.ReparsePoint;
                    if((info.Attributes&(directory|reparse))!=directory)throw new IOException("拟核对路径不是物理目录："+path);
                    identity=Identity(info);
                    if(part.Length==0&&!binding.RootIdentity.Same(identity))throw new IOException("安装目录身份已改变，请重新选择。");
                }
                return identity;
            }finally{foreach(var handle in directories)handle.Dispose();}
        }
        internal static void EnsureDirectory(InstallationBinding binding,string relative){string path=ValidateRelative(binding,relative,true);Directory.CreateDirectory(path);ValidateRelative(binding,relative,true);DirectoryIdentity(path);}
        static void Streams(string path){
            StreamInfo info;IntPtr handle=FindFirstStreamW(path,0,out info,0);if(handle==new IntPtr(-1)){int error=Marshal.GetLastWin32Error();if(error==38)return;throw new Win32Exception(error,"无法核验文件数据流。");}
            try{do{if(info.Name!="::$DATA")throw new IOException("文件含本版未管理的附加数据流，未覆盖："+path);}while(FindNextStreamW(handle,out info));int error=Marshal.GetLastWin32Error();if(error!=38)throw new Win32Exception(error);}finally{FindClose(handle);}
        }
        internal static byte[] Acl(string path){
            var bytes=File.GetAccessControl(path,AccessControlSections.Access|AccessControlSections.Owner|AccessControlSections.Group).GetSecurityDescriptorBinaryForm();
            // ReplaceFile marks SE_DACL_AUTO_INHERITED after merging the same
            // DACL. This OS bookkeeping bit does not change owner, group, ACEs,
            // inherited ACE markers, or the protected-DACL policy we compare.
            bytes[3]=(byte)(bytes[3]&~4);return bytes;
        }
        static bool MenuArchive(string path){string name=Path.GetFileName(path),folder=Path.GetDirectoryName(path);return (String.Equals(name,"Menu_server.zip",StringComparison.OrdinalIgnoreCase)||String.Equals(name,"Menu_client.zip",StringComparison.OrdinalIgnoreCase))&&String.Equals(Path.GetFileName(folder),"bf2",StringComparison.OrdinalIgnoreCase)&&String.Equals(Path.GetFileName(Path.GetDirectoryName(folder)),"mods",StringComparison.OrdinalIgnoreCase);}
        static bool DetachableHardLink(string path){return MenuArchive(path)||String.Equals(Path.GetExtension(path),".exe",StringComparison.OrdinalIgnoreCase);}
        internal static FileSnapshot Read(string path,int maxBytes,out byte[] bytes){return Read(path,maxBytes,out bytes,false);}
        internal static FileSnapshot ReadParked(string path,int maxBytes){byte[] bytes;return Read(path,maxBytes,out bytes,true);}
        static FileSnapshot Read(string path,int maxBytes,out byte[] bytes,bool parked,bool readContent=true){
            FileStream ignored;
            return ReadFile(path,maxBytes,out bytes,parked,readContent,FileShare.Read,false,out ignored);
        }
        internal static FileSnapshot ReadRetained(string path,int maxBytes,FileShare share,out byte[] bytes,out FileStream retained){
            return ReadFile(path,maxBytes,out bytes,false,true,share,true,out retained);
        }
        static FileSnapshot ReadFile(string path,int maxBytes,out byte[] bytes,bool parked,bool readContent,
                FileShare share,bool retain,out FileStream retained){
            bytes=null;
            retained=null;
            var observed=ReadAttributes(path);
            if(!observed.HasValue)return new FileSnapshot{Exists=false};
            FileAttributes attributes=observed.Value;
            if((attributes&FileAttributes.Directory)!=0)throw new IOException("目标文件名被目录占用："+path);
            ValidateAttributes(attributes,path);
            byte[] acl=null;
            if(readContent){Streams(path);acl=Acl(path);}
            var stream=new FileStream(path,FileMode.Open,FileAccess.Read,share);
            try{
                var first=Info(stream.SafeFileHandle);
                if(first.Attributes!=(uint)attributes)throw new IOException("读取期间文件属性已改变："+path);
                var id=Identity(first);if(id.Links<1||id.Links>1024||id.Links!=1&&!parked&&!DetachableHardLink(path))throw new IOException("此拟写文件的硬链接不在EXE/菜单整包替换范围："+path);
                if(stream.Length<0||stream.Length>maxBytes)throw new IOException("文件超过受控读取上限："+path);
                int length=(int)stream.Length;
                if(readContent){
                    bytes=new byte[length];int used=0;
                    while(used<bytes.Length){int n=stream.Read(bytes,used,bytes.Length-used);if(n==0)throw new IOException("读取期间文件已截断。");used+=n;}
                    var last=Info(stream.SafeFileHandle);if(!id.Same(Identity(last))||first.SizeHigh!=last.SizeHigh||first.SizeLow!=last.SizeLow||Time(first.Write)!=Time(last.Write)||first.Attributes!=last.Attributes)throw new IOException("读取期间文件身份或内容已改变。");
                }
                var snapshot=new FileSnapshot{Exists=true,Identity=id,Length=length,SHA256=readContent?PatchEngine.Hash(bytes):null,Attributes=(int)attributes,CreationFileTime=Time(first.Creation),WriteFileTime=Time(first.Write),AclSHA256=readContent?PatchEngine.Hash(acl):null};
                if(retain){retained=stream;stream=null;}
                return snapshot;
            }finally{if(stream!=null)stream.Dispose();}
        }
        internal static FileSnapshot Read(string path,int maxBytes){byte[] bytes;return Read(path,maxBytes,out bytes);}
        internal static void RequireMatch(string path,FileSnapshot expected,int maxBytes){
            byte[] ignored;RequireMatch(path,expected,maxBytes,out ignored);
        }
        internal static void RequireMatch(string path,FileSnapshot expected,int maxBytes,out byte[] bytes){
            RequireSnapshot(path,expected,Read(path,maxBytes,out bytes),true);
        }
        // Cheap pre-publish check for untouched AI files. The commit barrier
        // still verifies the file contents, security descriptor and data streams.
        internal static void RequireMetadataMatch(string path,FileSnapshot expected,int maxBytes){
            byte[] ignored;
            RequireSnapshot(path,expected,Read(path,maxBytes,out ignored,false,false),false);
        }
        // The verified input handle still denies writes. Confirm the object
        // moved by the path-based rename is the one whose bytes we checked.
        internal static void RequireParkedOriginal(string path,FileSnapshot expected){
            const uint readAttributes=0x80,shareAll=7,openExisting=3,openReparsePoint=0x00200000;
            using(var handle=CreateFileW(path,readAttributes,shareAll,IntPtr.Zero,openExisting,openReparsePoint,IntPtr.Zero)){
                if(handle.IsInvalid)throw new IOException("无法核验移入暂存的原文件："+path,new Win32Exception(Marshal.GetLastWin32Error()));
                var actual=Info(handle);
                if(!expected.Identity.Same(Identity(actual))||actual.SizeHigh!=0||actual.SizeLow!=(uint)expected.Length||
                    actual.Attributes!=(uint)expected.Attributes||Time(actual.Write)!=expected.WriteFileTime)
                    throw new IOException("移入暂存的原文件与已核验对象不符："+path);
            }
        }
        internal static void RequireSnapshot(string path,FileSnapshot expected,FileSnapshot actual,bool verifyContent){
            if(!(verifyContent?expected.Same(actual,true):expected.SameFileState(actual,true)))
                throw new IOException((verifyContent?"文件身份、属性或内容已漂移：":"文件身份或属性已漂移：")+path+" expected="+PatchEngine.Serializer().Serialize(expected)+" actual="+PatchEngine.Serializer().Serialize(actual));
        }
        internal static bool CreationTimeOnlyDiffers(FileSnapshot expected,FileSnapshot actual){return expected!=null&&actual!=null&&expected.Exists&&actual.Exists&&expected.Identity!=null&&expected.Identity.Same(actual.Identity)&&expected.Length==actual.Length&&expected.Attributes==actual.Attributes&&expected.SHA256==actual.SHA256&&expected.WriteFileTime==actual.WriteFileTime&&expected.AclSHA256==actual.AclSHA256&&expected.CreationFileTime!=actual.CreationFileTime;}
        internal static bool Writable(FileSnapshot snapshot){return !snapshot.Exists||(snapshot.Attributes&(int)FileAttributes.ReadOnly)==0;}
        internal static void DeleteMatched(string path,FileSnapshot expected,int maxBytes,bool parked=false){
            // Delete the verified file object through the same exclusive handle.
            // Never turn a path recheck into deletion of a replacement file.
            using(var handle=CreateFileW(path,0x80010000,0,IntPtr.Zero,3,0,IntPtr.Zero)){
                if(handle.IsInvalid)throw new Win32Exception(Marshal.GetLastWin32Error());
                using(var stream=new FileStream(handle,FileAccess.Read)){
                    var first=Info(handle);if(first.SizeHigh!=0||first.SizeLow>(uint)maxBytes)throw new IOException("清理文件超出受控大小。");
                    byte[] bytes=new byte[(int)first.SizeLow];int used=0;while(used<bytes.Length){int n=stream.Read(bytes,used,bytes.Length-used);if(n==0)throw new IOException("清理文件读取不完整。");used+=n;}
                    Streams(path);var observed=new FileSnapshot{Exists=true,Identity=Identity(first),Length=bytes.Length,SHA256=PatchEngine.Hash(bytes),Attributes=(int)first.Attributes,CreationFileTime=Time(first.Creation),WriteFileTime=Time(first.Write),AclSHA256=PatchEngine.Hash(Acl(path))};
                    if(!expected.Same(observed,true)&&!(parked&&CreationTimeOnlyDiffers(expected,observed)))throw new IOException("清理文件已改变，保留原文件："+path);
                    var info=new DeleteInfo{Delete=true};if(!SetFileInformationByHandle(handle,4,ref info,(uint)Marshal.SizeOf(typeof(DeleteInfo))))throw new Win32Exception(Marshal.GetLastWin32Error());
                }
            }
        }
    }
    internal sealed class InstallationLock:IDisposable {
        readonly string target,root;
        readonly FileIdentity rootIdentity;
        readonly int ownerThread;
        Mutex mutex;bool held;
        internal InstallationLock(InstallationBinding binding){
            target=binding.Target;root=binding.Root;rootIdentity=binding.RootIdentity;ownerThread=Thread.CurrentThread.ManagedThreadId;
            binding.Verify();string name="Global\\BF2NM-"+PatchEngine.Hash(Encoding.UTF8.GetBytes(binding.RootIdentity.Key));
            try{
                mutex=new Mutex(false,name);try{held=mutex.WaitOne(0);}catch(AbandonedMutexException){held=true;}if(!held)throw new IOException("此安装正由另一笔修改操作使用。");
                binding.Verify();
            }catch{Dispose();throw;}
        }
        internal void RequireHeldFor(InstallationBinding binding){
            if(!held||Thread.CurrentThread.ManagedThreadId!=ownerThread||binding==null||
                !TargetPath.Same(target,binding.Target)||!TargetPath.Same(root,binding.Root)||!rootIdentity.Same(binding.RootIdentity))
                throw new InvalidOperationException("写入必须在所选目标的安装锁内进行。");
            binding.Verify();
        }
        public void Dispose(){if(mutex!=null){if(held){mutex.ReleaseMutex();held=false;}mutex.Dispose();mutex=null;}}
    }
}
