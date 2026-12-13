using System;
using System.IO;
using System.Linq;
namespace BF2Patcher {
    // CurrentPeBuilder owns the persistent two-byte projection. This reader never changes the window state flag
    // or the native dialog's buttons, return dispatch, or fatal breakpoint.
    public static class NativeErrorDialogPatch {
        const string CallbackHex="558bec568bf18b4e7885c97418e8ae2c260084c0740f8b4e78e8f25915008b108bc8ff522c8b4e7c85c97418e88f2c260084c0740f8b4e7ce8d35915008b108bc8ff522c837d0c065e741133d2b92c068800e8a986feff8338017440a1486f980085c074108b481085c974098b01ff502884c075278b45088378181072058b4004eb0383c0046a16680cb38900506a00ff1578f8870083f80a7505cc5dc2080083f80b74f76a2aff15fcf58700cccc";
        static byte[] Expected(){return Enumerable.Range(0,CallbackHex.Length/2).Select(i=>Convert.ToByte(CallbackHex.Substring(i*2,2),16)).ToArray();}
        static long Locate(Stream stream,uint target,int length,bool executable){
            var r=new BinaryReader(stream);stream.Position=0;
            if(r.ReadUInt16()!=0x5a4d)throw new InvalidDataException("目标不是PE文件。");
            stream.Position=0x3c;uint header=r.ReadUInt32();
            stream.Position=header;if(r.ReadUInt32()!=0x4550||r.ReadUInt16()!=0x14c)throw new InvalidDataException("只支持匹配的32位BF2 EXE。");
            int count=r.ReadUInt16();stream.Position=header+20;int optional=r.ReadUInt16();
            stream.Position=header+24;if(r.ReadUInt16()!=0x10b)throw new InvalidDataException("目标不是PE32。");
            stream.Position=header+24+28;if(r.ReadUInt32()!=0x400000)throw new InvalidDataException("BF2映像基址不匹配。");
            for(int i=0;i<count;i++){
                stream.Position=header+24+optional+i*40+8;
                uint size=r.ReadUInt32(),rva=r.ReadUInt32(),rawSize=r.ReadUInt32(),raw=r.ReadUInt32();
                if(target>=rva&&target-rva<Math.Max(size,rawSize)){
                    long delta=target-rva;
                    if(delta+length>rawSize||raw+delta+length>stream.Length)throw new InvalidDataException("错误回调没有完整文件映射。");
                    if(executable){stream.Position=header+24+optional+i*40+36;uint flags=r.ReadUInt32();if(delta+length>size||(flags&0xe0000000)!=0x60000000)throw new InvalidDataException("报错接续代码没有完整只读执行映射。");}
                    return raw+delta;
                }
            }
            throw new InvalidDataException("没有找到BF2错误回调。");
        }
        static bool Validate(Stream stream,out long start){
            byte[] expected=Expected(),actual=new byte[expected.Length];start=Locate(stream,0x4a060,expected.Length,false);stream.Position=start;
            if(stream.Read(actual,0,actual.Length)!=actual.Length)throw new EndOfStreamException();
            bool enabled=actual[0x73]==0x90&&actual[0x74]==0x90;
            byte[] wrapperCall=PatchEngine.DecodeHex(NativeErrorWrapperInfo.CallAfter);
            if(actual.Skip(0x90).Take(6).SequenceEqual(wrapperCall)){
                if(!enabled)throw new InvalidDataException("原生错误框门控和接续调用状态不一致。");
                long mapped=Locate(stream,(uint)NativeErrorWrapperInfo.Rva,NativeErrorWrapperInfo.Bytes.Length,true);
                if(mapped!=NativeErrorWrapperInfo.RawOffset||!ReadEquals(stream,mapped,NativeErrorWrapperInfo.Bytes)||!ReadEquals(stream,NativeErrorWrapperInfo.RelocationOffset,PatchEngine.DecodeHex(NativeErrorWrapperInfo.RelocationAfter)))throw new InvalidDataException("原生错误框接续代码或重定位状态不匹配。");
                Buffer.BlockCopy(expected,0x90,actual,0x90,6);
            }
            if(enabled){actual[0x73]=0x75;actual[0x74]=0x27;}
            if(!actual.SequenceEqual(expected))throw new InvalidDataException("错误回调字节不匹配，无法读取原生报错状态。");
            return enabled;
        }
        static bool ReadEquals(Stream stream,long offset,byte[] wanted){var actual=new byte[wanted.Length];if(offset<0||offset>stream.Length-actual.Length)return false;stream.Position=offset;return stream.Read(actual,0,actual.Length)==actual.Length&&actual.SequenceEqual(wanted);}
        public static bool IsEnabled(string path){using(var f=new FileStream(path,FileMode.Open,FileAccess.Read,FileShare.ReadWrite)){long start;return Validate(f,out start);}}
    }
}
