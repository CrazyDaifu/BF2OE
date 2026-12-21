using System;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Collections.Generic;

class VerifyCurrentSettings {
    const BindingFlags All=BindingFlags.Public|BindingFlags.NonPublic|BindingFlags.Instance|BindingFlags.Static;
    static Assembly app;
    static int checks;
    static Type Type(string name){return app.GetType("BF2Patcher."+name,true);}
    static object Invoke(string type,object instance,string name,params object[] args){
        return Type(type).GetMethods(All).Single(m=>m.Name==name&&m.GetParameters().Length==args.Length&&
            m.GetParameters().Select((p,i)=>args[i]==null?!p.ParameterType.IsValueType:p.ParameterType.IsInstanceOfType(args[i])).All(ok=>ok)).Invoke(instance,args);
    }
    static object Property(object target,string name){return target.GetType().GetProperty(name,All).GetValue(target,null);}
    static void Set(object target,string name,object value){target.GetType().GetProperty(name,All).SetValue(target,value,null);}
    static object New(string name,params object[] args){return Activator.CreateInstance(Type(name),All&~BindingFlags.Static,null,args,null);}
    static void Check(bool ok,string name){if(!ok)throw new Exception(name);++checks;Console.WriteLine("PASS "+name);}
    static bool Equal(object a,object b){return (bool)Invoke("SettingsRegistry",null,"Equal",a,b);}
    static object Inspection(object engine,byte[] bytes){return Invoke("FeatureEngine",engine,"Inspect",bytes);}
    static void DefaultRebuild(object inspected,object defaults,string label){
        Check((bool)Property(inspected,"Supported") && (bool)Property(inspected,"RequiresRebuild") &&
            Equal(Property(inspected,"Config"),defaults),label);
    }
    static byte[] WithProducer(byte[] image,object settings,object producer){
        return (byte[])Invoke("SettingsRecord",null,"Append",image,New("ValidatedSettings",settings),producer);
    }
    static object InspectPath(object engine,string executable){
        return Invoke("FeatureEngine",engine,"InspectFile",executable);
    }
    static object FixtureEngine(string executable){
        var embedded=Invoke("FeatureEngine",null,"Embedded");
        var catalog=Type("FeatureEngine").GetField("Catalog",All).GetValue(embedded);
        Action<string> guard=path=>{
            if(!String.Equals(Path.GetFullPath(path),executable,StringComparison.OrdinalIgnoreCase))
                throw new IOException("The test guard is confined to its own BF2.exe.");
        };
        return New("FeatureEngine",catalog,guard);
    }
    static void VerifyInstallation(string root,byte[] stock,byte[] previous,object defaults,object settings){
        if(Directory.Exists(root)&&Directory.EnumerateFileSystemEntries(root).Any())
            throw new IOException("Fixture directory must be empty.");
        Directory.CreateDirectory(root);
        string executable=Path.GetFullPath(Path.Combine(root,"BF2.exe"));
        var engine=FixtureEngine(executable);
        File.WriteAllBytes(executable,previous);
        DefaultRebuild(InspectPath(engine,executable),defaults,"read-only opening of prior installation");
        Check(File.ReadAllBytes(executable).SequenceEqual(previous),"opening prior installation preserved its bytes");
        File.WriteAllBytes(executable,stock);
        var inspection=InspectPath(engine,executable);
        DefaultRebuild(inspection,defaults,"read-only opening of original installation");
        Check(File.ReadAllBytes(executable).SequenceEqual(stock),"opening original installation preserved its bytes");
        Invoke("FeatureEngine",engine,"ChangeFileSettings",executable,settings,Property(inspection,"SHA256"));
        var expected=Invoke("ValidatedSettings",New("ValidatedSettings",settings),"Copy");
        engine=FixtureEngine(executable);
        inspection=InspectPath(engine,executable);
        Check((bool)Property(inspection,"RuntimeDiagnosticsCapability")&&
            Equal(Property(inspection,"Config"),expected),"first settings commit matches after reopening");
        var revised=Property(inspection,"Config");
        Set(revised,"GenericHolsterDurationMs",720);
        Invoke("FeatureEngine",engine,"ChangeFileSettings",executable,revised,Property(inspection,"SHA256"));
        engine=FixtureEngine(executable);
        inspection=InspectPath(engine,executable);
        Check((bool)Property(inspection,"RuntimeDiagnosticsCapability")&&
            Equal(Property(inspection,"Config"),revised),"second settings commit retains all earlier values");
        var restore=Invoke("FeatureEngine",engine,"PreviewOriginalRestore",executable);
        Invoke("FeatureEngine",engine,"RestoreOriginal",restore);
        Check(File.ReadAllBytes(executable).SequenceEqual(stock),"original recovery restores embedded BF2 byte for byte");
    }
    static void Main(string[] args){
        try{
            var productVersion=args[1];
            var version=new Version(productVersion);
            var assemblyVersion=new Version(version.Major,version.Minor,Math.Max(0,version.Build),0);
            app=Assembly.LoadFrom(args[0]);
            Check(!app.GetManifestResourceNames().Contains("legacy-settings-recipes"),"release contains no legacy recipes");
            Check(app.GetName().Version.Equals(assemblyVersion),"assembly version");
            Check((bool)Invoke("HudWidescreenReadiness",null,"CanSelect",0)&&
                !(bool)Invoke("HudWidescreenReadiness",null,"CanSelect",1)&&
                (bool)Invoke("HudWidescreenReadiness",null,"CanSelect",2),"HUD exposes only modes 0 and 2");
            byte[] stock=(byte[])Invoke("EmbeddedStock",null,"Read");
            var engine=Invoke("FeatureEngine",null,"Embedded");
            var defaults=New("Settings");var settings=New("Settings");
            var defaultWords=(uint[])Invoke("SettingsRegistry",null,"ConfigWords",defaults);
            Check((int)Property(defaults,"DirectionMode")==2&&defaultWords[28/4]==2,
                "omnidirectional sprint is the managed and native default");
            Set(settings,"DirectionMode",1);
            var lensRatio=(int)Property(defaults,"LensMagnificationPermille");
            var lensCoefficient=(int)Property(defaults,"LensFinalMagnificationCoefficientPermille");
            Check((int)Property(defaults,"LensMinimumMagnificationPermille")==1600&&
                (int)Invoke("LensEffectsDialog",null,"LinkedLensTrigger",lensRatio,lensCoefficient)==1600&&
                (int)Invoke("LensEffectsDialog",null,"LinkedLensTrigger",2000,lensCoefficient)==2200,
                "lens trigger defaults and restores to 1.6x while custom lens ratios retain their linked calculation");
            Check((int)Property(defaults,"ChamberCapacityThreshold")==6,"automatic chamber retention excludes six rounds and below by default");
            Check((int)Property(defaults,"ChamberCapacityMaximum")==75,"chamber maximum defaults to an inclusive 75 rounds");
            Set(settings,"ChamberCapacityThreshold",12);
            Set(settings,"ChamberCapacityMaximum",80);
            Set(settings,"LensMinimumMagnificationPermille",1700);
            Set(settings,"AdsPercent",175);
            Set(settings,"FirstDeployTriggerMode",0);
            Set(settings,"GenericHolsterDurationMs",701);
            Set(settings,"GenericHolsterPitchMilliDegrees",-12300);
            Set(settings,"AdsReloadEnabled",false);Set(settings,"InfantrySwimEnabled",false);
            Set(settings,"LensRegionRecognitionEnabled",false);
            Set(settings,"LensThermalEnemyOnly",false);
            Set(settings,"LensEnemyHighlightColor",0x2174e8);
            Set(settings,"HudWidescreenMode",0);
            Set(settings,"RadialGesturesEnabled",false);Set(settings,"RadialGestureEnterPercent",7);
            DefaultRebuild(Inspection(engine,stock),defaults,"original BF2 previews default settings");
            byte[] output=(byte[])Invoke("FeatureEngine",engine,"Configure",stock,settings);
            var verified=Inspection(engine,output);
            var saved=Property(verified,"Config");
            var savedWords=(uint[])Invoke("SettingsRegistry",null,"ConfigWords",saved);
            Check((int)Property(saved,"DirectionMode")==1&&savedWords[28/4]==1,
                "same-round reload preserves a saved diagonal sprint choice");
            Check((int)Property(saved,"LensMinimumMagnificationPermille")==1700,"same-round reload retains a manually chosen lens trigger");
            Check((int)Property(saved,"ChamberCapacityThreshold")==12&&(int)Property(saved,"ChamberCapacityMaximum")==80,
                "same-round reload retains both manually chosen chamber capacity limits");
            Check(savedWords[580/4]==12&&savedWords[772/4]==80,"both chamber limits project to native configuration");
            var canonical=Invoke("ValidatedSettings",New("ValidatedSettings",settings),"Copy");
            Check((bool)Property(verified,"RuntimeDiagnosticsCapability")&&Equal(saved,canonical),
                "current executable and settings record validate together");
            Check((bool)Property(defaults,"RadialGesturesEnabled")&&!(bool)Property(saved,"RadialGesturesEnabled")&&
                (int)Property(saved,"RadialGestureEnterPercent")==7&&!(bool)Property(saved,"AdsReloadEnabled")&&
                (int)Property(saved,"GenericHolsterPitchMilliDegrees")==-12300,"gesture defaults on and roundtrip preserves explicit off and parameters");
            var read=Invoke("SettingsRecord",null,"Read",output);
            var producer=(Dictionary<string,object>)read.GetType().GetField("Producer",All).GetValue(read);
            Check((string)producer["productVersion"]==productVersion,"settings producer version");
            var pe=Invoke("PeDiskMap",null,"Read",output);
            int end=(int)pe.GetType().GetField("ImageEnd",All).GetValue(pe);
            byte[] bare=output.Take(end).ToArray();
            DefaultRebuild(Inspection(engine,bare),defaults,"bare native config is ignored");
            var differentVersion=New("ProducerIdentity","5.0.4",producer["runtimeAbi"],producer["runtimeBuildId"],
                producer["stockSha256"],producer["registrySha256"],producer["nativeProjectionSha256"]);
            DefaultRebuild(Inspection(engine,WithProducer(bare,settings,differentVersion)),defaults,"old producer with a valid envelope is ignored");
            var wrongTemplate=New("ProducerIdentity",productVersion,producer["runtimeAbi"],new string('0',64),
                producer["stockSha256"],producer["registrySha256"],producer["nativeProjectionSha256"]);
            DefaultRebuild(Inspection(engine,WithProducer(bare,settings,wrongTemplate)),defaults,"matching version with wrong native template is ignored");
            var corrupt=(byte[])output.Clone();corrupt[corrupt.Length-1]^=1;
            DefaultRebuild(Inspection(engine,corrupt),defaults,"corrupt envelope uses defaults");
            var altered=(byte[])output.Clone();altered[0x50000]^=1;
            DefaultRebuild(Inspection(engine,altered),defaults,"record cannot authorize an altered body");
            var foreign=(byte[])stock.Clone();foreign[0x30000]^=1;foreign[0x70000]^=1;foreign[0x100000]^=1;
            Check(!(bool)Property(Inspection(engine,foreign),"Supported"),"unrelated PE32 image rejected");
            var values=(Dictionary<string,object>)Invoke("SettingsRegistry",null,"Values",saved);
            Check(values.Count==((Array)Type("SettingsRegistry").GetField("Fields",All).GetValue(null)).Length&&!values.ContainsKey("compatibility.custom-kit"),"complete current fields only");
            Check((bool)Property(defaults,"InfantrySwimEnabled")&&!(bool)values["infantry-swim.enabled"],"swim defaults on and explicit off is saved");
            Check((int)values["lens.enemy-highlight-color"]==0x2174e8&&
                (int)Property(defaults,"LensEnemyHighlightColor")==0xff640e,"enemy highlight color default and saved value");
            Check((bool)Property(defaults,"LensThermalEnemyOnly")&&
                !(bool)values["lens.thermal-enemy-only"],"thermal defaults to enemies only and preserves explicit off");
            if(args.Length>2){
                var previous=File.ReadAllBytes(args[2]);
                DefaultRebuild(Inspection(engine,previous),defaults,"real previous target previews current defaults");
                if(args.Length>3)VerifyInstallation(args[3],stock,previous,defaults,settings);
            }
            Console.WriteLine("CURRENT_SETTINGS_CASES="+checks);
        }catch(Exception e){Console.Error.WriteLine(e);Environment.Exit(1);}
    }
}
