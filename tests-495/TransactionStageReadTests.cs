using System;
using System.IO;
using System.Linq;
using System.Text;

namespace BF2Patcher {
 public static class TransactionStageReadTests {
    static void ExpectReview(bool condition,string name){
        if(!condition)throw new InvalidOperationException(name);
    }
    static void ReplaceFixtureBytes(string path,byte[] bytes){
        var written=File.GetLastWriteTimeUtc(path);
        File.WriteAllBytes(path,bytes);
        File.SetLastWriteTimeUtc(path,written);
    }
    static bool CheckPublishWindow(string root,string scenario){
        Directory.CreateDirectory(root);
        var binding=new InstallationBinding{Root=root,SelectedName="fixture.bin",RootIdentity=WindowsFileOps.DirectoryIdentity(root)};
        string asset=Path.Combine(root,ResourcePlanner.LensMvpDll);
        string workspace=Path.Combine(root,TransactionCoordinator.WorkspacePath);
        string movedTarget=Path.Combine(root,"outside-transaction.bin");
        Directory.CreateDirectory(Path.GetDirectoryName(asset));
        File.WriteAllBytes(asset,new byte[]{1});
        File.WriteAllBytes(binding.Target,new byte[]{2});
        var requests=new[]{
            new ParticipantRequest("resource",ResourcePlanner.LensMvpDll,WindowsFileOps.Read(asset,256),
                scenario=="delete-peer"?null:new byte[]{3}),
            new ParticipantRequest("exe",binding.SelectedName,WindowsFileOps.Read(binding.Target,256),new byte[]{4})
        };
        bool fired=false,blocked=false;
        var coordinator=new TransactionCoordinator(point=>{
            if(scenario=="stage"&&point=="after-stage:p0001"){
                fired=true;
                ReplaceFixtureBytes(Path.Combine(workspace,"p0000.new"),new byte[]{9});
            }
            if(scenario=="locked-original"&&point=="ready-to-replace:p0001"){
                fired=true;
                try{ReplaceFixtureBytes(binding.Target,new byte[]{9});}
                catch(IOException){blocked=true;}
            }
            if(point!="before-replace:p0001")return;
            if(scenario=="target"){
                ReplaceFixtureBytes(binding.Target,new byte[]{9});
                fired=true;
            }
            if(scenario=="target-replaced"){
                File.Move(binding.Target,movedTarget);
                File.WriteAllBytes(binding.Target,new byte[]{9});
                fired=true;
            }
            if(scenario=="delete-peer"){
                File.WriteAllBytes(asset,new byte[]{9});
                fired=true;
            }
        },path=>{});
        var result=coordinator.Execute(binding,requests,"current",null,null,null);
        bool targetChanged=scenario=="target"||scenario=="target-replaced";
        byte expectedTarget=targetChanged?(byte)9:(byte)2;
        byte expectedAsset=scenario=="delete-peer"?(byte)9:(byte)1;
        byte target=File.ReadAllBytes(binding.Target).Single(), resource=File.ReadAllBytes(asset).Single();
        Console.WriteLine("Publish fixture "+scenario+": "+result.Status+" target="+target+" resource="+resource+
            " workspace="+Directory.Exists(workspace));
        // Rollback and recovery-required paths must return without holding either file.
        using(File.Open(binding.Target,FileMode.Open,FileAccess.ReadWrite,FileShare.None)){}
        using(File.Open(asset,FileMode.Open,FileAccess.ReadWrite,FileShare.None)){}
        if(scenario=="locked-original")return fired&&blocked&&result.Success&&target==4&&resource==3;
        string expectedStatus=scenario=="stage"?"AbortedUnchanged":targetChanged?"FailedRolledBack":"RecoveryRequired";
        return fired&&result.Status==expectedStatus&&target==expectedTarget&&resource==expectedAsset&&
            Directory.Exists(workspace)==(scenario=="delete-peer")&&
            (scenario!="target-replaced"||File.ReadAllBytes(movedTarget).Single()==2);
    }
    static void CheckExactRestore(string root){
        Directory.CreateDirectory(root);
        var binding=new InstallationBinding{Root=root,SelectedName="BF2.exe",RootIdentity=WindowsFileOps.DirectoryIdentity(root)};
        string manifest=Path.Combine(root,PythonRuntimeContract.ApplicationManifestFile);
        var apply=new ApplyService(null,null,path=>{});
        Func<StockRestorePreview> preview=()=>new StockRestorePreview(binding,WindowsFileOps.Read(binding.Target,128*1024*1024),false);
        File.WriteAllText(binding.Target,"fixture image before restore");
        File.WriteAllBytes(manifest,Encoding.UTF8.GetBytes(PythonRuntimeRouting.BuildApplicationManifest()));
        var first=apply.RestoreOriginal(preview());
        ExpectReview(first.AfterSHA256==EmbeddedStock.Sha256&&!File.Exists(manifest),"exact restore and owned route removal");

        byte[] userManifest=Encoding.UTF8.GetBytes("<assembly xmlns=\"urn:schemas-microsoft-com:asm.v1\" manifestVersion=\"1.0\"><description>user</description></assembly>");
        File.WriteAllBytes(manifest,userManifest);
        var before=preview();
        var restored=apply.RestoreOriginal(before);
        ExpectReview(restored.AfterSHA256==EmbeddedStock.Sha256&&before.File.Same(preview().File,true)&&
            File.ReadAllBytes(manifest).SequenceEqual(userManifest)&&!Directory.Exists(Path.Combine(root,TransactionCoordinator.WorkspacePath)),
            "repeated original restore changed the installed file or external manifest");
        Console.WriteLine("PASS exact embedded restore, private manifest removal, external manifest preservation and repeat");
    }
    public static void Run(string root){
        var windows=new[]{"stage","target","target-replaced","delete-peer","locked-original"};
        var checkedWindows=windows.Select(name=>CheckPublishWindow(Path.Combine(root,name),name)).ToArray();
        ExpectReview(checkedWindows.All(valid=>valid),"publication did not preserve original or external files");
        var binding=new InstallationBinding{Root=root,SelectedName="fixture.bin",RootIdentity=WindowsFileOps.DirectoryIdentity(root)};
        string asset=Path.Combine(root,ResourcePlanner.LensMvpDll);
        Directory.CreateDirectory(Path.GetDirectoryName(asset));
        File.WriteAllText(asset,"old");
        File.WriteAllText(binding.Target,"base");
        Func<ParticipantRequest[]> plan=()=>new[]{
            new ParticipantRequest("resource",ResourcePlanner.LensMvpDll,WindowsFileOps.Read(asset,256),new byte[]{1}),
            new ParticipantRequest("exe",binding.SelectedName,WindowsFileOps.Read(binding.Target,256),new byte[]{2})};
        Action<string> guard=path=>{};
        var tx=new TransactionCoordinator(null,guard);
        int verified=0;
        var rejected=tx.ExecuteWithStagedExe(binding,plan(),"current","","",(path,bytes,hash)=>{
            ExpectReview(Path.GetFileName(path)=="p0001.new"&&bytes.Single()==2&&
                hash==PatchEngine.Hash(File.ReadAllBytes(path)),"staged bytes");
            verified++;
            throw new InvalidDataException("fixture rejection");
        });
        ExpectReview(verified==1&&rejected.Status=="AbortedUnchanged"&&File.ReadAllText(asset)=="old"&&
            File.ReadAllText(binding.Target)=="base","stage rejection");
        var stale=plan();
        File.WriteAllText(binding.Target,"changed");
        ExpectReview(!tx.Execute(binding,stale,"current","","",null).Success&&File.ReadAllText(asset)=="old"&&
            File.ReadAllText(binding.Target)=="changed","preview drift");
        var failed=tx.ExecuteWithStagedExe(binding,plan(),"current","","",null,null,null,
            ()=>{throw new IOException("changed dependency");});
        ExpectReview(failed.Status=="FailedRolledBack"&&File.ReadAllText(asset)=="old"&&
            File.ReadAllText(binding.Target)=="changed","rollback both files");
        var interrupted=new TransactionCoordinator(point=>{
            if(point=="after-rename:p0000")throw new TransactionTestCrash(point);
        },guard);
        try{interrupted.Execute(binding,plan(),"current","","",null);throw new Exception("no crash");}
        catch(TransactionTestCrash){}
        using(var held=new InstallationLock(binding)){
            var recovery=new TransactionCoordinator(held,null,guard);
            ExpectReview(recovery.RecoverPending(binding)&&File.ReadAllText(asset)=="old","recovery");
            ExpectReview(!recovery.RecoverPending(binding),"repeated recovery");
        }
        for(int i=0;i<2;i++){
            var result=tx.Execute(binding,plan(),"current","","",null);
            ExpectReview(result.Success&&File.ReadAllBytes(asset).Single()==1&&File.ReadAllBytes(binding.Target).Single()==2,result.Message);
        }
        // An earlier companion can drift while later participants are being published.
        bool blocked=false;
        var drift=new TransactionCoordinator(point=>{
            if(point=="after-rename:p0001"){
                try{File.WriteAllBytes(asset,new byte[]{9});}
                catch(IOException){blocked=true;}
            }
        },guard);
        var protectedWrite=drift.Execute(binding,plan(),"current","","",null);
        ExpectReview(blocked&&protectedWrite.Success&&File.ReadAllBytes(asset).Single()==1,"late companion change");
        var interruptedCleanup=new TransactionCoordinator(point=>{
            if(point=="after-commit")throw new TransactionTestCrash(point);
        },guard);
        try{interruptedCleanup.Execute(binding,plan(),"current","","",null);throw new Exception("no cleanup interruption");}
        catch(TransactionTestCrash){}
        using(var held=new InstallationLock(binding)){
            var recovery=new TransactionCoordinator(held,null,guard);
            ExpectReview(!recovery.RecoverPending(binding)&&File.ReadAllBytes(asset).Single()==1&&
                !Directory.Exists(Path.Combine(root,"BF2OE/.apply")),"committed cleanup");
        }
        string sub=Directory.CreateDirectory(Path.Combine(root,"removed")).FullName;
        var other=new InstallationBinding{Root=sub,SelectedName="fixture.bin",RootIdentity=WindowsFileOps.DirectoryIdentity(sub)};
        string removed=Path.Combine(sub,ResourcePlanner.LensMvpDll);
        Directory.CreateDirectory(Path.GetDirectoryName(removed));
        File.WriteAllText(removed,"old");
        var remove=new[]{
            new ParticipantRequest("resource",ResourcePlanner.LensMvpDll,WindowsFileOps.Read(removed,256),null),
            new ParticipantRequest("exe",other.SelectedName,WindowsFileOps.Read(other.Target,256),new byte[]{2})};
        var recreated=tx.ExecuteWithStagedExe(other,remove,"current","","",null,null,null,
            ()=>File.WriteAllText(removed,"foreign"));
        ExpectReview(recreated.Status=="RecoveryRequired"&&File.ReadAllText(removed)=="foreign","recreated file");
        var many=Enumerable.Range(0,128).Select(i=>new ParticipantRequest("resource",
            AiServiceResources.Root+"/sample"+i+".bin",new FileSnapshot(),new byte[]{(byte)i})).ToList();
        many.Add(plan()[1]);
        var batch=tx.Execute(binding,many,"current","","",null);
        ExpectReview(batch.Success&&many.Take(128).All(r=>File.Exists(Path.Combine(root,r.RelativePath))),batch.Message);
        // If the change precedes verification, leave the foreign bytes and recovery plan intact.
        var external=new TransactionCoordinator(point=>{
            if(point=="after-rename:p0000")File.WriteAllBytes(asset,new byte[]{9});
        },guard);
        var altered=external.Execute(binding,plan(),"current","","",null);
        ExpectReview(altered.Status=="RecoveryRequired"&&File.ReadAllBytes(asset).Single()==9&&
            File.Exists(Path.Combine(root,"BF2OE/.apply/pending.json")),"external change: "+altered.Status);
        Console.WriteLine("PASS stage verification, rollback, interruption, repeated apply and drift");
        if(typeof(TransactionStageReadTests).Assembly.GetManifestResourceInfo("stock-bf2-150-gzip")!=null)
            CheckExactRestore(Path.Combine(root,"stock"));
    }
 }
}
