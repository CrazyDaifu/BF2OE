using System;using System.IO;using System.Collections.Generic;using System.Linq;
namespace BF2Patcher {
    internal sealed class PeDiskMap {
        internal readonly int ImageEnd,ChecksumOffset,CharacteristicsOffset;
        internal readonly bool HasCertificate;
        internal readonly List<DiskSpan> Raw;
        internal struct DiskSpan {internal long Start,End;internal DiskSpan(long start,long end){Start=start;End=end;}}
        PeDiskMap(int end,int checksum,int flags,bool cert,List<DiskSpan> raw){ImageEnd=end;ChecksumOffset=checksum;CharacteristicsOffset=flags;HasCertificate=cert;Raw=raw;}
        static uint U(byte[] b,int at){if(at<0||at>b.Length-4)throw new InvalidDataException("PE字段越界。");return BitConverter.ToUInt32(b,at);}
        static ushort H(byte[] b,int at){if(at<0||at>b.Length-2)throw new InvalidDataException("PE字段越界。");return BitConverter.ToUInt16(b,at);}
        static bool Power(uint n){return n!=0&&(n&(n-1))==0;}
        internal static PeDiskMap Read(byte[] b) {
            if(b==null||b.Length<256||b.Length>128*1024*1024||b[0]!='M'||b[1]!='Z')throw new InvalidDataException("目标不是支持的PE文件或大小超限。");
            uint pu=U(b,60);if(pu<64||pu>(uint)b.Length-24)throw new InvalidDataException("PE头越界。");int p=(int)pu;
            if(U(b,p)!=0x4550||H(b,p+4)!=0x14c)throw new InvalidDataException("目标不是有效x86 PE。");
            int sections=H(b,p+6),optional=H(b,p+20),o=p+24;if(sections<1||sections>96||optional<96||o>b.Length-optional||H(b,o)!=0x10b)throw new InvalidDataException("PE32区段/可选头无效。");
            int table=o+optional;if(table>b.Length-sections*40)throw new InvalidDataException("PE节表已截断。");
            uint file=U(b,o+36),section=U(b,o+32),headers=U(b,o+60),imageSize=U(b,o+56);
            if(!Power(file)||file<512||file>65536||!Power(section)||section<file||headers>(uint)b.Length||headers<(uint)(table+sections*40)||headers%file!=0)throw new InvalidDataException("PE对齐/头空间无效。");
            var raw=new List<DiskSpan>();var virt=new List<DiskSpan>();long end=headers;
            for(int i=0;i<sections;i++){
                int at=table+i*40;uint vs=U(b,at+8),va=U(b,at+12),size=U(b,at+16),offset=U(b,at+20);long ve=(long)va+Math.Max(vs,size);
                if(Math.Max(vs,size)>0){if(va%section!=0||ve>UInt32.MaxValue||ve>imageSize||va<headers)throw new InvalidDataException("PE虚拟区间无效。");virt.Add(new DiskSpan(va,ve));}
                if(size==0)continue;long re=(long)offset+size;if(offset<headers||offset%file!=0||size%file!=0||re>b.Length)throw new InvalidDataException("PE磁盘区段已截断或未对齐。");raw.Add(new DiskSpan(offset,re));end=Math.Max(end,re);
            }
            foreach(var list in new[]{raw,virt}){var a=list.OrderBy(x=>x.Start).ToArray();for(int i=1;i<a.Length;i++)if(a[i].Start<a[i-1].End)throw new InvalidDataException("PE区段相互重叠。");}
            bool cert=false;uint directories=U(b,o+92);if(directories>16||optional<96+directories*8)throw new InvalidDataException("PE目录越界。");
            if(directories>4){uint cp=U(b,o+128),cs=U(b,o+132);if((cp==0)!=(cs==0)||(long)cp+cs>b.Length||cp!=0&&(cp%8!=0||cp<end))throw new InvalidDataException("PE证书目录无效。");cert=cp!=0;}
            return new PeDiskMap((int)end,o+64,p+22,cert,raw);
        }
        internal bool ContainsRaw(int offset,int count){return offset>=0&&count>0&&Raw.Any(s=>offset>=s.Start&&(long)offset+count<=s.End);}
        internal byte[] BindingBytes(byte[] image){var b=new byte[ImageEnd];Buffer.BlockCopy(image,0,b,0,b.Length);Array.Clear(b,ChecksumOffset,4);return b;}
        internal string ImageBinding(byte[] image){return PatchEngine.Hash(BindingBytes(image));}
    }
}
