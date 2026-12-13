using System;using System.IO;using System.Linq;using System.Collections.Generic;using System.Security.Cryptography;using System.Runtime.InteropServices;using System.Web.Script.Serialization;
namespace BF2Patcher {
 public sealed class Edit {public int Offset{get;set;}public string Before{get;set;}public string After{get;set;}public byte[] OldBytes{get{return Convert.FromBase64String(Before);}}public byte[] NewBytes{get{return Convert.FromBase64String(After);}}}
 public sealed class PatchModule {public string Id{get;set;}public string Name{get;set;}public string Version{get;set;}public string Description{get;set;}public string Validation{get;set;}public string ExpectedSHA256{get;set;}public List<Edit> Edits{get;set;}public string Append{get;set;}}
 public sealed class ModuleState {public string Id{get;set;}public string Name{get;set;}public bool Enabled{get;set;}public string State{get{return Enabled?"已应用":"未应用";}}}
 public sealed class OperationResult {public string Action{get;set;}public string Target{get;set;}public string Module{get;set;}public string BeforeSHA256{get;set;}public string AfterSHA256{get;set;}public string Note{get;set;}}
 // Historical name retained for the small shared utility API. There is no
 // legacy engine, runtime chain, old template transformer or file writer here.
 public static class PatchEngine {
     internal static byte[] DecodeHex(string text) {
         if(String.IsNullOrEmpty(text)||text.Length%2!=0||text.Length>8192)throw new InvalidDataException("十六进制字节无效。");
         var bytes=new byte[text.Length/2];
         for(int i=0;i<bytes.Length;i++)bytes[i]=Convert.ToByte(text.Substring(i*2,2),16);
         return bytes;
     }
  public static JavaScriptSerializer Serializer(){return new JavaScriptSerializer{MaxJsonLength=16000000,RecursionLimit=100};}
  public static string Hash(byte[] bytes){using(var sha=SHA256.Create())return BitConverter.ToString(sha.ComputeHash(bytes)).Replace("-","").ToLowerInvariant();}
  [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)]static extern IntPtr CreateFileMapping(Microsoft.Win32.SafeHandles.SafeFileHandle file,IntPtr attributes,uint protection,uint high,uint low,string name);
  [DllImport("kernel32.dll")]static extern bool CloseHandle(IntPtr handle);
  // SEC_IMAGE | PAGE_READONLY also works on Windows 7. Only create/close the section; never map or execute it.
  const uint ReadOnlyImageSection = 0x01000002;
  public static void VerifyWindowsImage(string path){using(var file=new FileStream(path,FileMode.Open,FileAccess.Read,FileShare.Read)){IntPtr section=CreateFileMapping(file.SafeFileHandle,IntPtr.Zero,ReadOnlyImageSection,0,0,null);if(section==IntPtr.Zero)throw new InvalidDataException("Windows映像检查失败："+Marshal.GetLastWin32Error());CloseHandle(section);}}
 }
}
