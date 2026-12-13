using System;
using System.IO;
using System.Linq;
using System.Text;
using System.Reflection;
using System.Collections.Generic;
namespace BF2Patcher {
    // Synthetic PE-only coverage for the host's final-image route hook. This
    // does not load the Python DLLs or touch a game installation.
    static class PythonRouteFinalImageTests {
        static int passed;
        static void Check(bool value,string name){if(!value)throw new InvalidDataException(name);passed++;}
        static uint U(byte[] b,int at){return BitConverter.ToUInt32(b,at);}
        static Type InternalType(Assembly a,string name){var t=a.GetType("BF2Patcher."+name,false);if(t==null)throw new InvalidDataException("Missing host type: "+name);return t;}
        static object Invoke(MethodInfo method,params object[] args){try{return method.Invoke(null,args);}catch(TargetInvocationException e){if(e.InnerException!=null)throw e.InnerException;throw;}}
        static MethodInfo StaticMethod(Type t,string name){var m=t.GetMethod(name,BindingFlags.Static|BindingFlags.NonPublic);if(m==null)throw new InvalidDataException("Missing host method: "+name);return m;}
        static object InvokeInstance(MethodInfo method,object target,params object[] args){try{return method.Invoke(target,args);}catch(TargetInvocationException e){if(e.InnerException!=null)throw e.InnerException;throw;}}
        static byte[] Executable(object artifacts){return (byte[])artifacts.GetType().GetField("Executable",BindingFlags.Instance|BindingFlags.NonPublic).GetValue(artifacts);}
        static void TestCanonicalInstallPreview(Assembly host,byte[] template,Dictionary<string,byte[]> assets){
            Type service=InternalType(host,"PythonRuntimeUpgradeService"),routing=InternalType(host,"PythonRuntimeRouting"),engineType=InternalType(host,"FeatureEngine"),settingsType=InternalType(host,"Settings");
            object engine=engineType.GetMethod("Embedded",BindingFlags.Public|BindingFlags.Static).Invoke(null,null);
            try{
                object settings=Activator.CreateInstance(settingsType);
                settingsType.GetProperty("LargeAddressAware").SetValue(settings,false,null);
                settingsType.GetProperty("AimMs").SetValue(settings,321,null);
                byte[] current=(byte[])InvokeInstance(engineType.GetMethod("Configure"),engine,template,settings);
                int bodyEnd=ImageEnd(_mapType,current);
                Check(current.Length>bodyEnd&&Encoding.ASCII.GetString(current,bodyEnd,8)=="BF2SET1\0"&&Encoding.ASCII.GetString(current,current.Length-64,8)=="BF2STF1\0","current-output-contains-the-owned-settings-record-after-PE-body");
                bool oldPatchRejected=false;try{Invoke(StaticMethod(routing,"Prepare"),current,assets["dice_py.dll"],assets["sqlite3.dll"],assets["BF2OE.CPython27.Lib.zip"]);}catch(InvalidDataException e){oldPatchRejected=e.Message.Contains("overlay or is not the final file range");}
                Check(oldPatchRejected,"regression-reproduces-old-preview-rejecting-its-own-settings-record");
                MethodInfo buildMethod=engineType.GetMethod("RebuildForPythonRoute",BindingFlags.Instance|BindingFlags.NonPublic);
                MethodInfo inspectMethod=engineType.GetMethod("Inspect",BindingFlags.Instance|BindingFlags.NonPublic,null,new[]{typeof(byte[]),typeof(Func<byte[],byte[]>)},null);
                Func<byte[],byte[]> transform=body=>Executable(Invoke(StaticMethod(routing,"ComposeForBuild"),body,true,assets["dice_py.dll"],assets["sqlite3.dll"],assets["BF2OE.CPython27.Lib.zip"]));
                int builds=0;Func<byte[],byte[]> build=old=>{builds++;return (byte[])InvokeInstance(buildMethod,engine,old,null,transform);};
                MethodInfo prepare=StaticMethod(service,"PrepareCanonicalInstall");
                byte[] enabled=Executable(Invoke(prepare,current,assets,build));
                Check(builds==1&&enabled.Length>ImageEnd(_mapType,enabled),"preview-calls-canonical-build-once-and-keeps-final-settings-record");
                object read=InvokeInstance(inspectMethod,engine,enabled,transform);
                object applied=read.GetType().GetProperty("Config").GetValue(read,null);
                Check((int)settingsType.GetProperty("AimMs").GetValue(applied,null)==321&&
                    (bool)engineType.GetMethod("IsLargeAddressAware").Invoke(null,new object[]{enabled}),"canonical-python-preview-preserves-nondefault-settings-and-required-laa");
                Check(enabled.SequenceEqual(Executable(Invoke(prepare,current,assets,build))),"preview-and-install-shared-canonical-preparation-produce-identical-bytes");
                Func<byte[],byte[]> buildRouted=old=>(byte[])InvokeInstance(buildMethod,engine,old,transform,transform);
                Check(enabled.SequenceEqual(Executable(Invoke(prepare,enabled,assets,buildRouted))),"repeat-enable-rebuilds-from-canonical-body");
                byte[] routeFree=(byte[])InvokeInstance(buildMethod,engine,enabled,transform,null);
                Check(current.SequenceEqual(routeFree),"route removal retains exact current settings");
                byte[] oldLayout=(byte[])current.Clone();byte[] name=Encoding.ASCII.GetBytes("dice_py.dll\0");int at=-1;
                for(int i=0;i<=bodyEnd-name.Length;i++)if(name.Select((b,j)=>oldLayout[i+j]==b).All(match=>match)){at=i;break;}
                if(at<0)throw new InvalidDataException("Missing stock import-name fixture.");oldLayout[at]=(byte)'X';
                bool oldApiRejected=false;try{Invoke(StaticMethod(routing,"ValidateHostApi"),oldLayout,assets["dice_py.dll"],assets["sqlite3.dll"]);}catch(InvalidDataException){oldApiRejected=true;}
                byte[] rebuilt=Executable(Invoke(prepare,oldLayout,assets,build));
                object rebuiltInspection=InvokeInstance(inspectMethod,engine,rebuilt,transform);
                object rebuiltConfig=rebuiltInspection.GetType().GetProperty("Config").GetValue(rebuiltInspection,null);
                Check(oldApiRejected&&Object.Equals(settingsType.GetProperty("AimMs").GetValue(rebuiltConfig,null),
                    settingsType.GetProperty("AimMs").GetValue(Activator.CreateInstance(settingsType),null)),
                    "unknown import layout rebuilds with current defaults");
                byte[] unreadable=current.Concat(Encoding.ASCII.GetBytes("unknown legacy tail")).ToArray();
                byte[] defaulted=Executable(Invoke(prepare,unreadable,assets,build));
                Check((bool)engineType.GetMethod("IsLargeAddressAware").Invoke(null,new object[]{defaulted}),"unreadable-old-settings-use-defaults-without-blocking-python-rebuild");
                bool missingCallbackRejected=false;try{Invoke(prepare,current,assets,null);}catch(InvalidOperationException){missingCallbackRejected=true;}
                Check(missingCallbackRejected,"no-canonical-callback-never-falls-back-to-patching-old-executable");
                bool wrongCallbackRejected=false;try{Invoke(prepare,current,assets,new Func<byte[],byte[]>(old=>current));}catch(InvalidDataException){wrongCallbackRejected=true;}
                Check(wrongCallbackRejected,"route-free-callback-output-is-rejected-before-deployment");
            }finally{var store=engineType.GetProperty("Store").GetValue(engine,null) as IDisposable;if(store!=null)store.Dispose();}
        }
        static int ImageEnd(Type mapType,byte[] image){object map=Invoke(StaticMethod(mapType,"Read"),image);var f=mapType.GetField("ImageEnd",BindingFlags.Instance|BindingFlags.NonPublic);if(f==null)throw new InvalidDataException("Missing PE map ImageEnd field.");return (int)f.GetValue(map);}
        static byte[] ComposePrivateRoute(Assembly host,byte[] image,Dictionary<string,byte[]> assets){
            return Executable(Invoke(StaticMethod(InternalType(host,"PythonRuntimeRouting"),"ComposeForBuild"),image,true,assets["dice_py.dll"],assets["sqlite3.dll"],assets["BF2OE.CPython27.Lib.zip"]));
        }
        static Type _mapType;
        static int Main(string[] args){
            try{
                if(args==null||args.Length!=2)throw new ArgumentException("Pass a reviewed PE image and the compiled Host path for offline testing.");
                Assembly host=Assembly.LoadFrom(args[1]);Type identity=InternalType(host,"AiNativeBuildIdentity");_mapType=InternalType(host,"PeDiskMap");MethodInfo require=StaticMethod(identity,"Require"),seal=StaticMethod(identity,"SealFinalImage");
                Type service=InternalType(host,"PythonRuntimeUpgradeService");bool nullBindingRejected=false;try{Invoke(StaticMethod(service,"ResolveObservedApplyRoute"),null,new byte[0]);}catch(ArgumentNullException){nullBindingRejected=true;}Check(nullBindingRejected,"observed-route-requires-installation-binding");
                var assets=(Dictionary<string,byte[]>)Invoke(StaticMethod(InternalType(host,"PythonRuntimeUpgradeService"),"ReadEmbeddedBundleForApply"));
                byte[] off=(byte[])Invoke(seal,File.ReadAllBytes(args[0]));Invoke(require,off);int oldEnd=ImageEnd(_mapType,off);
                var stale=ComposePrivateRoute(host,off,assets);bool staleRejected=false;try{Invoke(require,stale);}catch(InvalidDataException){staleRejected=true;}
                Check(staleRejected,"route-transform-invalidates-old-image-seal");
                byte[] on=(byte[])Invoke(seal,stale);byte[] onAgain=(byte[])Invoke(seal,ComposePrivateRoute(host,off,assets));int newEnd=ImageEnd(_mapType,on);
                Check(BitConverter.ToUInt16(on,checked((int)U(on,0x3c)+6))==BitConverter.ToUInt16(off,checked((int)U(off,0x3c)+6))&&newEnd>oldEnd,"route-extends-owned-config-without-needing-a-spare-section-header");
                Invoke(require,on);Check(true,"AI-identity-accepts-final-route-layout");
                Check(on.SequenceEqual(onAgain),"repeated-canonical-apply-is-deterministic");
                byte[] offAgain=(byte[])Invoke(seal,File.ReadAllBytes(args[0]));Check(off.SequenceEqual(offAgain),"route-disable-rebuilds-route-free-canonical-image");
                byte[] tampered=(byte[])on.Clone();tampered[newEnd-1]^=1;bool changedRejected=false;try{Invoke(require,tampered);}catch(InvalidDataException){changedRejected=true;}
                Check(changedRejected,"final-image-identity-rejects-post-seal-change");
                TestCanonicalInstallPreview(host,File.ReadAllBytes(args[0]),assets);
                Console.WriteLine("PASS cases="+passed+" scope=synthetic PE final-image route and canonical Python preview; no Python DLL execution; no game files");return 0;
            }catch(Exception e){Console.Error.WriteLine(e);return 1;}
        }
    }
}
