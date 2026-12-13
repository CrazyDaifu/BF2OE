using System;using System.IO;using System.IO.Compression;using System.Linq;using System.Collections.Generic;
namespace BF2Patcher {
 internal static class AudioEnhancementComponents {
  internal const string Version="1.3.0",DisplayVersion="1.3.0",ResourceName="BF2OE.AudioRedux.1.3.0.zip";
  internal const string BundleSHA256="6b8a32e7ccba694d02fc77383cd0a0ce3872d7c4d967d405b971b48f04ba0956";
  internal const string ReceiptPath="BF2OE/bin/audio/.bf2oe-installed";
  internal const int BundleLength=1225756;
  internal static readonly string[] Names={"BF2Audio.dll","BF2OpenAL.dll","BF2OpenAL_EAXBase.dll"};
  internal static readonly string[] Paths=Names.Select(n=>"BF2OE/bin/audio/"+n).ToArray();
  internal static readonly int[] Lengths={397312,140288,1915392};
  internal static readonly string[] Hashes={"d82917ae4b99ada2fa67889b4cb8a91900676012ef5d2bd119669f8224e567bc","55c83c65e22a17a38591a1ea79ef9c64932c6c8e49f1ca939365cc1675524c15","1bb45d148caa589d9d2f8e49a89740a57cb8a774cfc296ef12e0592682173387"};
  static readonly object sync=new object();static byte[][] payloads;
  internal static void VerifyEmbedded(){lock(sync){if(payloads!=null)return;var bundle=EmbeddedExternalPack.Read(ResourceName,BundleSHA256,BundleLength);payloads=Decode(bundle);}}
  internal static byte[][] Decode(byte[] bundle){
   if(bundle==null||bundle.Length!=BundleLength||PatchEngine.Hash(bundle)!=BundleSHA256)throw new InvalidDataException("音频组件整包身份不匹配。");
   var result=new byte[3][];
   using(var memory=new MemoryStream(bundle,false))using(var zip=new ZipArchive(memory,ZipArchiveMode.Read)){
    const string prefix="BF2AudioRedux/";
    var extra=zip.Entries.Where(e=>!Names.Any(n=>e.FullName==prefix+n)).ToArray();
    if(zip.Entries.Count!=4||extra.Length!=1||!extra[0].FullName.StartsWith(prefix,StringComparison.Ordinal)||!extra[0].FullName.EndsWith(".html",StringComparison.OrdinalIgnoreCase)||extra[0].FullName.Substring(prefix.Length).Contains("/"))throw new InvalidDataException("音频组件包内容不完整。");
    for(int i=0;i<3;i++){
     var entry=zip.GetEntry("BF2AudioRedux/"+Names[i]);
     if(entry==null||entry.Length!=Lengths[i])throw new InvalidDataException("音频组件长度不匹配："+Names[i]);
     using(var stream=entry.Open())using(var bytes=new MemoryStream()){stream.CopyTo(bytes);result[i]=bytes.ToArray();}
     if(result[i].Length!=Lengths[i]||PatchEngine.Hash(result[i])!=Hashes[i]||result[i][0]!=77||result[i][1]!=90)throw new InvalidDataException("音频组件内容不匹配："+Names[i]);
     int pe=BitConverter.ToInt32(result[i],60);if(pe<64||pe>result[i].Length-26||BitConverter.ToUInt32(result[i],pe)!=0x4550||BitConverter.ToUInt16(result[i],pe+4)!=0x14c||BitConverter.ToUInt16(result[i],pe+24)!=0x10b)throw new InvalidDataException("音频组件不是匹配的x86 PE："+Names[i]);
    }
   }
   AudioEnhancementCompatibility.Check(result);return result;
  }
  internal static byte[] Read(int index){VerifyEmbedded();lock(sync)return (byte[])payloads[index].Clone();}
 }
}
