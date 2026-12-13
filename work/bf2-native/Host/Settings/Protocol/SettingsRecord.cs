using System;using System.IO;using System.Text;using System.Linq;using System.Collections.Generic;using System.Security.Cryptography;using System.Text.RegularExpressions;
namespace BF2Patcher {
    internal sealed class ProducerIdentity {
        internal readonly string ProductVersion,RuntimeBuildId,StockSha256,RegistrySha256,NativeProjectionSha256;
        internal readonly int RuntimeAbi;
        internal ProducerIdentity(string version,int abi,string runtime,string stock,string registry,string projection){ProductVersion=version;RuntimeAbi=abi;RuntimeBuildId=runtime;StockSha256=stock;RegistrySha256=registry;NativeProjectionSha256=projection;Validate(ToMap());}
        internal Dictionary<string,object> ToMap(){return new Dictionary<string,object>(StringComparer.Ordinal){{"productVersion",ProductVersion},{"runtimeAbi",RuntimeAbi},{"runtimeBuildId",RuntimeBuildId},{"stockSha256",StockSha256},{"registrySha256",RegistrySha256},{"nativeProjectionSha256",NativeProjectionSha256}};}
        internal static void Validate(Dictionary<string,object> map){
            string[] keys={"productVersion","runtimeAbi","runtimeBuildId","stockSha256","registrySha256","nativeProjectionSha256"};
            if(map==null||map.Count!=keys.Length||keys.Any(k=>!map.ContainsKey(k)))throw new InvalidDataException("设置来源结构无效。");
            var version=map["productVersion"] as string;if(version==null||!Regex.IsMatch(version,@"\A[A-Za-z0-9._-]{1,64}\z"))throw new InvalidDataException("设置来源版本无效。");
            if(!(map["runtimeAbi"] is int)||(int)map["runtimeAbi"]<0||(int)map["runtimeAbi"]>65535)throw new InvalidDataException("设置来源ABI无效。");
            foreach(string key in keys.Skip(2)){var s=map[key] as string;if(s==null||!Regex.IsMatch(s,@"\A[0-9a-f]{64}\z"))throw new InvalidDataException("设置来源哈希无效："+key);}
        }
    }
    internal static class SettingsRecord {
        internal const int HeaderSize=128,FooterSize=64,MaxPayload=1048576;
        static readonly byte[] HeaderMagic=Encoding.ASCII.GetBytes("BF2SET1\0"),FooterMagic=Encoding.ASCII.GetBytes("BF2STF1\0");
        static byte[] Part(byte[] b,int offset,int count){var p=new byte[count];Buffer.BlockCopy(b,offset,p,0,count);return p;}
        static byte[] Hash(byte[] b){using(var h=SHA256.Create())return h.ComputeHash(b);}
        static bool Bytes(byte[] a,int offset,byte[] b){return offset>=0&&offset<=a.Length-b.Length&&Enumerable.Range(0,b.Length).All(i=>a[offset+i]==b[i]);}
        static void Put(byte[] b,int offset,uint n){Buffer.BlockCopy(BitConverter.GetBytes(n),0,b,offset,4);}
        static void Put64(byte[] b,int offset,ulong n){Buffer.BlockCopy(BitConverter.GetBytes(n),0,b,offset,8);}
        static void Require(bool value,string reason){if(!value)throw new InvalidDataException(reason);}
        internal static SettingsReadResult Defaults(string source,string reason,bool table){
            var fields=SettingsRegistry.Fields.ToDictionary(f=>f.Key,f=>"DEFAULTED_"+reason,StringComparer.Ordinal);var report=new SettingsReadReport{Source=source,Reason=reason,HasTable=table};report.SetFields(fields,new string[0]);return new SettingsReadResult(new Settings(),report,null);
        }
        internal static SettingsReadResult Read(byte[] file){
            int footer=file.Length-FooterSize;
            bool hasTable=Bytes(file,footer,FooterMagic);
            if(!hasTable)return Defaults("rebuild","NO_CURRENT_RECORD",false);
            try{
                Require(BitConverter.ToUInt16(file,footer+8)==1&&BitConverter.ToUInt16(file,footer+10)==0&&BitConverter.ToUInt32(file,footer+12)==FooterSize,"UNSUPPORTED_ENVELOPE");
                ulong recordOffset=BitConverter.ToUInt64(file,footer+16),recordBytes=BitConverter.ToUInt64(file,footer+24);
                Require(recordBytes>=HeaderSize+1&&recordBytes<=HeaderSize+MaxPayload&&recordOffset<=(ulong)file.Length&&recordBytes<=(ulong)file.Length-recordOffset&&recordOffset+recordBytes==(ulong)footer,"BAD_RECORD_BOUNDS");
                int at=(int)recordOffset,length=(int)recordBytes;var record=Part(file,at,length);
                Require(Bytes(file,footer+32,Hash(record)),"BAD_RECORD_HASH");Require(Bytes(record,0,HeaderMagic),"BAD_HEADER_MAGIC");
                Require(BitConverter.ToUInt16(record,8)==1&&BitConverter.ToUInt16(record,10)==0&&BitConverter.ToUInt32(record,12)==HeaderSize&&BitConverter.ToUInt32(record,24)==0&&BitConverter.ToUInt32(record,28)==0,"UNSUPPORTED_ENVELOPE");
                uint payloadLength=BitConverter.ToUInt32(record,16),semantic=BitConverter.ToUInt32(record,20);
                Require(payloadLength>=1&&payloadLength<=MaxPayload&&payloadLength==(uint)(length-HeaderSize)&&semantic==(uint)SettingsRegistry.SemanticRevision,"CURRENT_RECORD_SCHEMA_REQUIRED");
                Require(Bytes(record,96,Hash(Part(record,0,96))),"BAD_HEADER_HASH");var payload=Part(record,HeaderSize,(int)payloadLength);Require(Bytes(record,32,Hash(payload)),"BAD_PAYLOAD_HASH");
                var pe=PeDiskMap.Read(file);
                Require(recordOffset==(ulong)pe.ImageEnd&&!pe.HasCertificate&&
                    Bytes(record,64,Hash(pe.BindingBytes(file))),"CURRENT_RECORD_IMAGE_MISMATCH");
                var result=ReadPayload(payload);
                result.Report.HasTable=true;result.Report.ImageBindingMatches=true;
                return result;
            }catch(InvalidDataException e){return Defaults("rebuild",e.Message,true);}
        }

        internal static SettingsReadResult ReadPayload(byte[] payload){
            var root=StrictJson.Parse(payload,MaxPayload,2,false,256,Math.Max(CustomKitEditorDocument.MaximumLength,CustomKitUnlockDocument.MaximumLength)) as Dictionary<string,object>;
            Require(root!=null&&root.Count==3&&root.ContainsKey("family")&&root.ContainsKey("producer")&&root.ContainsKey("settings"),"BAD_PAYLOAD_SHAPE");
            Require(Object.Equals(root["family"],"BF2-1.5-x86"),"BAD_FAMILY_LABEL");
            var producer=root["producer"] as Dictionary<string,object>;ProducerIdentity.Validate(producer);
            Require(Object.Equals(producer["productVersion"],ReleaseInfo.ProgramVersion)&&
                Object.Equals(producer["runtimeAbi"],SettingsRegistry.ConfigVersion)&&
                Object.Equals(producer["stockSha256"],EmbeddedStock.Sha256)&&
                Object.Equals(producer["registrySha256"],SettingsRegistry.Digest),"CURRENT_PRODUCER_REQUIRED");
            var values=root["settings"] as Dictionary<string,object>;
            Require(values!=null&&values.Count==SettingsRegistry.Fields.Length,"CURRENT_FIELDS_REQUIRED");
            var settings=new Settings();
            foreach(var field in SettingsRegistry.Fields){
                object value;
                Require(values.TryGetValue(field.Key,out value)&&field.Accept(value),"INVALID_CURRENT_SETTING: "+field.Key);
                field.Set(settings,value);
            }
            // Every current record contains the validated, canonical settings.
            Require(SettingsRegistry.Equal(settings,new ValidatedSettings(settings).Copy()),"NONCANONICAL_CURRENT_SETTINGS");
            var fields=SettingsRegistry.Fields.ToDictionary(f=>f.Key,f=>"RECOVERED_TABLE",StringComparer.Ordinal);
            var report=new SettingsReadReport{Source="current",Reason="CURRENT_RECORD"};
            report.SetFields(fields,new string[0]);
            return new SettingsReadResult(settings,report,producer);
        }
        internal static byte[] Append(byte[] image,ValidatedSettings settings,ProducerIdentity producer){
            var pe=PeDiskMap.Read(image);Require(image.Length==pe.ImageEnd&&!pe.HasCertificate,"CURRENT_IMAGE_HAS_OVERLAY_OR_SIGNATURE");
            var payload=StrictJson.Canonical(new Dictionary<string,object>{{"family","BF2-1.5-x86"},{"producer",producer.ToMap()},{"settings",SettingsRegistry.Values(settings.Copy())}});
            Require(payload.Length>=1&&payload.Length<=MaxPayload,"PAYLOAD_TOO_LARGE");
            int length=HeaderSize+payload.Length;var record=new byte[length];Buffer.BlockCopy(HeaderMagic,0,record,0,8);record[8]=1;Put(record,12,HeaderSize);Put(record,16,(uint)payload.Length);Put(record,20,(uint)SettingsRegistry.SemanticRevision);
            Buffer.BlockCopy(Hash(payload),0,record,32,32);Buffer.BlockCopy(Hash(pe.BindingBytes(image)),0,record,64,32);Buffer.BlockCopy(Hash(Part(record,0,96)),0,record,96,32);Buffer.BlockCopy(payload,0,record,HeaderSize,payload.Length);
            var output=new byte[image.Length+length+FooterSize];Buffer.BlockCopy(image,0,output,0,image.Length);Buffer.BlockCopy(record,0,output,image.Length,length);int footer=image.Length+length;Buffer.BlockCopy(FooterMagic,0,output,footer,8);output[footer+8]=1;Put(output,footer+12,FooterSize);Put64(output,footer+16,(ulong)image.Length);Put64(output,footer+24,(ulong)length);Buffer.BlockCopy(Hash(record),0,output,footer+32,32);
            Put(output,pe.ChecksumOffset,FeatureEngine.Checksum(output,pe.ChecksumOffset));return output;
        }
    }
}
