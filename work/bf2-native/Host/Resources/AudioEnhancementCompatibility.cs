using System;using System.IO;using System.Linq;using System.Collections.Generic;using System.Text;
namespace BF2Patcher {
 internal sealed class AudioEnhancementPreview {
  internal int Present;internal bool Compatible,Official,Owned;internal string Error;
  internal readonly Dictionary<string,FileSnapshot> Files=new Dictionary<string,FileSnapshot>(StringComparer.OrdinalIgnoreCase);
  internal string Status {get{
   if(Error!=null)return "私有音频组件："+Error+"；普通应用不会替换现有文件，请使用明确的升级 / 修复入口。";
   if(Present==0)return "私有音频组件未安装；首次开启将通过事务安装 AudioRedux 1.3.0 完整三件。";
   return "私有音频组件："+(Official?"官方 AudioRedux 1.3.0":"自定义 / 未确认兼容")+"；基本架构与接口检查通过，未观测运行设备状态。"+(Owned?"关闭时会移除修改器安装的完整三件。":"关闭时保留已有三件。");
  }}
 }
 // Read-only compatibility checks, not a version allowlist or an ABI certification engine.
 // Unknown hashes/PE versions, overlay bytes and extra exports are accepted.
 internal static class AudioEnhancementCompatibility {
  internal static readonly string[] RequiredOpenAL={"alSourcei","alSourcef","alSource3f","alSourcefv","alSourceiv","alSourceQueueBuffers","alSourceUnqueueBuffers","alGenSources","alDeleteSources","alGetSourcei","alGetSourcef","alGetSourcefv","alGetBufferi","alGetProcAddress","alcGetProcAddress","alcGetCurrentContext","alcDestroyContext","alcGetContextsDevice","alcGetIntegerv","alcOpenDevice","alcCloseDevice","alcCreateContext","alcMakeContextCurrent","alGetError"};
  internal sealed class Export {internal uint Rva,Ordinal;}
  sealed class Exports {
   internal readonly byte[] Bytes;internal readonly Dictionary<string,Export> Names=new Dictionary<string,Export>(StringComparer.Ordinal);
   readonly int table,sections;readonly uint headers,exportRva,exportBytes;
   static uint U(byte[] b,int at){if(at<0||at>b.Length-4)throw new InvalidDataException("音频 PE 字段越界。");return BitConverter.ToUInt32(b,at);}
   static ushort H(byte[] b,int at){if(at<0||at>b.Length-2)throw new InvalidDataException("音频 PE 字段越界。");return BitConverter.ToUInt16(b,at);}
   internal int Raw(uint rva,int count){
    if(count<1)throw new InvalidDataException("音频 PE 映射长度无效。");
    if(rva<headers&&(long)rva+count<=headers&&(long)rva+count<=Bytes.Length)return (int)rva;
    int found=-1;for(int i=0;i<sections;i++){int at=table+i*40;uint va=U(Bytes,at+12),size=U(Bytes,at+16),offset=U(Bytes,at+20);if(rva>=va&&(long)rva+count<=(long)va+size){long raw=(long)offset+rva-va;if(found>=0||raw<0||raw+count>Bytes.Length)throw new InvalidDataException("音频 PE 映射冲突或越界。");found=(int)raw;}}
    if(found<0)throw new InvalidDataException("音频 PE 导出映射缺失。");return found;
   }
   // Required names are short ASCII. An unrelated long/non-ASCII extra export
   // does not become a new compatibility gate; the normal loader owns it.
   string Name(uint rva){var value=new StringBuilder();for(int i=0;i<512;i++){if((long)rva+i>UInt32.MaxValue)throw new InvalidDataException("音频 PE 导出名称越界。");byte b=Bytes[Raw(rva+(uint)i,1)];if(b==0)return i>0?value.ToString():null;if(b<32||b>126)return null;value.Append((char)b);}return null;}
   internal Exports(byte[] bytes){
    PeDiskMap.Read(bytes);Bytes=bytes;int pe=(int)U(bytes,60),o=pe+24;sections=H(bytes,pe+6);table=o+H(bytes,pe+20);headers=U(bytes,o+60);
    if((H(bytes,pe+22)&0x2000)==0||U(bytes,o+92)<1)throw new InvalidDataException("音频组件不是有导出的 x86 DLL。");
    exportRva=U(bytes,o+96);exportBytes=U(bytes,o+100);if(exportRva==0||exportBytes<40||(long)exportRva+exportBytes>U(bytes,o+56))throw new InvalidDataException("音频组件导出目录缺失或越界。");
    int e=Raw(exportRva,40);uint ordinalBase=U(bytes,e+16),functions=U(bytes,e+20),names=U(bytes,e+24);
    if(functions==0||functions>65536||names>65536)throw new InvalidDataException("音频组件导出表无效。");
    int fa=Raw(U(bytes,e+28),checked((int)functions*4));int na=names==0?0:Raw(U(bytes,e+32),checked((int)names*4));int oa=names==0?0:Raw(U(bytes,e+36),checked((int)names*2));
    for(int i=0;i<(int)names;i++){uint slot=H(bytes,oa+i*2);if(slot>=functions||(long)ordinalBase+slot>UInt32.MaxValue)throw new InvalidDataException("音频组件导出 ordinal 越界。");string name=Name(U(bytes,na+i*4));if(name==null)continue;uint address=U(bytes,fa+(int)slot*4);if(address==0)continue;Raw(address,1);if(Names.ContainsKey(name))throw new InvalidDataException("音频组件导出名称重复。");Names.Add(name,new Export{Rva=address,Ordinal=ordinalBase+slot});}
   }
   internal void Require(IEnumerable<string> names){foreach(string name in names)if(!Names.ContainsKey(name))throw new InvalidDataException("缺少必需接口 "+name);}
   internal uint ForwardOrdinal(Export symbol){
    if(symbol.Rva>=exportRva&&(long)symbol.Rva<(long)exportRva+exportBytes)return 0; // PE forwarders resolve during normal loading.
    int at;try{at=Raw(symbol.Rva,12);}catch(InvalidDataException){return 0;}
    int push;uint ordinal;if(Bytes[at]==0x6a){push=2;ordinal=Bytes[at+1]<128?Bytes[at+1]:0u;}else if(Bytes[at]==0x68){try{at=Raw(symbol.Rva,15);}catch(InvalidDataException){return 0;}push=5;ordinal=U(Bytes,at+1);}else return 0;
    return Bytes[at+push]==0xe8&&Bytes[at+push+5]==0x83&&Bytes[at+push+6]==0xc4&&Bytes[at+push+7]==4&&Bytes[at+push+8]==0xff&&Bytes[at+push+9]==0xe0?ordinal:0;
   }
  }
  internal static void Check(byte[][] bytes){
   if(bytes==null||bytes.Length!=3||bytes.Any(b=>b==null))throw new InvalidDataException("音频组件必须完整配套。");
   var front=new Exports(bytes[0]);var proxy=new Exports(bytes[1]);var backend=new Exports(bytes[2]);front.Require(new[]{"getSoundEngine","shutdownSoundEngine"});proxy.Require(RequiredOpenAL);backend.Require(RequiredOpenAL);
   // Only recognized actual ordinal stubs impose a mapping. Do not demand 176
   // exports, identical tables, or assign this implementation to an unknown proxy.
   foreach(var pair in proxy.Names){uint ordinal=proxy.ForwardOrdinal(pair.Value);if(ordinal==0)continue;Export target;if(!backend.Names.TryGetValue(pair.Key,out target)||target.Ordinal!=ordinal)throw new InvalidDataException("音频代理 / 后端 ordinal 配对不符："+pair.Key);}
  }
  internal static AudioEnhancementPreview Capture(InstallationBinding binding){
   var result=new AudioEnhancementPreview();var bytes=new byte[3][];
   for(int i=0;i<3;i++){string relative=AudioEnhancementComponents.Paths[i];try{var file=WindowsFileOps.Read(WindowsFileOps.ValidateRelative(binding,relative,true),128*1024*1024,out bytes[i]);result.Files[relative]=file;if(file.Exists)result.Present++;}catch(Exception e){if(!(e is IOException)&&!(e is UnauthorizedAccessException)&&!(e is System.ComponentModel.Win32Exception))throw;result.Error="无法读取 "+AudioEnhancementComponents.Names[i]+"："+e.Message;}}
   byte[] receipt=null;
   try{
    string path=WindowsFileOps.ValidateRelative(binding,AudioEnhancementComponents.ReceiptPath,true);
    result.Files[AudioEnhancementComponents.ReceiptPath]=WindowsFileOps.Read(path,1024,out receipt);
   }catch(Exception e){if(!(e is IOException)&&!(e is UnauthorizedAccessException)&&!(e is System.ComponentModel.Win32Exception))throw;}
   if(result.Error!=null||result.Present==0)return result;
   if(result.Present!=3){result.Error="缺少完整三件（现有 "+result.Present+" / 3），不混装新旧组件";return result;}
   try{Check(bytes);result.Compatible=true;result.Official=Enumerable.Range(0,3).All(i=>result.Files[AudioEnhancementComponents.Paths[i]].Length==AudioEnhancementComponents.Lengths[i]&&String.Equals(result.Files[AudioEnhancementComponents.Paths[i]].SHA256,AudioEnhancementComponents.Hashes[i],StringComparison.OrdinalIgnoreCase));}catch(InvalidDataException e){result.Error=e.Message;}
   result.Owned=receipt!=null&&Encoding.ASCII.GetString(receipt)==ReceiptText(AudioEnhancementComponents.Paths.Select(p=>result.Files[p].SHA256));
   return result;
  }
  static string ReceiptText(IEnumerable<string> hashes){return "BF2OE AudioRedux\n"+String.Join("\n",hashes)+"\n";}
  internal static byte[] Receipt(){return Encoding.ASCII.GetBytes(ReceiptText(AudioEnhancementComponents.Hashes));}
 }
}
