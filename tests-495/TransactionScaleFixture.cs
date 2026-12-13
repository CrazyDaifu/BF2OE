using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Reflection;

namespace BF2Patcher {
    public static class TransactionScaleFixture {
        static object RunOne(string root,int resources){
            Directory.CreateDirectory(root);
            string exe=Path.Combine(root,"BF2.exe");
            byte[] stock=EmbeddedStock.Read(),content=Enumerable.Repeat((byte)0xd3,256).ToArray();
            File.WriteAllBytes(exe,stock);
            var binding=InstallationBinding.Read(exe);
            var requests=new List<ParticipantRequest>();
            for(int i=0;i<resources;i++)
                requests.Add(new ParticipantRequest("resource",AiServiceResources.Root+"/fixture-"+i.ToString("D4")+".bin",
                    new FileSnapshot{Exists=false},content,null,null,false));
            requests.Add(new ParticipantRequest("exe",binding.SelectedName,WindowsFileOps.Read(exe,128*1024*1024),stock,null,null,false){Retention="transient"});
            using(var held=new InstallationLock(binding)){
                // The same workload also runs against the baseline host without the lock-aware overload.
                var constructor=typeof(TransactionCoordinator).GetConstructor(BindingFlags.Instance|BindingFlags.NonPublic,null,
                    new[]{typeof(InstallationLock),typeof(Action<string>),typeof(Action<string>)},null);
                Action<string> guard=path=>{};
                var coordinator=constructor==null?new TransactionCoordinator(null,guard):
                    (TransactionCoordinator)constructor.Invoke(new object[]{held,null,guard});
                var timer=Stopwatch.StartNew();
                coordinator.RecoverPending(binding);
                CommitResult result=coordinator.Execute(binding,requests,"current",null,null,
                    stage=>{if(PatchEngine.Hash(File.ReadAllBytes(stage))!=EmbeddedStock.Sha256)throw new IOException("Unexpected staged stock fixture.");});
                timer.Stop();
                if(!result.Success||result.Descriptor.Participants.Length!=requests.Count)
                    throw new IOException("Scale transaction was not committed: "+result.Message);
                if(requests.Where(r=>r.Role=="resource").Any(r=>!File.ReadAllBytes(Path.Combine(root,r.RelativePath)).SequenceEqual(content)))
                    throw new IOException("A resource differs from the requested transaction.");
                return new{participants=requests.Count,elapsedMs=timer.Elapsed.TotalMilliseconds};
            }
        }
        public static string Run(string root,int resources,int trials){
            var results=new List<object>();
            for(int i=0;i<trials;i++)results.Add(RunOne(Path.Combine(root,i.ToString()),resources));
            return PatchEngine.Serializer().Serialize(results);
        }
    }
}
