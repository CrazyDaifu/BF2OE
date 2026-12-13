using System;
using System.IO;
using System.Runtime.InteropServices;
class Python27FixtureRunner {
    [DllImport("kernel32.dll",EntryPoint="SetDllDirectoryW",CharSet=CharSet.Unicode,SetLastError=true)]
    static extern bool SetDllDirectory(string path);
    [DllImport("kernel32.dll",EntryPoint="LoadLibraryW",CharSet=CharSet.Unicode,SetLastError=true)]
    static extern IntPtr LoadLibrary(string path);
    [DllImport("kernel32.dll",CharSet=CharSet.Ansi,ExactSpelling=true)]
    static extern IntPtr GetProcAddress(IntPtr module,string name);
    [UnmanagedFunctionPointer(CallingConvention.Cdecl)]delegate void Initialize();
    [UnmanagedFunctionPointer(CallingConvention.Cdecl)]delegate int Run([MarshalAs(UnmanagedType.LPStr)]string source,IntPtr flags);
    static int Main(string[] args){try{
        if(IntPtr.Size!=4||args.Length!=2)throw new ArgumentException("x86 runner PRIVATE_ROOT AUTHORED_FIXTURE required");
        string root=Path.GetFullPath(args[0]),script=Path.GetFullPath(args[1]);
        if(!File.Exists(script)||!File.Exists(Path.Combine(root,"dice_py.dll"))||!File.Exists(Path.Combine(root,"dice_py.zip")))throw new FileNotFoundException("Private runtime or authored fixture missing");
        if(!SetDllDirectory(root))throw new System.ComponentModel.Win32Exception(Marshal.GetLastWin32Error());
        IntPtr module=LoadLibrary(Path.Combine(root,"dice_py.dll"));if(module==IntPtr.Zero)throw new System.ComponentModel.Win32Exception(Marshal.GetLastWin32Error());
        foreach(string flag in new[]{"Py_NoSiteFlag","Py_IgnoreEnvironmentFlag","Py_DontWriteBytecodeFlag"}){
            IntPtr address=GetProcAddress(module,flag);if(address==IntPtr.Zero)throw new InvalidOperationException("Missing isolation flag: "+flag);Marshal.WriteInt32(address,1);
        }
        IntPtr init=GetProcAddress(module,"Py_Initialize"),run=GetProcAddress(module,"PyRun_SimpleStringFlags");
        if(init==IntPtr.Zero||run==IntPtr.Zero)throw new InvalidOperationException("Required runtime exports missing");
        ((Initialize)Marshal.GetDelegateForFunctionPointer(init,typeof(Initialize)))();
        string zip=Path.Combine(root,"dice_py.zip").Replace('\\','/').Replace("'","\\'");
        script=script.Replace('\\','/').Replace("'","\\'");
        string source="import sys;sys.path=['"+zip+"'];sys.argv=['"+script+"'];__file__='"+script+"';execfile('"+script+"')";
        int result=((Run)Marshal.GetDelegateForFunctionPointer(run,typeof(Run)))(source,IntPtr.Zero);
        Console.WriteLine("PYTHON27_AUTHORED_RULE_CHAIN_RC="+result);return result==0?0:1;
    }catch(Exception error){Console.Error.WriteLine(error);return 1;}}
}
