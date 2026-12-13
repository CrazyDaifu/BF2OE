using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;

namespace BF2Patcher {
    internal sealed class HostOperationTiming {
        [ThreadStatic] static HostOperationTiming worker;
        static readonly object logGate=new object();
        static readonly IDisposable noMeasurement=new Scope(null);
        readonly Stopwatch watch=Stopwatch.StartNew();
        readonly Dictionary<string,long> timings=new Dictionary<string,long>();
        readonly Dictionary<string,long> counts=new Dictionary<string,long>();
        readonly string id=Guid.NewGuid().ToString("N"), operation;
        readonly Action<string,int,int> progress;
        long lastProgress=-100;
#if VERIFICATION
        internal static string VerificationLogDirectory;
#endif
        internal long ElapsedMilliseconds {get{return watch.ElapsedMilliseconds;}}

        internal HostOperationTiming(string operation,Action<string,int,int> progress=null){
            this.operation=operation;this.progress=progress;
        }
        sealed class Scope : IDisposable {
            readonly Action finish;
            internal Scope(Action finish){this.finish=finish;}
            public void Dispose(){if(finish!=null)finish();}
        }
        internal IDisposable EnterWorker(){
            var previous=worker;worker=this;
            return new Scope(()=>worker=previous);
        }
        internal void Record(string name,long milliseconds){
            lock(timings){
                long previous;timings.TryGetValue(name,out previous);
                timings[name]=previous+milliseconds;
            }
        }
        internal static IDisposable Measure(string phase){
            var owner=worker;
            if(owner==null)return noMeasurement;
            long started=owner.ElapsedMilliseconds;
            return new Scope(()=>owner.Record(phase,owner.ElapsedMilliseconds-started));
        }
        internal static void Count(string name,long count){
            var owner=worker;
            if(owner==null)return;
            long previous;owner.counts.TryGetValue(name,out previous);
            owner.counts[name]=previous+count;
        }
        internal static void Stage(string phase,int participantIndex=0,int participantCount=0){
            var owner=worker;
            if(owner==null||owner.progress==null)return;
            long now=owner.ElapsedMilliseconds;
            if(now-owner.lastProgress<100)return;
            owner.lastProgress=now;
            owner.progress(phase,participantIndex,participantCount);
        }
        internal void Write(string outcome){
            try{
                string directory=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"BF2OE","Logs");
#if VERIFICATION
                if(VerificationLogDirectory!=null)directory=VerificationLogDirectory;
#endif
                string json;
                lock(timings)json=PatchEngine.Serializer().Serialize(new {id,operation,outcome,utc=DateTime.UtcNow.ToString("o"),
                    totalMs=ElapsedMilliseconds,inclusivePhaseMs=timings,counts});
                lock(logGate){
                    Directory.CreateDirectory(directory);
                    File.AppendAllText(Path.Combine(directory,"modifier-performance.jsonl"),json+Environment.NewLine);
                }
            }catch(IOException){}catch(UnauthorizedAccessException){}
        }
    }
}
