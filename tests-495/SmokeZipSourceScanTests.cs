using System;
using System.Collections;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Reflection;

namespace BF2Patcher {
    public static class SmokeZipSourceScanTests {
        const BindingFlags PrivateStatic=BindingFlags.Static|BindingFlags.NonPublic;
        const BindingFlags InstanceField=BindingFlags.Instance|BindingFlags.Public|BindingFlags.NonPublic;
        static readonly Type Service=typeof(SmokeResourceService);
        static readonly Type RowType=Service.GetNestedType("SourceRow",BindingFlags.NonPublic);
        static readonly Type StateType=Service.GetNestedType("ArchiveState",BindingFlags.NonPublic);
        static readonly Type RuntimeType=Service.GetNestedType("RuntimeSource",BindingFlags.NonPublic);
        static readonly Type ProbeType=Service.GetNestedType("SourceProbe",BindingFlags.NonPublic);
        static readonly MethodInfo ZipMatch=Service.GetMethod("ZipSourcesMatch",PrivateStatic);
        static readonly MethodInfo SourceMatch=Service.GetMethod("SourcesMatch",PrivateStatic);
        static readonly byte[] First=new byte[]{1,3,5};
        static readonly byte[] Second=new byte[]{2,4,6};

        sealed class CountingDirectory : IEnumerable<ZipArchiveEntry> {
            readonly IEnumerable<ZipArchiveEntry> entries;
            internal int Scans,Visited;
            internal CountingDirectory(IEnumerable<ZipArchiveEntry> entries){this.entries=entries;}
            public IEnumerator<ZipArchiveEntry> GetEnumerator(){
                Scans++;
                foreach(var entry in entries){Visited++;yield return entry;}
            }
            IEnumerator IEnumerable.GetEnumerator(){return GetEnumerator();}
        }

        static void Set(object instance,string name,object value){
            instance.GetType().GetField(name,InstanceField).SetValue(instance,value);
        }

        static object Row(string path,string entry,byte[] body){
            var row=Activator.CreateInstance(RowType,true);
            Set(row,"Path",path);Set(row,"Entry",entry);Set(row,"Original",body);
            return row;
        }

        static Array ArrayOf(Type type,params object[] values){
            var result=Array.CreateInstance(type,values.Length);
            for(int i=0;i<values.Length;i++)result.SetValue(values[i],i);
            return result;
        }

        static object State(string path,params object[] rows){
            var runtime=Activator.CreateInstance(RuntimeType,true);
            var info=new FileInfo(path);
            Set(runtime,"Path",path);Set(runtime,"Exists",true);Set(runtime,"Size",(ulong)info.Length);
            Set(runtime,"WriteTime",(ulong)info.LastWriteTimeUtc.ToFileTimeUtc());
            var state=Activator.CreateInstance(StateType,true);
            Set(state,"RuntimeSources",ArrayOf(RuntimeType,runtime));
            Set(state,"Probes",ArrayOf(ProbeType));
            Set(state,"Sources",ArrayOf(RowType,rows));
            return state;
        }

        static bool Matches(object state,out string reason){
            var args=new[]{state,null};
            bool result=(bool)SourceMatch.Invoke(null,args);
            reason=(string)args[1];
            return result;
        }

        static void Write(ZipArchive zip,string name,byte[] content){
            using(var entry=zip.CreateEntry(name).Open())entry.Write(content,0,content.Length);
        }

        static void WriteArchive(string path,bool duplicateAtEnd=false,byte[] firstContent=null){
            using(var stream=new FileStream(path,FileMode.CreateNew,FileAccess.Write))
            using(var zip=new ZipArchive(stream,ZipArchiveMode.Create)){
                Write(zip,"templates/One.con",firstContent??First);
                Write(zip,"templates/Two.con",Second);
                for(int i=0;i<24;i++)Write(zip,"unused/"+i,First);
                Write(zip,"unused/Duplicate",First);
                Write(zip,"unused/duplicate",Second);
                if(duplicateAtEnd)Write(zip,"TEMPLATES/ONE.CON",First);
            }
        }

        static void CheckZip(string path,bool expected,string description,params object[] rows){
            using(var zip=ZipFile.OpenRead(path)){
                var directory=new CountingDirectory(zip.Entries);
                bool matches=(bool)ZipMatch.Invoke(null,new object[]{directory,ArrayOf(RowType,rows)});
                if(matches!=expected||directory.Scans!=1||directory.Visited!=zip.Entries.Count)
                    throw new Exception(description+" did not match or did not traverse the entire ZIP directory exactly once.");
            }
        }

        static void CheckState(object state,bool expected,string expectedReason){
            string reason;
            if(Matches(state,out reason)!=expected||
               (expectedReason==null?reason!=null:reason==null||!reason.StartsWith(expectedReason,StringComparison.Ordinal)))
                throw new Exception("Unexpected source validation status: "+reason);
        }

        public static string Run(string fixtureRoot){
            Directory.CreateDirectory(fixtureRoot);
            string zip=Path.Combine(fixtureRoot,"sources.zip");
            WriteArchive(zip);
            // Reverse the source order and vary casing. Unrequested duplicates
            // stay irrelevant, while each directory record is still visited.
            var first=Row(zip,"templates/ONE.con",First);
            var second=Row(zip,"TEMPLATES/two.con",Second);
            CheckZip(zip,true,"case-insensitive multiple source matches",second,first);
            CheckZip(zip,false,"missing required ZIP entry",second,Row(zip,"missing",First));
            CheckZip(zip,false,"wrong required ZIP length",second,Row(zip,"templates/One.con",new byte[]{1,3}));
            string duplicate=Path.Combine(fixtureRoot,"duplicates.zip");
            WriteArchive(duplicate,true);
            CheckZip(duplicate,false,"case-only duplicate at end of directory",second,first);
            string modified=Path.Combine(fixtureRoot,"modified.zip");
            WriteArchive(modified,false,new byte[]{1,7,5});
            CheckZip(modified,false,"equal-length ZIP content edit",second,first);

            var state=State(zip,second,first);
            CheckState(state,true,null);
            File.SetLastWriteTimeUtc(zip,File.GetLastWriteTimeUtc(zip).AddSeconds(-20));
            CheckState(state,false,"烟雾来源的大小或时间已变化：");

            string plain=Path.Combine(fixtureRoot,"plain.con");
            File.WriteAllBytes(plain,First);
            var plainState=State(plain,Row(plain,null,First));
            CheckState(plainState,true,null);
            File.WriteAllBytes(plain,Second);
            CheckState(plainState,false,"烟雾来源内容已变化：");
            return "9 focused checks passed. Each ZIP scan visited all directory records exactly once.";
        }
    }
}
