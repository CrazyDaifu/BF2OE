using System;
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
        internal const int DefaultMaxMs=90000, MaximumMs=600000, AutoOffset=int.MinValue;
        internal struct Entry {
            internal int Xmm,Ymm,Zmm,LifeMs,OffsetMm;
            internal bool Automatic {get{return Xmm==0 && Ymm==0 && Zmm==0 && LifeMs==0 && OffsetMm==AutoOffset;}}
            internal bool Valid {
                get {
                    bool size=Xmm==0 && Ymm==0 && Zmm==0 ||
                        Xmm>=1 && Xmm<=200000 && Ymm>=1 && Ymm<=200000 && Zmm>=1 && Zmm<=200000;
                    return size && LifeMs>=0 && LifeMs<=MaximumMs &&
                        (OffsetMm==AutoOffset || OffsetMm>=-100000 && OffsetMm<=100000);
                }
            }
        }
        internal sealed class Document {
            internal int MaxMs=DefaultMaxMs;
            internal readonly List<string> Custom=new List<string>();
            internal readonly Dictionary<string,Entry> Overrides=new Dictionary<string,Entry>(StringComparer.OrdinalIgnoreCase);
            internal Entry For(string name) {
                Entry item;
                return Overrides.TryGetValue(name,out item)?item:new Entry{OffsetMm=AutoOffset};
            }
        }
        static ArgumentException Bad(){return new ArgumentException("烟效名称列表格式无效。");}
        static JavaScriptSerializer Serializer(){return new JavaScriptSerializer{MaxJsonLength=MaximumLength,RecursionLimit=6};}
        internal static List<string> Read(string value){return Parse(value).Custom;}
        internal static Document Parse(string value) {
            var doc=new Document();
            if(String.IsNullOrEmpty(value))return doc;
            if(value.Length>MaximumLength)throw new ArgumentException("烟效名称列表过长。");
            object raw;
            try{raw=Serializer().DeserializeObject(value);}
            catch(Exception ex){if(!(ex is ArgumentException||ex is InvalidOperationException))throw;throw Bad();}
            var names=raw as object[];
            var entries=new object[0];
            if(names==null){
                var map=raw as Dictionary<string,object>;
                object version,custom,cap,rows;
                if(map==null || map.Count!=4 || !map.TryGetValue("v",out version) || !Object.Equals(version,2) ||
                   !map.TryGetValue("names",out custom) || !map.TryGetValue("maxMs",out cap) || !(cap is int) ||
                   !map.TryGetValue("entries",out rows))throw Bad();
                names=custom as object[];entries=rows as object[];doc.MaxMs=(int)cap;
                if(doc.MaxMs<1||doc.MaxMs>MaximumMs||entries==null||entries.Length>MaximumNames+BuiltinNames.Length)throw Bad();
            }
            if(names==null||names.Length>MaximumNames)throw Bad();
            var seen=new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            foreach(var item in names){
                string name=item as string;
                if(!IsValidName(name)||String.Equals(name,HandSmoke[0],StringComparison.OrdinalIgnoreCase)||
                   String.Equals(name,VehicleSmoke[0],StringComparison.OrdinalIgnoreCase)||!seen.Add(name))throw Bad();
                if(!IsBuiltin(name))doc.Custom.Add(name);
            }
            foreach(var item in entries) {
                var row=item as object[];
                if(row==null||row.Length!=6||row.Skip(1).Any(x=>!(x is int)))throw Bad();
                string name=row[0] as string;
                if(!IsValidName(name)||(!seen.Contains(name)&&!IsBuiltin(name))||doc.Overrides.ContainsKey(name))throw Bad();
                var e=new Entry{Xmm=(int)row[1],Ymm=(int)row[2],Zmm=(int)row[3],LifeMs=(int)row[4],OffsetMm=(int)row[5]};
                if(!e.Valid||e.Automatic)throw Bad();
                doc.Overrides.Add(name,e);
            }
            return doc;
        }
        internal static string Save(Document doc) {
            if(doc.MaxMs==DefaultMaxMs&&doc.Overrides.Count==0)return Write(doc.Custom);
            var entries=doc.Overrides.OrderBy(p=>p.Key,StringComparer.OrdinalIgnoreCase)
                .Select(p=>new object[]{p.Key,p.Value.Xmm,p.Value.Ymm,p.Value.Zmm,p.Value.LifeMs,p.Value.OffsetMm}).ToArray();
            string json;
            try{json=Serializer().Serialize(new{v=2,names=doc.Custom,maxMs=doc.MaxMs,entries=entries});}
            catch(InvalidOperationException){throw new ArgumentException("烟效名称列表过长。");}
            Parse(json);
            return json;
        }
        internal static string Summary(string text,bool english) {
            var doc=Parse(text);
            var rows=new List<string>(doc.Custom);
            if(doc.MaxMs!=DefaultMaxMs)rows.Add((english?"Max (s) ":"最大持续时间（秒）")+doc.MaxMs/1000m);
            foreach(var pair in doc.Overrides){
                Entry e=pair.Value;
                var fields=new List<string>();
                if(e.Xmm!=0)fields.Add(String.Format("{0} × {1} × {2} m",e.Xmm/1000m,e.Ymm/1000m,e.Zmm/1000m));
                if(e.LifeMs!=0)fields.Add(e.LifeMs/1000m+" s");
                if(e.OffsetMm!=AutoOffset)fields.Add("Y "+e.OffsetMm/1000m+" m");
                rows.Add(pair.Key+" ("+String.Join(", ",fields)+")");
            }
            return rows.Count==0?(english?"Empty":"空"):String.Join(english?", ":"、",rows);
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
