using System;
using System.IO;
using System.Security.Cryptography;
using System.Text;
namespace BF2Patcher {
    // Consumer of stamp_final_build.py's final-image record. CurrentPeBuilder
    // copies it with the already trusted template; Apply must never invent a
    // new identity for an unexpected target or reuse the stock whole-file SHA.
    internal static class AiNativeBuildIdentity {
        static readonly byte[] Marker=Encoding.ASCII.GetBytes("BF2OEAIHOOKMETA1");
        static readonly uint[] Windows={0x00bddb,0x0dc66e,0x0cea60,0x00cff9,0x40f4d0,
            0x00c133,0x0dc6b0,0x0cf048,0x040510,0x14cee1,0x14cef2,0x14cdcc,0x14cefc,0x14cdc9};
        static readonly string[] Bytes={"ff522884c0","c781e8020000003c1c46","558bec81ecac010000","e812350300","568bf18b4608",
            "8d4dece8d5c3ffff5e5b8be55dc21400","5dc20400","c7870001000002000000","a081439a00c3",
            "ff154cf18700","ffd083c40484c0","ff157cf18700","ff157cf18700","ffd0"};
        static uint U(byte[] image,int at){if(at<0||at>image.Length-4)throw new InvalidDataException("AI final metadata is truncated.");return BitConverter.ToUInt32(image,at);}
        static ushort H(byte[] image,int at){if(at<0||at>image.Length-2)throw new InvalidDataException("AI final metadata is truncated.");return BitConverter.ToUInt16(image,at);}
        static bool Match(byte[] image,int at,byte[] wanted){if(at<0||at>image.Length-wanted.Length)return false;for(int i=0;i<wanted.Length;i++)if(image[at+i]!=wanted[i])return false;return true;}
        static int RvaToRaw(byte[] image,int sectionTable,int count,uint rva,int bytes){
            for(int i=0;i<count;i++){int at=sectionTable+40*i;uint start=U(image,at+12),size=U(image,at+16),raw=U(image,at+20);
                if(rva>=start&&(long)rva+bytes<=(long)start+size){long answer=(long)raw+rva-start;if(answer<0||answer>image.Length-bytes)break;return (int)answer;}}
            throw new InvalidDataException("AI native critical RVA is not backed by this final image.");
        }
        static uint RawToRva(byte[] image,int sectionTable,int count,int raw,int bytes){
            for(int i=0;i<count;i++){int at=sectionTable+40*i;uint start=U(image,at+20),size=U(image,at+16),rva=U(image,at+12);
                if(raw>=start&&(long)raw+bytes<=(long)start+size)return checked(rva+(uint)raw-start);}
            throw new InvalidDataException("AI native build record is not backed by a copied payload section.");
        }
        static void Put(byte[] image,int at,uint value){if(at<0||at>image.Length-4)throw new InvalidDataException("AI final metadata write is out of range.");Buffer.BlockCopy(BitConverter.GetBytes(value),0,image,at,4);}
        static bool Equal(byte[] image,int at,byte[] wanted){if(at<0||at>image.Length-wanted.Length)return false;for(int i=0;i<wanted.Length;i++)if(image[at+i]!=wanted[i])return false;return true;}
        static byte[] BuildTag(byte[] image,int imageEnd,int record,int checksumOffset){
            if(imageEnd<0||imageEnd>image.Length||record<0||record>imageEnd-96||checksumOffset<0||checksumOffset>imageEnd-4)throw new InvalidDataException("AI final identity preimage is out of range.");
            var preimage=new byte[imageEnd];Buffer.BlockCopy(image,0,preimage,0,imageEnd);Array.Clear(preimage,record+16,80);Array.Clear(preimage,checksumOffset,4);
            using(var sha=SHA256.Create())return sha.ComputeHash(preimage);
        }
        static void VerifyWindows(byte[] image,int sectionTable,int count){
            for(int i=0;i<Windows.Length;i++){byte[] wanted=PatchEngine.DecodeHex(Bytes[i]);int raw=RvaToRaw(image,sectionTable,count,Windows[i],wanted.Length);if(!Match(image,raw,wanted))throw new InvalidDataException("AI native lifecycle critical window differs from the supported final build: "+Windows[i].ToString("X"));}
        }
        static int FindRecord(byte[] image,PeDiskMap map){
            int record=-1;
            for(int i=0;i<=map.ImageEnd-96;i++)if(image[i]==Marker[0]&&Match(image,i,Marker)&&U(image,i+16)==0x31484941&&U(image,i+20)==1&&U(image,i+24)==80){
                if(record!=-1)throw new InvalidDataException("Duplicate AI final build records.");
                record=i;
            }
            if(record<0||!map.ContainsRaw(record,96))throw new InvalidDataException("AI final build metadata was not produced/copied/stamped.");
            return record;
        }
        // Rebuild the final-image record only after a trusted route transform
        // and the current settings projection are complete. Its SHA-256
        // preimage matches stamp_final_build.py: mutable PE CheckSum and the
        // 80-byte identity are zeroed, while the full final PE layout is bound.
        internal static byte[] SealFinalImage(byte[] source){
            if(source==null)throw new ArgumentNullException("source");var map=PeDiskMap.Read(source);int imageEnd=map.ImageEnd;
            if(imageEnd!=source.Length||map.HasCertificate)throw new InvalidDataException("AI final identity can only seal a complete unsigned PE image before settings are appended.");
            int pe=checked((int)U(source,60)),optional=pe+24,optionalBytes=H(source,pe+20),count=H(source,pe+6),table=optional+optionalBytes;
            if(optionalBytes!=224||U(source,optional+28)!=0x400000)throw new InvalidDataException("AI native lifecycle requires the supported final x86 image.");
            int record=FindRecord(source,map);
            VerifyWindows(source,table,count);uint recordRva=RawToRva(source,table,count,record,96);
            var sealedImage=(byte[])source.Clone();Array.Clear(sealedImage,record+16,80);Array.Clear(sealedImage,optional+64,4);
            byte[] tag=BuildTag(sealedImage,imageEnd,record,optional+64);
            uint[] fields={0x31484941,1,80,U(sealedImage,optional+28),U(sealedImage,optional+56),U(sealedImage,pe+8),U(sealedImage,optional+16),0,(uint)count,U(sealedImage,optional+60),(uint)optionalBytes,recordRva};
            for(int i=0;i<fields.Length;i++)Put(sealedImage,record+16+i*4,fields[i]);Buffer.BlockCopy(tag,0,sealedImage,record+16+48,32);
            Put(sealedImage,optional+64,FeatureEngine.Checksum(sealedImage,optional+64));Require(sealedImage);return sealedImage;
        }
        internal static PeDiskMap Require(byte[] image){
            var map=PeDiskMap.Read(image);int pe=checked((int)U(image,60)),optional=pe+24,count=H(image,pe+6),optionalBytes=H(image,pe+20),table=optional+optionalBytes;
            if(optionalBytes!=224||U(image,optional+28)!=0x400000)throw new InvalidDataException("AI native lifecycle requires the supported final x86 image.");
            int record=FindRecord(image,map);
            int m=record+16;uint recordRva=RawToRva(image,table,count,record,96);
            uint[] expected={0x31484941,1,80,U(image,optional+28),U(image,optional+56),U(image,pe+8),
                U(image,optional+16),0,(uint)count,U(image,optional+60),(uint)optionalBytes,recordRva};
            for(int i=0;i<expected.Length;i++)if(U(image,m+4*i)!=expected[i])throw new InvalidDataException("Final AI build metadata does not match the actual Apply image.");
            bool tag=false;for(int i=0;i<32;i++)tag|=image[m+48+i]!=0;
            if(!tag)throw new InvalidDataException("AI final build tag is unsealed.");
            VerifyWindows(image,table,count);
            if(!Equal(image,m+48,BuildTag(image,map.ImageEnd,record,optional+64)))throw new InvalidDataException("AI final build tag does not match the completed image bytes.");
            if(U(image,optional+64)!=FeatureEngine.Checksum(image,optional+64))throw new InvalidDataException("AI final image PE checksum is stale.");
            // SettingsRecord adds an overlay and recomputes CheckSum. The tag
            // covers exactly ImageEnd bytes and remains valid for that overlay.
            return map;
        }
    }
}
