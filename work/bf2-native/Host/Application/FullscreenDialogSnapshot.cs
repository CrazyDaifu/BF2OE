using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Runtime.InteropServices;
using System.Text;

public static class BF2DialogSnapshot {
    public class ControlInfo { public string Handle; public string Class; public string Text; public bool TextTimedOut; public bool TextTruncated; }
    public class WindowInfo {
        public string Handle; public uint Pid; public uint Thread;
        public string Class; public string Title; public string Owner; public uint OwnerPid;
        public string RootOwner; public string Foreground;
        public bool Visible; public bool Enabled; public bool Minimized; public bool DialogClass; public bool TitleTruncated;
        public uint Style; public uint ExtendedStyle; public int Width; public int Height; public ControlInfo[] Controls;
    }
    public class TestResult { public int Checks; public bool Passed; public WindowInfo Dialog; }
    private delegate bool EnumCallback(IntPtr hwnd, IntPtr parameter);
    [DllImport("user32.dll")] private static extern bool EnumWindows(EnumCallback callback, IntPtr p);
    [DllImport("user32.dll")] private static extern bool EnumChildWindows(IntPtr hwnd, EnumCallback callback, IntPtr p);
    [DllImport("user32.dll")] private static extern uint GetWindowThreadProcessId(IntPtr hwnd, out uint pid);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] private static extern int GetClassNameW(IntPtr hwnd, StringBuilder text, int count);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] private static extern int GetWindowTextW(IntPtr hwnd, StringBuilder text, int count);
    [DllImport("user32.dll")] private static extern IntPtr GetWindow(IntPtr hwnd, uint command);
    [DllImport("user32.dll")] private static extern IntPtr GetAncestor(IntPtr hwnd, uint flags);
    [DllImport("user32.dll")] private static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] private static extern bool IsWindowVisible(IntPtr hwnd);
    [DllImport("user32.dll")] private static extern bool IsWindowEnabled(IntPtr hwnd);
    [DllImport("user32.dll")] private static extern bool IsIconic(IntPtr hwnd);
    [DllImport("user32.dll")] private static extern int GetWindowLongW(IntPtr hwnd, int index);
    [StructLayout(LayoutKind.Sequential)] private struct Rect { public int Left,Top,Right,Bottom; }
    [DllImport("user32.dll")] private static extern bool GetWindowRect(IntPtr hwnd,out Rect rect);
    [DllImport("user32.dll", CharSet=CharSet.Unicode, SetLastError=true)]
    private static extern IntPtr SendMessageTimeoutW(IntPtr hwnd, uint msg, UIntPtr count, StringBuilder text, uint flags, uint timeout, out UIntPtr result);
    private static string Hex(IntPtr h) { return "0x" + h.ToInt64().ToString("X"); }
    private static string ClassName(IntPtr h) { var b=new StringBuilder(256); GetClassNameW(h,b,b.Capacity); return b.ToString(); }
    private static WindowInfo Read(IntPtr h, uint pid, uint thread) {
        var b=new StringBuilder(4096); GetWindowTextW(h,b,b.Capacity);
        IntPtr owner=GetWindow(h,4); uint ownerPid; GetWindowThreadProcessId(owner,out ownerPid);
        var r=new WindowInfo { Handle=Hex(h), Pid=pid, Thread=thread, Class=ClassName(h), Title=b.ToString(),
            Owner=Hex(owner), OwnerPid=ownerPid, RootOwner=Hex(GetAncestor(h,3)), Foreground=Hex(GetForegroundWindow()),
            Visible=IsWindowVisible(h), Enabled=IsWindowEnabled(h), Minimized=IsIconic(h), TitleTruncated=b.Length>=b.Capacity-1,
            Style=unchecked((uint)GetWindowLongW(h,-16)), ExtendedStyle=unchecked((uint)GetWindowLongW(h,-20)) };
        r.DialogClass=r.Class=="#32770";
        Rect rect; if(GetWindowRect(h,out rect)) { r.Width=rect.Right-rect.Left; r.Height=rect.Bottom-rect.Top; }
        var controls=new List<ControlInfo>();
        if(r.DialogClass) {
            EnumChildWindows(h,delegate(IntPtr child,IntPtr ignored) {
                if(controls.Count>=24) return false;
                uint childPid; GetWindowThreadProcessId(child,out childPid);
                if(childPid!=pid) return true;
                string cls=ClassName(child);
                if(cls!="Static" && cls!="Button" && cls!="Edit") return true;
                var text=new StringBuilder(32768); UIntPtr result;
                IntPtr ok=SendMessageTimeoutW(child,0xD,new UIntPtr((uint)text.Capacity),text,0x2|0x20,30,out result);
                controls.Add(new ControlInfo {Handle=Hex(child),Class=cls,Text=ok==IntPtr.Zero?null:text.ToString(),TextTimedOut=ok==IntPtr.Zero,TextTruncated=ok!=IntPtr.Zero&&text.Length>=text.Capacity-1});
                return true;
            },IntPtr.Zero);
        }
        r.Controls=controls.ToArray(); return r;
    }
    public static WindowInfo[] Capture(uint pid) {
        var result=new List<WindowInfo>();
        EnumWindows(delegate(IntPtr hwnd,IntPtr ignored) {
            uint found; uint thread=GetWindowThreadProcessId(hwnd,out found);
            if(found==pid) result.Add(Read(hwnd,found,thread));
            return true;
        },IntPtr.Zero);
        return result.ToArray();
    }
}
