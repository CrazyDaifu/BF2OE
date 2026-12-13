using System;
using System.Collections;
using System.Collections.Generic;
using System.Linq;
using System.Text.RegularExpressions;
using System.Web.Script.Serialization;

namespace BF2Patcher {
    // Host-only names; the resource service is responsible for resolving them.
    internal static class SmokeNamesDocument {
        internal const int MaximumLength=32768, MaximumNames=256, MaximumNameLength=128;
        internal static readonly string[] HandSmoke={
            "e_hgr_SmokeGrenade", "e_smokegrenade2", "aatw_40mm_gl_smoke"};
        internal static readonly string[] VehicleSmoke={
            "e_SmokeGrenade", "e_tanksmoke", "e_exp_mortar_smoke",
            "e_tanksmoke_darkIR", "e_tanksmoke_halfIR", "e_tanksmoke_IR"};
        internal static readonly string[] BuiltinNames=HandSmoke.Concat(VehicleSmoke).ToArray();
        static readonly Regex TemplateName=new Regex(@"\A[A-Za-z0-9_][A-Za-z0-9_.-]{0,127}\z",RegexOptions.CultureInvariant);
        internal static bool IsBuiltin(string name){return BuiltinNames.Any(x=>String.Equals(x,name,StringComparison.OrdinalIgnoreCase));}
        internal static bool IsValidName(string name){return name!=null&&TemplateName.IsMatch(name);}
        internal static bool IsValidModName(string name){
            if(String.IsNullOrWhiteSpace(name)||name.Length>128||name=="."||name==".."||name.Trim()!=name)return false;
            return name.IndexOfAny(System.IO.Path.GetInvalidFileNameChars())<0&&name.IndexOfAny(new[]{'/', '\\'})<0;
        }
        internal static List<string> Read(string value){
            if(String.IsNullOrEmpty(value))return new List<string>();
            if(value.Length>MaximumLength)throw new ArgumentException("烟效名称列表过长。");
            object raw;try{raw=new JavaScriptSerializer{MaxJsonLength=MaximumLength,RecursionLimit=4}.DeserializeObject(value);}catch(Exception ex){if(!(ex is ArgumentException||ex is InvalidOperationException))throw;throw new ArgumentException("烟效名称列表格式无效。",ex);}
            var values=raw as object[];if(values==null||values.Length>MaximumNames)throw new ArgumentException("烟效名称列表格式无效或项目过多。");
            var result=new List<string>();var seen=new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            foreach(var item in values){var name=item as string;if(!IsValidName(name)||String.Equals(name,HandSmoke[0],StringComparison.OrdinalIgnoreCase)||String.Equals(name,VehicleSmoke[0],StringComparison.OrdinalIgnoreCase)||!seen.Add(name))throw new ArgumentException("烟效名称无效、重复或与内置项目重复。");if(!IsBuiltin(name))result.Add(name);}
            return result;
        }
        internal static string Write(IEnumerable<string> names){
            var values=names==null?new string[0]:names.ToArray();
            if(values.Length==0)return "";
            if(values.Length>MaximumNames)throw new ArgumentException("烟效名称列表项目过多。");
            string json;try{json=new JavaScriptSerializer{MaxJsonLength=MaximumLength,RecursionLimit=4}.Serialize(values);}catch(InvalidOperationException ex){throw new ArgumentException("烟效名称列表过长。",ex);}
            var custom=Read(json);return custom.Count==0?"":new JavaScriptSerializer().Serialize(custom.ToArray());
        }
        internal static bool IsValid(string value){try{Read(value);return true;}catch(ArgumentException){return false;}}
    }
}
