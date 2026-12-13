using System;using System.Runtime.InteropServices;
namespace BF2Patcher {static class MotionCliConsole {
 [DllImport("kernel32.dll",SetLastError=true)]static extern bool AttachConsole(uint processId);
 [DllImport("kernel32.dll")]static extern IntPtr GetStdHandle(int which);
 internal static void Prepare(){
  IntPtr output=GetStdHandle(-11);if(output==IntPtr.Zero||output==new IntPtr(-1))AttachConsole(0xffffffff);
  Console.SetOut(new System.IO.StreamWriter(Console.OpenStandardOutput(),new System.Text.UTF8Encoding(false)){AutoFlush=true});
  Console.SetError(new System.IO.StreamWriter(Console.OpenStandardError(),new System.Text.UTF8Encoding(false)){AutoFlush=true});
 }
}}
