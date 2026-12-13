// Real Windows publication and rollback on isolated files. No game execution.
using System;
using System.Collections;
using System.IO;
using System.Linq;
using System.Reflection;

internal static class VerifyFilePublishTimes {
    const BindingFlags Flags=BindingFlags.Instance|BindingFlags.Static|BindingFlags.Public|BindingFlags.NonPublic;
    const string Resource="BF2OE/resources/BF2OE.HudWidescreen.Shaders.zip";
    static readonly byte[] Stock={1,2,3}, Original={7,8,9}, Published={4,5,6}, Foreign={99,98,97};
    static Assembly host;
    static int checks;

    static Type TypeOf(string name){return host.GetType("BF2Patcher."+name,true);}
    static object Get(object value,string name){return value.GetType().GetField(name,Flags).GetValue(value);}
    static object New(string type,params object[] args){return Activator.CreateInstance(TypeOf(type),Flags,null,args,null);}
    static object Call(Type type,object target,string name,params object[] args){
        var method=type.GetMethods(Flags).Single(m=>m.Name==name&&m.GetParameters().Length==args.Length);
        try{return method.Invoke(target,args);}catch(TargetInvocationException error){throw error.InnerException;}
    }
    static void Check(bool value,string name){
        if(!value)throw new InvalidOperationException(name);
        checks++;Console.WriteLine("PASS "+name);
    }
    static string At(string root,string relative){return Path.Combine(root,relative.Replace('/',Path.DirectorySeparatorChar));}
    static object Read(string path){return Call(TypeOf("WindowsFileOps"),null,"Read",path,1024*1024);}
    static bool Same(object before,string path){return (bool)Call(before.GetType(),before,"Same",Read(path),true);}

    static void Setup(string root,bool existing){
        Directory.CreateDirectory(Path.GetDirectoryName(At(root,Resource)));
        File.WriteAllBytes(At(root,"BF2.exe"),Stock);
        if(!existing)return;
        string path=At(root,Resource);
        File.WriteAllBytes(path,Original);
        File.SetCreationTimeUtc(path,new DateTime(2010,1,1,0,0,0,DateTimeKind.Utc));
        File.SetLastWriteTimeUtc(path,new DateTime(2011,2,3,0,0,0,DateTimeKind.Utc));
    }
    static object Execute(string root,Action<string> hit){
        var binding=Call(TypeOf("InstallationBinding"),null,"Read",At(root,"BF2.exe"));
        var list=(IList)Activator.CreateInstance(typeof(System.Collections.Generic.List<>).MakeGenericType(TypeOf("ParticipantRequest")));
        list.Add(New("ParticipantRequest","resource",Resource,Read(At(root,Resource)),Published));
        list.Add(New("ParticipantRequest","exe","BF2.exe",Read(At(root,"BF2.exe")),Published));
        var coordinator=New("TransactionCoordinator",hit,(Action<string>)(path=>{}));
        return Call(coordinator.GetType(),coordinator,"Execute",binding,list,"current",new string('a',64),new string('b',64),null,null);
    }
    static bool Success(object result){return (bool)result.GetType().GetProperty("Success",Flags).GetValue(result,null);}
    static void NoRetainedFiles(string root){
        Check(!Directory.Exists(At(root,"BF2-Patcher-Backups")),"no legacy backup directory");
        Check(!Directory.Exists(At(root,"BF2OE/.apply")),"no pending write material");
    }
    static void Publish(string root,bool existing){
        Setup(root,existing);
        string path=At(root,Resource);
        DateTime creation=File.GetCreationTimeUtc(path);
        var result=Execute(root,null);
        Check(Success(result),"publication succeeded: "+Get(result,"Message"));
        var participant=((IEnumerable)Get(Get(result,"Descriptor"),"Participants")).Cast<object>().First();
        Check(Same(Get(participant,"After"),path),"published snapshot matches the visible file");
        Check(File.ReadAllBytes(path).SequenceEqual(Published),"published bytes match output");
        if(existing)Check(File.GetCreationTimeUtc(path)==creation,"replacement preserves existing creation time");
        NoRetainedFiles(root);
    }
    static void Rollback(string root,bool existing){
        Setup(root,existing);
        string path=At(root,Resource),exe=At(root,"BF2.exe");
        var original=Read(path);var executable=Read(exe);bool sawPublication=false;
        var result=Execute(root,point=>{
            if(point!="after-replace:p0000")return;
            sawPublication=File.ReadAllBytes(path).SequenceEqual(Published);
            throw new IOException("injected write failure");
        });
        Check(sawPublication&&!Success(result)&&(string)Get(result,"Status")=="FailedRolledBack","published resource was rolled back");
        Check(Same(original,path),"rollback restores original object, timestamps and contents");
        Check(Same(executable,exe),"rollback preserves untouched EXE");
        NoRetainedFiles(root);
    }
    static void ForeignChange(string root,bool replaceObject){
        Setup(root,true);
        string path=At(root,Resource),exe=At(root,"BF2.exe");
        object foreignSnapshot=null;
        var result=Execute(root,point=>{
            if(point!="after-replace:p0000")return;
            if(replaceObject){
                string foreign=At(root,"foreign.bin");
                File.WriteAllBytes(foreign,Published);
                File.Replace(foreign,path,null);
            }else File.WriteAllBytes(path,Foreign);
            foreignSnapshot=Read(path);
            throw new IOException("injected external change");
        });
        Check(foreignSnapshot!=null&&!Success(result),"external edit fails the write");
        Check(Same(foreignSnapshot,path),"rollback preserves third-party content and object identity");
        Check(File.ReadAllBytes(exe).SequenceEqual(Stock),"external edit leaves EXE unpublished");
    }
    static int Main(string[] args){
        string root=Path.Combine(args.Length>1?Path.GetFullPath(args[1]):Path.GetTempPath(),"bf2oe-publish-"+Guid.NewGuid().ToString("N"));
        bool passed=false;
        try{
            host=Assembly.LoadFile(Path.GetFullPath(args[0]));
            Publish(At(root,"new"),false);Publish(At(root,"replace"),true);
            Rollback(At(root,"rollback-new"),false);Rollback(At(root,"rollback-replacement"),true);
            ForeignChange(At(root,"foreign-content"),false);ForeignChange(At(root,"foreign-identity"),true);
            Console.WriteLine("PASS "+checks+" real Windows publish/rollback checks; no game execution");
            passed=true;return 0;
        }catch(Exception error){
            Console.Error.WriteLine(error);Console.Error.WriteLine("PUBLISH_FIXTURE_RETAINED="+root);return 1;
        }finally{if(passed)Directory.Delete(root,true);}
    }
}
