using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Text;
using System.Web.Script.Serialization;

namespace BF2Patcher {
    // Do this work only during Apply/Retry. Direct names remain in settings.bin.
    internal static class SmokeAliasResolver {
        internal sealed class Row {
            public string mod {get;set;}
            public string name {get;set;}
            public string effect {get;set;}
        }
        sealed class Result {
            public List<Row> aliases {get;set;}
        }

        internal static List<Row> Resolve(string gameExePath,List<string> customNames) {
            if(customNames==null || customNames.Count==0)return new List<Row>();
            try {
                string root=Path.GetDirectoryName(Path.GetFullPath(gameExePath));
                string parent=Path.Combine(root,"BF2OE");
                Directory.CreateDirectory(parent);
                if((File.GetAttributes(parent)&FileAttributes.ReparsePoint)!=0)
                    throw new IOException("SmokeAliasResolver: redirected folder");
                string work=Path.Combine(parent,"SmokeScan-"+Guid.NewGuid().ToString("N"));
                Directory.CreateDirectory(work);
                try {
                    string runtime=Path.Combine(work,"python");
                    Directory.CreateDirectory(runtime);
                    SmokeResourceService.ExtractResource("SmokeSupport.zip",work,"");
                    SmokeResourceService.ExtractResource("AIService.runtime.zip",runtime,"runtime/python/");
                    var serializer=new JavaScriptSerializer();
                    var request=new {game_root=root,names=customNames};
                    File.WriteAllText(Path.Combine(work,"request.json"),serializer.Serialize(request),new UTF8Encoding(false));
                    const string bootstrap="import os,runpy,sys;sys.path.insert(0,os.getcwd());sys.argv=['smoke_aliases.py','request.json','result.json'];runpy.run_path(sys.argv[0],run_name='__main__')";
                    var start=new ProcessStartInfo(Path.Combine(runtime,"python.exe"),"-X utf8 -I -B -c \""+bootstrap+"\"") {
                        WorkingDirectory=work,UseShellExecute=false,CreateNoWindow=true,
                        RedirectStandardError=true,StandardErrorEncoding=Encoding.UTF8
                    };
                    using(var process=Process.Start(start)) {
                        string errors=process.StandardError.ReadToEnd();
                        process.WaitForExit();
                        if(process.ExitCode!=0)throw new IOException("SmokeAliasResolver: "+errors.Trim());
                    }
                    string json=File.ReadAllText(Path.Combine(work,"result.json"),Encoding.UTF8);
                    var result=serializer.Deserialize<Result>(json);
                    if(result==null || result.aliases==null)throw new IOException("SmokeAliasResolver: invalid result");
                    return result.aliases;
                } finally {
                    Directory.Delete(work,true);
                }
            } catch(Exception ex) {
                if(!(ex is UnauthorizedAccessException || ex is ArgumentException || ex is InvalidOperationException ||
                     ex is InvalidDataException || ex is NotSupportedException || ex is System.ComponentModel.Win32Exception))throw;
                throw new IOException("SmokeAliasResolver",ex);
            }
        }
    }
}
