using System;using System.IO;using System.Text;using System.Linq;using System.Collections.Generic;using System.Globalization;
namespace BF2Patcher {
    internal sealed class InvalidJsonScalar { }
    // Token parsing precedes dictionary construction. Escaped equivalent names
    // are rejected as duplicates. Numeric shape and magnitude never coerce bools.
    internal sealed class StrictJson {
        readonly string text;readonly int maxDepth,maxMembers,maxString;readonly bool arrays;int at;
        StrictJson(byte[] bytes,int depth,bool allowArrays,int members,int strings) {
            if(bytes==null||bytes.Length==0)throw new InvalidDataException("JSON为空。");
            if(bytes.Length>=3&&bytes[0]==239&&bytes[1]==187&&bytes[2]==191)throw new InvalidDataException("JSON不允许BOM。");
            try{text=new UTF8Encoding(false,true).GetString(bytes);}catch(DecoderFallbackException e){throw new InvalidDataException("JSON不是严格UTF-8。",e);}
            maxDepth=depth;arrays=allowArrays;maxMembers=members;maxString=strings;
        }
        internal static object Parse(byte[] bytes,int maxBytes,int depth,bool arrays,int members,int strings) {
            if(bytes==null||bytes.Length>maxBytes)throw new InvalidDataException("JSON超出读取上限。");
            var p=new StrictJson(bytes,depth,arrays,members,strings);object value=p.Value(0);p.White();if(p.at!=p.text.Length)throw new InvalidDataException("JSON尾部包含其它数据。");return value;
        }
        void White(){while(at<text.Length&&(text[at]==' '||text[at]=='\t'||text[at]=='\r'||text[at]=='\n'))at++;}
        char Take(){if(at>=text.Length)throw new InvalidDataException("JSON已截断。");return text[at++];}
        void Need(char c){White();if(Take()!=c)throw new InvalidDataException("JSON语法错误。");}
        bool Word(string word){if(at+word.Length>text.Length||String.CompareOrdinal(text,at,word,0,word.Length)!=0)return false;at+=word.Length;return true;}
        object Value(int depth) {
            White();if(at>=text.Length)throw new InvalidDataException("JSON值缺失。");char c=text[at];
            if(c=='{')return Object(depth+1);
            if(c=='[')return ArrayValue(depth+1);
            if(c=='"')return StringValue();
            if(Word("true"))return true;if(Word("false"))return false;if(Word("null"))return null;
            if(c=='-'||c>='0'&&c<='9')return Number();
            throw new InvalidDataException("JSON包含非法值。");
        }
        object Object(int depth) {
            if(depth>maxDepth)throw new InvalidDataException("JSON嵌套过深。");
            Need('{');var d=new Dictionary<string,object>(StringComparer.Ordinal);White();if(at<text.Length&&text[at]=='}'){at++;return d;}
            while(true){White();if(at>=text.Length||text[at]!='"')throw new InvalidDataException("JSON成员名缺失。");string key=StringValue();if(d.ContainsKey(key))throw new InvalidDataException("JSON成员名重复："+key);if(d.Count>=maxMembers)throw new InvalidDataException("JSON成员过多。");Need(':');object value=Value(depth);d.Add(key,value);White();char c=Take();if(c=='}')return d;if(c!=',')throw new InvalidDataException("JSON成员分隔错误。");}
        }
        object ArrayValue(int depth) {
            if(!arrays||depth>maxDepth)throw new InvalidDataException("JSON不允许数组或嵌套过深。");Need('[');var a=new List<object>();White();if(at<text.Length&&text[at]==']'){at++;return a.ToArray();}
            while(true){if(a.Count>=maxMembers)throw new InvalidDataException("JSON数组过长。");a.Add(Value(depth));White();char c=Take();if(c==']')return a.ToArray();if(c!=',')throw new InvalidDataException("JSON数组分隔错误。");}
        }
        string StringValue() {
            if(Take()!='"')throw new InvalidDataException("JSON字符串错误。");var b=new StringBuilder();
            while(true){char c=Take();if(c=='"')break;if(c<32)throw new InvalidDataException("JSON字符串含控制字符。");if(c=='\\'){
                c=Take();switch(c){case '"':case '\\':case '/':b.Append(c);break;case 'b':b.Append('\b');break;case 'f':b.Append('\f');break;case 'n':b.Append('\n');break;case 'r':b.Append('\r');break;case 't':b.Append('\t');break;case 'u':
                    if(at>text.Length-4)throw new InvalidDataException("JSON Unicode已截断。");int n=0;for(int i=0;i<4;i++){char h=Take();int v=h>='0'&&h<='9'?h-'0':h>='a'&&h<='f'?h-'a'+10:h>='A'&&h<='F'?h-'A'+10:-1;if(v<0)throw new InvalidDataException("JSON Unicode无效。");n=n*16+v;}b.Append((char)n);break;
                    default:throw new InvalidDataException("JSON转义错误。");}
                }else b.Append(c);if(b.Length>maxString)throw new InvalidDataException("JSON字符串过长。");
            }
            string s=b.ToString();try{new UTF8Encoding(false,true).GetBytes(s);}catch(EncoderFallbackException e){throw new InvalidDataException("JSON Unicode代理项错误。",e);}return s;
        }
        object Number() {
            int start=at;if(text[at]=='-')at++;if(at>=text.Length)throw new InvalidDataException("JSON数字已截断。");
            if(text[at]=='0')at++;else{if(text[at]<'1'||text[at]>'9')throw new InvalidDataException("JSON数字无效。");while(at<text.Length&&text[at]>='0'&&text[at]<='9')at++;}
            bool integral=true;if(at<text.Length&&text[at]=='.'){integral=false;at++;int before=at;while(at<text.Length&&text[at]>='0'&&text[at]<='9')at++;if(at==before)throw new InvalidDataException("JSON小数无效。");}
            if(at<text.Length&&(text[at]=='e'||text[at]=='E')){integral=false;at++;if(at<text.Length&&(text[at]=='+'||text[at]=='-'))at++;int before=at;while(at<text.Length&&text[at]>='0'&&text[at]<='9')at++;if(at==before)throw new InvalidDataException("JSON指数无效。");}
            int value;if(!integral||at-start>11||!Int32.TryParse(text.Substring(start,at-start),NumberStyles.AllowLeadingSign,CultureInfo.InvariantCulture,out value))return new InvalidJsonScalar();return value;
        }
        internal static byte[] Canonical(object value){var b=new StringBuilder();Write(b,value);return Encoding.ASCII.GetBytes(b.ToString());}
        static void Write(StringBuilder b,object value) {
            if(value==null){b.Append("null");return;}if(value is bool){b.Append((bool)value?"true":"false");return;}if(value is int||value is long||value is uint||value is ulong){b.Append(Convert.ToString(value,CultureInfo.InvariantCulture));return;}
            if(value is string){Quote(b,(string)value);return;}var map=value as IDictionary<string,object>;
            if(map!=null){b.Append('{');bool first=true;foreach(string key in map.Keys.OrderBy(x=>x,StringComparer.Ordinal)){if(!first)b.Append(',');first=false;Quote(b,key);b.Append(':');Write(b,map[key]);}b.Append('}');return;}
            var a=value as System.Collections.IEnumerable;if(a!=null){b.Append('[');bool first=true;foreach(object x in a){if(!first)b.Append(',');first=false;Write(b,x);}b.Append(']');return;}
            throw new InvalidDataException("不支持的JSON输出类型。");
        }
        static void Quote(StringBuilder b,string s){b.Append('"');foreach(char c in s){switch(c){case '"':b.Append("\\\"");break;case '\\':b.Append("\\\\");break;case '\b':b.Append("\\b");break;case '\f':b.Append("\\f");break;case '\n':b.Append("\\n");break;case '\r':b.Append("\\r");break;case '\t':b.Append("\\t");break;default:if(c<32||c>126)b.Append("\\u"+((int)c).ToString("x4",CultureInfo.InvariantCulture));else b.Append(c);break;}}b.Append('"');}
    }
}
