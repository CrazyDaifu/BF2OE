// BCAT2 storage adapter. It changes representation and load timing only.
// Inspect/Configure/Decode and compatibility semantics remain in FeatureEngine.
using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Reflection;
using System.Security.Cryptography;
using System.Text;
namespace BF2Patcher {
    public sealed class CatalogNodeRecord {
        public object Root {get;set;}
        public bool HadPrevious {get;set;}
        public int ConfigVersion {get;set;}
        public int ConfigOffset {get;set;}
        public string TemplateSHA256 {get;set;}
        public string BaselineSHA256 {get;set;}
    }
    public sealed class CatalogBlockRecord {
        public string Id {get;set;}
        public long Offset {get;set;}
        public int Size {get;set;}
        public int RawSize {get;set;}
        public string Kind {get;set;}
    }
    public sealed class FlatCatalogIndex {
        public int Format {get;set;}
        public List<CatalogNodeRecord> Nodes {get;set;}
        public List<CatalogBlockRecord> Blocks {get;set;}
        public long DataLength {get;set;}
    }
    public sealed class CatalogStore : IDisposable {
        const int MaxIndex=8*1024*1024, MaxBlock=16*1024*1024;
        const int MaxValue=32*1024*1024, MaxPackage=128*1024*1024;
        const int CacheLimit=8*1024*1024;
        readonly Stream source;
        readonly long dataStart;
        readonly FlatCatalogIndex index;
        readonly Dictionary<string,CatalogBlockRecord> blocks=new Dictionary<string,CatalogBlockRecord>(StringComparer.Ordinal);
        readonly object gate=new object();
        sealed class CacheEntry {public string Key;public byte[] Bytes;}
        readonly LinkedList<CacheEntry> lru=new LinkedList<CacheEntry>();
        readonly Dictionary<string,LinkedListNode<CacheEntry>> cache=new Dictionary<string,LinkedListNode<CacheEntry>>();
        readonly Dictionary<int,WeakReference> catalogs=new Dictionary<int,WeakReference>();
        // Weak interning prevents common multi-MiB baseline strings from being
        // duplicated in every materialized historical catalog. It owns no strings.
        readonly Dictionary<string,WeakReference> binaryStrings=new Dictionary<string,WeakReference>();
        int cacheSize;
        bool disposed;
        public int NodeCount {get{return index.Nodes.Count;}}
        public int LoadedNodes {get;private set;}
        public int ReadBlockCount {get;private set;}
        public int CacheBytes {get{return cacheSize;}}
        public long PackageBytes {get{return source.Length;}}
        static bool IsHash(string s){return s!=null&&s.Length==64&&s.All(c=>(c>='0'&&c<='9')||(c>='a'&&c<='f'));}
        static byte[] ReadExact(Stream s,int count) {
            if(count<0||count>MaxBlock)throw new InvalidDataException("Catalog read exceeds bound.");
            byte[] b=new byte[count];int pos=0;
            while(pos<count){int n=s.Read(b,pos,count-pos);if(n==0)throw new EndOfStreamException("Truncated catalog.");pos+=n;}
            return b;
        }
        static byte[] Inflate(byte[] compressed,int expected,int maximum) {
            if(expected<0||expected>maximum)throw new InvalidDataException("Catalog expansion exceeds bound.");
            using(var input=new MemoryStream(compressed,false))
            using(var gzip=new GZipStream(input,CompressionMode.Decompress)) {
                var bytes=ReadExact(gzip,expected);
                if(gzip.ReadByte()!=-1)throw new InvalidDataException("Catalog expansion length mismatch.");
                return bytes;
            }
        }
        static string Hash(byte[] b) {
            using(var sha=SHA256.Create())return BitConverter.ToString(sha.ComputeHash(b)).Replace("-","").ToLowerInvariant();
        }
        static object Json(byte[] bytes) {
            var serializer=PatchEngine.Serializer();serializer.MaxJsonLength=MaxBlock;
            return serializer.DeserializeObject(new UTF8Encoding(false,true).GetString(bytes));
        }
        public CatalogStore(Stream stream) {
            if(stream==null||!stream.CanSeek||!stream.CanRead)throw new InvalidDataException("A seekable catalog resource is required.");
            source=stream;source.Position=0;
            if(source.Length<16||source.Length>MaxPackage)throw new InvalidDataException("Catalog package length out of range.");
            byte[] header=ReadExact(source,16);
            if(Encoding.ASCII.GetString(header,0,8)!="BCAT0002")throw new InvalidDataException("Unsupported catalog format.");
            uint packed=BitConverter.ToUInt32(header,8),raw=BitConverter.ToUInt32(header,12);
            if(packed==0||packed>MaxIndex||raw>MaxIndex||16L+packed>source.Length)throw new InvalidDataException("Invalid catalog header bounds.");
            var serializer=PatchEngine.Serializer();serializer.MaxJsonLength=MaxIndex;
            var body=new UTF8Encoding(false,true).GetString(Inflate(ReadExact(source,(int)packed),(int)raw,MaxIndex));
            index=serializer.Deserialize<FlatCatalogIndex>(body);dataStart=16L+packed;
            if(index==null||index.Format!=2||index.Nodes==null||index.Nodes.Count!=1||index.Blocks==null||index.Blocks.Count>100000||index.DataLength!=source.Length-dataStart)
                throw new InvalidDataException("Invalid flat catalog index.");
            long cursor=0;
            foreach(var block in index.Blocks) {
                if(block==null||!IsHash(block.Id)||blocks.ContainsKey(block.Id)||block.Offset!=cursor||block.Size<=0||block.Size>MaxBlock||block.RawSize<0||block.RawSize>MaxBlock||(block.Kind!="binary"&&block.Kind!="json"))
                    throw new InvalidDataException("Invalid or overlapping catalog block.");
                cursor=checked(cursor+block.Size);
                if(cursor>index.DataLength)throw new InvalidDataException("Catalog block exceeds data.");
                blocks.Add(block.Id,block);
            }
            if(cursor!=index.DataLength)throw new InvalidDataException("Unaccounted catalog data.");
            for(int i=0;i<index.Nodes.Count;i++){var n=index.Nodes[i];if(n==null||n.Root==null||(i+1<index.Nodes.Count&&!n.HadPrevious))throw new InvalidDataException("Invalid catalog node or predecessor link.");}
        }
        byte[] Block(string id) {
            lock(gate) {
                if(disposed)throw new ObjectDisposedException("CatalogStore");
                LinkedListNode<CacheEntry> hit;
                if(cache.TryGetValue(id,out hit)){lru.Remove(hit);lru.AddLast(hit);return hit.Value.Bytes;}
                CatalogBlockRecord b;
                if(!blocks.TryGetValue(id,out b))throw new InvalidDataException("Missing catalog block reference.");
                source.Position=dataStart+b.Offset;
                byte[] raw=Inflate(ReadExact(source,b.Size),b.RawSize,MaxBlock);
                if(Hash(raw)!=id)throw new InvalidDataException("Catalog block SHA256 mismatch.");
                ReadBlockCount++;
                if(raw.Length<=CacheLimit) {
                    while(lru.Count>0&&cacheSize+raw.Length>CacheLimit){var old=lru.First;cache.Remove(old.Value.Key);cacheSize-=old.Value.Bytes.Length;lru.RemoveFirst();}
                    var node=lru.AddLast(new CacheEntry{Key=id,Bytes=raw});cache.Add(id,node);cacheSize+=raw.Length;
                }
                return raw;
            }
        }
        object Expand(object value,HashSet<string> active,int depth) {
            if(depth>96)throw new InvalidDataException("Catalog reference depth exceeded.");
            var map=value as Dictionary<string,object>;
            if(map!=null) {
                if(map.ContainsKey("$json")) {
                    string key=map["$json"] as string;
                    if(map.Count!=1||key==null||!active.Add(key))throw new InvalidDataException("Invalid/cyclic catalog reference.");
                    try{return Expand(Json(Block(key)),active,depth+1);}finally{active.Remove(key);}
                }
                if(map.ContainsKey("$b64")) {
                    object lengthValue;var refs=map["$b64"] as object[];
                    if(map.Count!=2||!map.TryGetValue("length",out lengthValue)||!(lengthValue is int)||refs==null||refs.Length>4096)
                        throw new InvalidDataException("Invalid binary reference.");
                    int length=(int)lengthValue;
                    if(length<0||length>MaxValue)throw new InvalidDataException("Binary value length exceeds bound.");
                    var ids=Array.ConvertAll(refs,x=>{var id=x as string;if(id==null||!IsHash(id)||!blocks.ContainsKey(id))throw new InvalidDataException("Invalid binary block id.");return id;});
                    string signature=length.ToString(System.Globalization.CultureInfo.InvariantCulture)+":"+String.Join(",",ids);
                    WeakReference memo;string shared=null;
                    if(binaryStrings.TryGetValue(signature,out memo))shared=memo.Target as string;
                    if(shared!=null)return shared;
                    byte[] bytes=new byte[length];int at=0;
                    foreach(var item in refs) {
                        string key=item as string;if(key==null)throw new InvalidDataException("Invalid binary block id.");
                        byte[] part=Block(key);
                        if(part.Length>length-at)throw new InvalidDataException("Binary reference overflow.");
                        Buffer.BlockCopy(part,0,bytes,at,part.Length);at+=part.Length;
                    }
                    if(at!=length)throw new InvalidDataException("Binary reference length mismatch.");
                    string result=Convert.ToBase64String(bytes);
                    if(binaryStrings.Count>=4096)binaryStrings.Clear();
                    binaryStrings[signature]=new WeakReference(result);return result;
                }
                foreach(string key in map.Keys.ToArray())map[key]=Expand(map[key],active,depth+1);
                return map;
            }
            var list=value as object[];
            if(list!=null)for(int i=0;i<list.Length;i++)list[i]=Expand(list[i],active,depth+1);
            return value;
        }
        // Header-only traversal preserves the old first-match order without loading
        // every predecessor merely to compare ConfigOffset / ConfigVersion.
        public int FindRuntimeHeader(byte[] bytes,int first) {
            for(int i=first;i<NodeCount;i++) {
                var n=index.Nodes[i];int o=n.ConfigOffset;
                if(o>=0&&o<=bytes.Length-8&&BitConverter.ToUInt32(bytes,o)==0x32434642&&BitConverter.ToUInt32(bytes,o+4)==n.ConfigVersion)return i;
            }
            return -1;
        }
        public FeatureCatalog LoadNode(int number) {
            lock(gate) {
                if(disposed)throw new ObjectDisposedException("CatalogStore");
                if(number<0||number>=NodeCount)throw new InvalidDataException("Catalog node out of range.");
                WeakReference weak;FeatureCatalog found=null;
                if(catalogs.TryGetValue(number,out weak))found=weak.Target as FeatureCatalog;
                if(found!=null)return found;
                // Root is a reference object. Deserialize a fresh copy before Expand,
                // so mutable deserializer objects never corrupt the shared index.
                var serializer=PatchEngine.Serializer();serializer.MaxJsonLength=MaxBlock;
                object rootCopy=serializer.DeserializeObject(serializer.Serialize(index.Nodes[number].Root));
                var map=Expand(rootCopy,new HashSet<string>(StringComparer.Ordinal),0) as Dictionary<string,object>;
                if(map==null||map.ContainsKey("Previous"))throw new InvalidDataException("Invalid flat catalog node.");
                found=serializer.ConvertToType<FeatureCatalog>(map);
                var hint=index.Nodes[number];
                if(found.ConfigVersion!=hint.ConfigVersion||found.ConfigOffset!=hint.ConfigOffset||found.TemplateSHA256!=hint.TemplateSHA256||found.BaselineSHA256!=hint.BaselineSHA256)
                    throw new InvalidDataException("Catalog node/index identity mismatch.");
                int next=number+1;
                if(next<NodeCount)throw new InvalidDataException("Current-only product catalog cannot execute predecessor nodes.");
                catalogs[number]=new WeakReference(found);LoadedNodes++;
                return found;
            }
        }
        public void VerifyAll() {for(int i=0;i<NodeCount;i++)LoadNode(i);foreach(var id in blocks.Keys)Block(id);}
        public void Dispose(){lock(gate){if(!disposed){disposed=true;cache.Clear();lru.Clear();catalogs.Clear();binaryStrings.Clear();cacheSize=0;source.Dispose();}}}
    }
}
