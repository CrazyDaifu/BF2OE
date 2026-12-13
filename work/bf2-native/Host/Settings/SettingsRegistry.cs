using System;using System.IO;using System.Linq;using System.Collections.Generic;using System.Collections.ObjectModel;
namespace BF2Patcher {
    internal sealed class SettingDefinition {
        internal readonly string Key,PropertyName,TypeName,Kind,NativeKind,Feature;
        internal readonly object DefaultValue;
        internal readonly int Minimum,Maximum,Step,Offset;
        internal readonly bool AllowZero;
        readonly Func<Settings,object> get;readonly Action<Settings,object> set;
        internal SettingDefinition(string key,string property,string type,string kind,object value,int min,int max,int step,bool zero,int offset,string native,string feature,Func<Settings,object> read,Action<Settings,object> write) {
            Key=key;PropertyName=property;TypeName=type;Kind=kind;DefaultValue=value;Minimum=min;Maximum=max;Step=step;AllowZero=zero;Offset=offset;NativeKind=native;Feature=feature;get=read;set=write;
        }
        internal object Get(Settings s){return get(s);}
        internal void Set(Settings s,object value){if(!Accept(value))throw new InvalidDataException("设置无效："+Key);set(s,value);}
        internal bool Accept(object value){
            if(TypeName=="bool")return value is bool;
            if(TypeName=="string")return value is string&&((string)value).Length<=Maximum&&(Key=="custom-kit.editor-document"?CustomKitEditorDocument.IsValid((string)value):Key=="custom-kit.unlock-rules"?CustomKitUnlockDocument.IsValid((string)value):Key=="smoke.user-names"?SmokeNamesDocument.IsValid((string)value):Key=="smoke.target-mod"&&SmokeNamesDocument.IsValidModName((string)value));
            if(!(value is int))return false;int n=(int)value;
            return AllowZero&&n==0||n>=Minimum&&n<=Maximum&&Step>0&&n%Step==0;
        }
    }
    internal static partial class SettingsRegistry {
        internal static Dictionary<string,object> Values(Settings s){return Fields.ToDictionary(f=>f.Key,f=>f.Get(s),StringComparer.Ordinal);}
        internal static void ValidateScalars(Settings s){foreach(var f in Fields)if(!f.Accept(f.Get(s)))throw new InvalidDataException("设置超出有效范围："+f.Key);}
        internal static bool Equal(Settings a,Settings b){return Fields.All(f=>Object.Equals(f.Get(a),f.Get(b)));}
        internal static string SettingsDigest(Settings s){return PatchEngine.Hash(StrictJson.Canonical(Values(s)));}
        internal static void SetAiComputeMode(Settings s,string id,bool on){
            if(id=="bot-affinity"){s.BotAffinity=on;if(on)s.AiAsyncEnabled=false;return;}
            if(id=="ai-async"){s.AiAsyncEnabled=on;if(on)s.BotAffinity=false;return;}
            throw new InvalidDataException("Unknown AI compute mode: "+id);
        }
        internal static bool NormalizeAiComputeModes(Settings s){
            if(!s.BotAffinity||!s.AiAsyncEnabled)return false;
            s.BotAffinity=false;
            return true;
        }

    }
    public sealed class ValidatedSettings {
        readonly Settings snapshot;
        public readonly string Digest;
        internal ValidatedSettings(Settings source){
            var s=source.Clone();
            s.SetFullscreenErrorHandling(s.FullscreenErrorHandlingEnabled);
            s.Validate();snapshot=s;Digest=SettingsRegistry.SettingsDigest(s);
        }
        internal Settings Copy(){return snapshot.Clone();}
    }
    public sealed class SettingsReadReport {
        public string Source {get;internal set;}
        public string Reason {get;internal set;}
        public bool ImageBindingMatches {get;internal set;}
        public bool HasTable {get;internal set;}
        public bool CurrentRuntimeDiagnostics {get;internal set;}
        public int RecoveredCount {get;internal set;}
        public int DefaultedCount {get;internal set;}
        public ReadOnlyCollection<string> UnknownKeys {get;internal set;}
        public ReadOnlyCollection<string> FieldDecisions {get;internal set;}
        internal SettingsReadReport(){UnknownKeys=Array.AsReadOnly(new string[0]);FieldDecisions=Array.AsReadOnly(new string[0]);}
        internal void SetFields(Dictionary<string,string> fields,IEnumerable<string> unknown){
            RecoveredCount=fields.Values.Count(s=>s=="RECOVERED_TABLE");DefaultedCount=SettingsRegistry.Fields.Length-RecoveredCount;
            FieldDecisions=Array.AsReadOnly(fields.OrderBy(x=>x.Key,StringComparer.Ordinal).Select(x=>x.Key+":"+x.Value).ToArray());UnknownKeys=Array.AsReadOnly(unknown.OrderBy(x=>x,StringComparer.Ordinal).ToArray());
        }
        public string Summary {get{return RecoveredCount==SettingsRegistry.Fields.Length?"当前设置已读取":"已载入当版默认设置";}}
    }
    internal sealed class SettingsReadResult {
        readonly Settings values;
        internal readonly SettingsReadReport Report;
        internal readonly Dictionary<string,object> Producer;
        internal SettingsReadResult(Settings s,SettingsReadReport report,Dictionary<string,object> producer){values=s.Clone();Report=report;Producer=producer;}
        internal Settings Copy(){return values.Clone();}
    }
}
