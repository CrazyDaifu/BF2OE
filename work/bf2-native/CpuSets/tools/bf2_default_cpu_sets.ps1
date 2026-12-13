[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)]
    [ValidateSet('Inspect','SelfTest','Apply','Restore')]
    [string]$Mode,
    [uint32]$TargetPid = 0,
    [string]$InputPath,
    [string]$ReceiptPath,
    [Parameter(Mandatory=$true)]
    [string]$ReportPath,
    [switch]$Commit
)

$ErrorActionPreference = 'Stop'
if (-not [Environment]::Is64BitProcess) {
    throw 'Run this tool from 64-bit Windows PowerShell.'
}

$script:ExpectedImagePath = 'G:\BF2\BF2.exe'
$script:ExpectedImageSha256 = 'B1838DBF2B7D346EE5FD8EB106EB713C01D86DAAADF02E247BDC4D89B7077D0F'
$script:ExpectedImageBase = [UInt64]0x400000
$script:ExpectedCallsiteRva = [UInt64]0xD10EE
$script:ExpectedCallsiteBytes = 'E8 4D BF 74 00'
$script:TargetMaskRva = [UInt64]0x81F014
$script:ExpectedTargetMask = [UInt64]0x2
$script:StaticTargetEvidencePath = Join-Path $PSScriptRoot '..\reports\a2\current-image-callsite-20260930-001.txt'
$script:StaticTargetEvidenceSha256 = 'B4924DB1DD037DF28E09D2DC5D74F510F2DE77D014F4BA2CFB1626469B656F68'

if (-not ('Bf2CpuSetNative' -as [type])) {
Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;

public sealed class Bf2CpuSetInfo {
    public uint Id;
    public ushort Group;
    public byte LogicalProcessorIndex;
    public byte CoreIndex;
    public byte EfficiencyClass;
    public byte Flags;
    public bool Parked;
    public bool Allocated;
    public bool AllocatedToTargetProcess;
    public bool RealTime;
}
public sealed class Bf2CoreInfo {
    public ushort Group;
    public ulong Mask;
}
public sealed class Bf2SampleCounter {
    public long Samples;
    public long OnTargetCore;
    public Dictionary<string,long> ByProcessor = new Dictionary<string,long>();
}
public sealed class Bf2AffinityProbeResult {
    public bool CallbackInitialMaskIncludesTarget;
    public bool CallbackSelectedCpuSetsQueryPassed;
    public uint[] CallbackSelectedCpuSetIds;
    public ulong CallbackInitialMask;
    public ushort CallbackInitialGroup;
    public ulong CallbackBoundMask;
    public ushort CallbackBoundGroup;
    public int CallbackBindCount;
    public int CallbackHardMaskExactCount;
    public int CallbackRestoreExactCount;
    public int CallbackRestoreMaskIncludesTargetCount;
    public bool CallbackCleanupHardAffinityPassed;
    public Bf2SampleCounter CallbackNormalBefore = new Bf2SampleCounter();
    public Bf2SampleCounter CallbackHard = new Bf2SampleCounter();
    public Bf2SampleCounter CallbackNormalAfter = new Bf2SampleCounter();
    public bool ObserverInitialMaskIncludesTarget;
    public bool ObserverSelectedCpuSetsQueryPassed;
    public uint[] ObserverSelectedCpuSetIds;
    public ulong ObserverInitialMask;
    public ushort ObserverInitialGroup;
    public Bf2SampleCounter ObserverNormal = new Bf2SampleCounter();
    public List<string> Errors = new List<string>();
}

public static class Bf2CpuSetNative {
    [StructLayout(LayoutKind.Sequential)]
    public struct GroupAffinity {
        public UIntPtr Mask;
        public ushort Group;
    }
    [StructLayout(LayoutKind.Sequential)]
    public struct NativeFileTime {
        public uint Low;
        public uint High;
    }
    [StructLayout(LayoutKind.Sequential)]
    public struct ProcessorNumber {
        public ushort Group;
        public byte Number;
        public byte Reserved;
    }

    [DllImport("kernel32.dll", SetLastError=true)]
    public static extern IntPtr OpenProcess(uint access, bool inherit, uint processId);
    public static IntPtr OpenProcessWithError(uint access, uint processId, out int error) {
        IntPtr handle = OpenProcess(access, false, processId);
        error = handle == IntPtr.Zero ? Marshal.GetLastWin32Error() : 0;
        return handle;
    }
    [DllImport("kernel32.dll", SetLastError=true)]
    public static extern IntPtr OpenThread(uint access, bool inherit, uint threadId);
    [DllImport("kernel32.dll", SetLastError=true)]
    public static extern bool CloseHandle(IntPtr handle);
    [DllImport("kernel32.dll", SetLastError=true)]
    public static extern bool GetProcessTimes(IntPtr process, out NativeFileTime creation, out NativeFileTime exit, out NativeFileTime kernel, out NativeFileTime user);
    [DllImport("kernel32.dll", EntryPoint="QueryFullProcessImageNameW", CharSet=CharSet.Unicode, SetLastError=true)]
    public static extern bool QueryFullProcessImageName(IntPtr process, uint flags, StringBuilder imagePath, ref uint size);
    [DllImport("kernel32.dll", SetLastError=true)]
    public static extern bool GetProcessAffinityMask(IntPtr process, out UIntPtr processMask, out UIntPtr systemMask);
    [DllImport("kernel32.dll", SetLastError=true)]
    private static extern bool GetProcessGroupAffinity(IntPtr process, ref ushort groupCount, [Out] ushort[] groups);
    [DllImport("kernel32.dll", SetLastError=true)]
    public static extern bool GetThreadGroupAffinity(IntPtr thread, out GroupAffinity affinity);
    [DllImport("kernel32.dll", SetLastError=true)]
    public static extern bool GetThreadTimes(IntPtr thread, out NativeFileTime creation, out NativeFileTime exit, out NativeFileTime kernel, out NativeFileTime user);
    [DllImport("kernel32.dll", SetLastError=true)]
    public static extern ushort GetActiveProcessorGroupCount();
    [DllImport("kernel32.dll", SetLastError=true)]
    public static extern uint GetActiveProcessorCount(ushort groupNumber);
    [DllImport("kernel32.dll", SetLastError=true)]
    private static extern bool GetLogicalProcessorInformationEx(int relationship, IntPtr buffer, ref uint length);
    [DllImport("kernel32.dll", SetLastError=true)]
    public static extern bool GetSystemCpuSetInformation(IntPtr information, uint bufferLength, out uint returnedLength, IntPtr process, uint flags);
    [DllImport("kernel32.dll", SetLastError=true)]
    public static extern bool GetProcessDefaultCpuSets(IntPtr process, IntPtr cpuSetIds, uint cpuSetIdCount, out uint requiredIdCount);
    [DllImport("kernel32.dll", SetLastError=true)]
    public static extern bool SetProcessDefaultCpuSets(IntPtr process, IntPtr cpuSetIds, uint cpuSetIdCount);
    [DllImport("kernel32.dll", SetLastError=true)]
    public static extern bool GetThreadSelectedCpuSets(IntPtr thread, IntPtr cpuSetIds, uint cpuSetIdCount, out uint requiredIdCount);
    [DllImport("kernel32.dll", SetLastError=true)]
    public static extern bool ReadProcessMemory(IntPtr process, IntPtr baseAddress, byte[] buffer, UIntPtr size, out UIntPtr bytesRead);
    [DllImport("kernel32.dll", SetLastError=true)]
    public static extern UIntPtr SetThreadAffinityMask(IntPtr thread, UIntPtr threadAffinityMask);
    [DllImport("kernel32.dll")]
    public static extern IntPtr GetCurrentProcess();
    [DllImport("kernel32.dll")]
    public static extern IntPtr GetCurrentThread();
    [DllImport("kernel32.dll")]
    public static extern void GetCurrentProcessorNumberEx(out ProcessorNumber processorNumber);

    public static ulong FileTimeValue(NativeFileTime value) {
        return ((ulong)value.High << 32) | value.Low;
    }
    public static bool HasBit(ulong mask, int bit) {
        return bit >= 0 && bit < 64 && ((mask >> bit) & 1UL) != 0;
    }
    public static bool IsSingleBit(ulong mask) {
        return mask != 0 && (mask & (mask - 1)) == 0;
    }
    public static int BitIndex(ulong mask) {
        if (!IsSingleBit(mask)) return -1;
        int bit = 0;
        while ((mask & 1UL) == 0) { mask >>= 1; ++bit; }
        return bit;
    }
    public static ushort[] ReadProcessGroups(IntPtr process, out int error) {
        ushort count = 0;
        bool first = GetProcessGroupAffinity(process, ref count, null);
        int firstError = Marshal.GetLastWin32Error();
        if (first && count == 0) { error = 0; return new ushort[0]; }
        if (!first && firstError != 122) { error = firstError; return null; }
        if (count == 0) { error = 13; return null; }
        ushort[] groups = new ushort[count];
        if (!GetProcessGroupAffinity(process, ref count, groups)) { error = Marshal.GetLastWin32Error(); return null; }
        if (count != groups.Length) Array.Resize(ref groups, count);
        error = 0;
        return groups;
    }
    public static uint[] ReadProcessDefaults(IntPtr process, out int error) {
        for (int attempt = 0; attempt < 3; ++attempt) {
            uint required = 0;
            bool first = GetProcessDefaultCpuSets(process, IntPtr.Zero, 0, out required);
            int firstError = Marshal.GetLastWin32Error();
            if (first && required == 0) { error = 0; return new uint[0]; }
            if (!first && firstError != 122) { error = firstError; return null; }
            if (required == 0) { error = 13; return null; }
            IntPtr buffer = Marshal.AllocHGlobal(checked((int)required * 4));
            try {
                uint actual = 0;
                if (GetProcessDefaultCpuSets(process, buffer, required, out actual)) {
                    if (actual > required) { error = 122; continue; }
                    uint[] ids = new uint[actual];
                    for (int i = 0; i < actual; ++i) ids[i] = unchecked((uint)Marshal.ReadInt32(buffer, i * 4));
                    error = 0;
                    return ids;
                }
                int e = Marshal.GetLastWin32Error();
                if (e != 122) { error = e; return null; }
            } finally { Marshal.FreeHGlobal(buffer); }
        }
        error = 122;
        return null;
    }
    public static uint[] ReadThreadSelectedCpuSets(IntPtr thread, out int error) {
        for (int attempt = 0; attempt < 3; ++attempt) {
            uint required = 0;
            bool first = GetThreadSelectedCpuSets(thread, IntPtr.Zero, 0, out required);
            int firstError = Marshal.GetLastWin32Error();
            if (first && required == 0) { error = 0; return new uint[0]; }
            if (!first && firstError != 122) { error = firstError; return null; }
            if (required == 0) { error = 13; return null; }
            IntPtr buffer = Marshal.AllocHGlobal(checked((int)required * 4));
            try {
                uint actual = 0;
                if (GetThreadSelectedCpuSets(thread, buffer, required, out actual)) {
                    if (actual > required) { error = 122; continue; }
                    uint[] ids = new uint[actual];
                    for (int i = 0; i < actual; ++i) ids[i] = unchecked((uint)Marshal.ReadInt32(buffer, i * 4));
                    error = 0;
                    return ids;
                }
                int e = Marshal.GetLastWin32Error();
                if (e != 122) { error = e; return null; }
            } finally { Marshal.FreeHGlobal(buffer); }
        }
        error = 122;
        return null;
    }
    public static Bf2CpuSetInfo[] ReadSystemCpuSets(IntPtr process, out int error) {
        for (int attempt = 0; attempt < 3; ++attempt) {
            uint needed = 0;
            bool first = GetSystemCpuSetInformation(IntPtr.Zero, 0, out needed, process, 0);
            int firstError = Marshal.GetLastWin32Error();
            if (first && needed == 0) { error = 0; return new Bf2CpuSetInfo[0]; }
            if (!first && firstError != 122) { error = firstError; return null; }
            if (needed == 0) { error = 13; return null; }
            IntPtr buffer = Marshal.AllocHGlobal(checked((int)needed));
            try {
                uint returned = 0;
                if (!GetSystemCpuSetInformation(buffer, needed, out returned, process, 0)) {
                    int e = Marshal.GetLastWin32Error();
                    if (e == 122) continue;
                    error = e;
                    return null;
                }
                if (returned > needed) { error = 13; return null; }
                List<Bf2CpuSetInfo> rows = new List<Bf2CpuSetInfo>();
                uint offset = 0;
                while (offset < returned) {
                    if (returned - offset < 8) { error = 13; return null; }
                    IntPtr item = new IntPtr(buffer.ToInt64() + offset);
                    uint size = unchecked((uint)Marshal.ReadInt32(item, 0));
                    uint type = unchecked((uint)Marshal.ReadInt32(item, 4));
                    if (size < 8 || size > returned - offset) { error = 13; return null; }
                    if (type == 0) {
                        if (size < 20) { error = 13; return null; }
                        Bf2CpuSetInfo row = new Bf2CpuSetInfo();
                        row.Id = unchecked((uint)Marshal.ReadInt32(item, 8));
                        row.Group = unchecked((ushort)Marshal.ReadInt16(item, 12));
                        row.LogicalProcessorIndex = Marshal.ReadByte(item, 14);
                        row.CoreIndex = Marshal.ReadByte(item, 15);
                        row.EfficiencyClass = Marshal.ReadByte(item, 18);
                        row.Flags = Marshal.ReadByte(item, 19);
                        row.Parked = (row.Flags & 0x01) != 0;
                        row.Allocated = (row.Flags & 0x02) != 0;
                        row.AllocatedToTargetProcess = (row.Flags & 0x04) != 0;
                        row.RealTime = (row.Flags & 0x08) != 0;
                        rows.Add(row);
                    }
                    offset += size;
                }
                error = 0;
                return rows.ToArray();
            } finally { Marshal.FreeHGlobal(buffer); }
        }
        error = 122;
        return null;
    }
    public static Bf2CoreInfo[] ReadPhysicalCores(out int error) {
        for (int attempt = 0; attempt < 3; ++attempt) {
            uint bytes = 0;
            bool first = GetLogicalProcessorInformationEx(0, IntPtr.Zero, ref bytes);
            int firstError = Marshal.GetLastWin32Error();
            if (first || firstError != 122) { error = firstError; return null; }
            if (bytes == 0) { error = 13; return null; }
            IntPtr buffer = Marshal.AllocHGlobal(checked((int)bytes));
            try {
                if (!GetLogicalProcessorInformationEx(0, buffer, ref bytes)) {
                    int e = Marshal.GetLastWin32Error();
                    if (e == 122) continue;
                    error = e;
                    return null;
                }
                List<Bf2CoreInfo> cores = new List<Bf2CoreInfo>();
                uint offset = 0;
                int pointerBytes = IntPtr.Size;
                while (offset < bytes) {
                    if (bytes - offset < 8) { error = 13; return null; }
                    IntPtr item = new IntPtr(buffer.ToInt64() + offset);
                    int relationship = Marshal.ReadInt32(item, 0);
                    uint size = unchecked((uint)Marshal.ReadInt32(item, 4));
                    if (size < 8 || size > bytes - offset) { error = 13; return null; }
                    if (relationship == 0) {
                        if (size < 32) { error = 13; return null; }
                        ushort count = unchecked((ushort)Marshal.ReadInt16(item, 30));
                        int stride = pointerBytes + 8;
                        if (count == 0 || size < (uint)(32 + count * stride)) { error = 13; return null; }
                        for (int i = 0; i < count; ++i) {
                            int pos = 32 + i * stride;
                            ulong mask = pointerBytes == 8
                                ? unchecked((ulong)Marshal.ReadInt64(item, pos))
                                : unchecked((uint)Marshal.ReadInt32(item, pos));
                            ushort group = unchecked((ushort)Marshal.ReadInt16(item, pos + pointerBytes));
                            cores.Add(new Bf2CoreInfo { Group = group, Mask = mask });
                        }
                    }
                    offset += size;
                }
                error = 0;
                return cores.ToArray();
            } finally { Marshal.FreeHGlobal(buffer); }
        }
        error = 122;
        return null;
    }
    public static byte[] ReadRemote(IntPtr process, long address, uint length, out int error) {
        byte[] bytes = new byte[length];
        UIntPtr read;
        if (!ReadProcessMemory(process, new IntPtr(address), bytes, new UIntPtr(length), out read) || read.ToUInt64() != length) {
            error = Marshal.GetLastWin32Error();
            return null;
        }
        error = 0;
        return bytes;
    }
    public static bool SetProcessDefaults(IntPtr process, uint[] ids) {
        if (ids == null || ids.Length == 0) return SetProcessDefaultCpuSets(process, IntPtr.Zero, 0);
        IntPtr buffer = Marshal.AllocHGlobal(checked(ids.Length * 4));
        try {
            for (int i = 0; i < ids.Length; ++i) Marshal.WriteInt32(buffer, i * 4, unchecked((int)ids[i]));
            return SetProcessDefaultCpuSets(process, buffer, unchecked((uint)ids.Length));
        } finally { Marshal.FreeHGlobal(buffer); }
    }
    public static bool IsOnCore(ushort group, byte number, ushort targetGroup, ulong coreMask) {
        return group == targetGroup && HasBit(coreMask, number);
    }
    private static void AddSample(Bf2SampleCounter counter, ushort targetGroup, ulong coreMask) {
        ProcessorNumber p;
        GetCurrentProcessorNumberEx(out p);
        ++counter.Samples;
        if (IsOnCore(p.Group, p.Number, targetGroup, coreMask)) ++counter.OnTargetCore;
        string key = "G" + p.Group.ToString() + ":LP" + p.Number.ToString();
        long old;
        counter.ByProcessor.TryGetValue(key, out old);
        counter.ByProcessor[key] = old + 1;
    }
    private static void Collect(Bf2SampleCounter counter, ushort targetGroup, ulong coreMask, int milliseconds) {
        Stopwatch watch = Stopwatch.StartNew();
        while (watch.ElapsedMilliseconds < milliseconds) {
            AddSample(counter, targetGroup, coreMask);
            Thread.SpinWait(256);
        }
    }
    private static uint[] ReadSelectedOnCurrentThread(out int error) {
        return ReadThreadSelectedCpuSets(GetCurrentThread(), out error);
    }
    public static Bf2AffinityProbeResult RunAffinityProbe(ushort targetGroup, ulong targetMask, ulong targetCoreMask, int cycles, int normalMilliseconds, int hardMilliseconds) {
        Bf2AffinityProbeResult result = new Bf2AffinityProbeResult();
        ManualResetEvent start = new ManualResetEvent(false);
        int observerMilliseconds = checked(cycles * (normalMilliseconds + normalMilliseconds + hardMilliseconds));
        Thread observer = new Thread(delegate() {
            try {
                GroupAffinity initial;
                if (!GetThreadGroupAffinity(GetCurrentThread(), out initial)) {
                    result.Errors.Add("observer:GetThreadGroupAffinity:" + Marshal.GetLastWin32Error());
                    return;
                }
                result.ObserverInitialGroup = initial.Group;
                result.ObserverInitialMask = initial.Mask.ToUInt64();
                result.ObserverInitialMaskIncludesTarget = initial.Group == targetGroup && HasBit(result.ObserverInitialMask, BitIndex(targetMask));
                int selectedError;
                uint[] selected = ReadSelectedOnCurrentThread(out selectedError);
                result.ObserverSelectedCpuSetsQueryPassed = selected != null || selectedError == 0;
                result.ObserverSelectedCpuSetIds = selected ?? new uint[0];
                if (!result.ObserverSelectedCpuSetsQueryPassed) result.Errors.Add("observer:GetThreadSelectedCpuSets:" + selectedError);
                start.WaitOne();
                Collect(result.ObserverNormal, targetGroup, targetCoreMask, observerMilliseconds);
            } catch (Exception ex) {
                result.Errors.Add("observer:" + ex.GetType().Name + ":" + ex.Message);
            }
        });
        Thread callback = new Thread(delegate() {
            ulong savedMask = 0;
            ushort savedGroup = 0;
            bool haveSavedMask = false;
            bool currentlyBound = false;
            try {
                GroupAffinity initial;
                if (!GetThreadGroupAffinity(GetCurrentThread(), out initial)) {
                    result.Errors.Add("callback:GetThreadGroupAffinity:" + Marshal.GetLastWin32Error());
                    return;
                }
                savedGroup = initial.Group;
                savedMask = initial.Mask.ToUInt64();
                haveSavedMask = true;
                result.CallbackInitialGroup = savedGroup;
                result.CallbackInitialMask = savedMask;
                result.CallbackInitialMaskIncludesTarget = savedGroup == targetGroup && HasBit(savedMask, BitIndex(targetMask));
                int selectedError;
                uint[] selected = ReadSelectedOnCurrentThread(out selectedError);
                result.CallbackSelectedCpuSetsQueryPassed = selected != null || selectedError == 0;
                result.CallbackSelectedCpuSetIds = selected ?? new uint[0];
                if (!result.CallbackSelectedCpuSetsQueryPassed) result.Errors.Add("callback:GetThreadSelectedCpuSets:" + selectedError);
                if (savedGroup != targetGroup) {
                    result.Errors.Add("callback:initialGroupDoesNotMatchTarget");
                    return;
                }
                start.WaitOne();
                for (int i = 0; i < cycles; ++i) {
                    Collect(result.CallbackNormalBefore, targetGroup, targetCoreMask, normalMilliseconds);
                    UIntPtr previous = SetThreadAffinityMask(GetCurrentThread(), new UIntPtr(targetMask));
                    if (previous == UIntPtr.Zero) {
                        result.Errors.Add("callback:SetThreadAffinityMaskBind:" + Marshal.GetLastWin32Error());
                        break;
                    }
                    ++result.CallbackBindCount;
                    ulong previousMask = previous.ToUInt64();
                    currentlyBound = true;
                    GroupAffinity bound;
                    if (!GetThreadGroupAffinity(GetCurrentThread(), out bound)) {
                        result.Errors.Add("callback:GetThreadGroupAffinityBound:" + Marshal.GetLastWin32Error());
                    } else {
                        result.CallbackBoundGroup = bound.Group;
                        result.CallbackBoundMask = bound.Mask.ToUInt64();
                        if (bound.Group == targetGroup && bound.Mask.ToUInt64() == targetMask) ++result.CallbackHardMaskExactCount;
                        else result.Errors.Add("callback:boundHardMaskMismatch");
                    }
                    try {
                        Collect(result.CallbackHard, targetGroup, targetCoreMask, hardMilliseconds);
                    } finally {
                        UIntPtr restored = SetThreadAffinityMask(GetCurrentThread(), new UIntPtr(previousMask));
                        if (restored == UIntPtr.Zero) {
                            result.Errors.Add("callback:SetThreadAffinityMaskRestore:" + Marshal.GetLastWin32Error());
                            result.CallbackCleanupHardAffinityPassed = false;
                        } else {
                            currentlyBound = false;
                            GroupAffinity after;
                            if (GetThreadGroupAffinity(GetCurrentThread(), out after) &&
                                after.Group == savedGroup && after.Mask.ToUInt64() == savedMask) {
                                ++result.CallbackRestoreExactCount;
                                if (after.Group == targetGroup && HasBit(after.Mask.ToUInt64(), BitIndex(targetMask)))
                                    ++result.CallbackRestoreMaskIncludesTargetCount;
                            } else {
                                result.Errors.Add("callback:restoredHardMaskMismatch");
                                result.CallbackCleanupHardAffinityPassed = false;
                            }
                        }
                    }
                    if (!currentlyBound) Collect(result.CallbackNormalAfter, targetGroup, targetCoreMask, normalMilliseconds);
                    if (currentlyBound) break;
                }
            } catch (Exception ex) {
                result.Errors.Add("callback:" + ex.GetType().Name + ":" + ex.Message);
            } finally {
                if (currentlyBound && haveSavedMask) {
                    UIntPtr restored = SetThreadAffinityMask(GetCurrentThread(), new UIntPtr(savedMask));
                    GroupAffinity after;
                    result.CallbackCleanupHardAffinityPassed =
                        restored != UIntPtr.Zero && GetThreadGroupAffinity(GetCurrentThread(), out after) &&
                        after.Group == savedGroup && after.Mask.ToUInt64() == savedMask;
                    if (!result.CallbackCleanupHardAffinityPassed) result.Errors.Add("callback:finalHardAffinityCleanupFailed");
                } else {
                    result.CallbackCleanupHardAffinityPassed = haveSavedMask &&
                        result.CallbackRestoreExactCount == result.CallbackBindCount;
                }
            }
        });
        observer.IsBackground = true;
        callback.IsBackground = true;
        observer.Start();
        callback.Start();
        start.Set();
        callback.Join();
        observer.Join();
        start.Dispose();
        return result;
    }
}
'@
}

function Format-HexMask([UInt64]$Mask) { return ('0x{0:X}' -f $Mask) }
function Convert-HexMask([string]$Value) {
    if ([string]::IsNullOrWhiteSpace($Value)) { throw 'Missing hexadecimal mask.' }
    $text = $Value.Trim()
    if ($text.StartsWith('0x', [StringComparison]::OrdinalIgnoreCase)) { $text = $text.Substring(2) }
    return [Convert]::ToUInt64($text, 16)
}
function Get-Sha256Hex([string]$Path) {
    $sha = [System.Security.Cryptography.SHA256]::Create()
    $stream = [System.IO.File]::OpenRead($Path)
    try { return ([BitConverter]::ToString($sha.ComputeHash($stream))).Replace('-', '') }
    finally { $stream.Dispose(); $sha.Dispose() }
}
function Normalize-ImagePath([string]$Path) {
    if ($Path.StartsWith('\\?\', [StringComparison]::OrdinalIgnoreCase)) { return $Path.Substring(4) }
    return $Path
}
function Write-JsonExclusive([string]$Path, $Value) {
    $json = ConvertTo-Json -InputObject $Value -Depth 16
    $bytes = (New-Object System.Text.UTF8Encoding($false)).GetBytes($json + [Environment]::NewLine)
    $stream = New-Object System.IO.FileStream($Path, [System.IO.FileMode]::CreateNew, [System.IO.FileAccess]::Write, [System.IO.FileShare]::None)
    try { $stream.Write($bytes, 0, $bytes.Length); $stream.Flush($true) }
    finally { $stream.Dispose() }
}
function Replace-JsonOwned([string]$Path, $Value) {
    $json = ConvertTo-Json -InputObject $Value -Depth 16
    $bytes = (New-Object System.Text.UTF8Encoding($false)).GetBytes($json + [Environment]::NewLine)
    $temporary = $Path + '.' + [Guid]::NewGuid().ToString('N') + '.tmp'
    $backup = $Path + '.' + [Guid]::NewGuid().ToString('N') + '.bak'
    try {
        $stream = New-Object System.IO.FileStream($temporary, [System.IO.FileMode]::CreateNew, [System.IO.FileAccess]::Write, [System.IO.FileShare]::None)
        try { $stream.Write($bytes, 0, $bytes.Length); $stream.Flush($true) }
        finally { $stream.Dispose() }
        [System.IO.File]::Replace($temporary, $Path, $backup)
    } finally {
        if ([System.IO.File]::Exists($temporary)) { [System.IO.File]::Delete($temporary) }
    }
}
function Test-IdArrayEqual([UInt32[]]$Left, [UInt32[]]$Right) {
    if ($null -eq $Left -or $null -eq $Right -or $Left.Length -ne $Right.Length) { return $false }
    $a = [UInt32[]]$Left.Clone()
    $b = [UInt32[]]$Right.Clone()
    [Array]::Sort($a)
    [Array]::Sort($b)
    for ($i = 0; $i -lt $a.Length; $i++) { if ($a[$i] -ne $b[$i]) { return $false } }
    return $true
}
function Test-CpuSetMaskBit([UInt64]$Mask, [int]$BitIndex) {
    if ($BitIndex -lt 0 -or $BitIndex -ge 64) { return $false }
    return (($Mask -band ([UInt64]1 -shl $BitIndex)) -ne [UInt64]0)
}
function Get-EligibleCpuSetIds([object[]]$CpuSetRows, [UInt64]$ProcessMask, [UInt16]$Group, [UInt64]$TargetCoreMask) {
    $ids = New-Object System.Collections.Generic.List[UInt32]
    $seen = @{}
    foreach ($row in $CpuSetRows) {
        if ($null -eq $row) { throw 'CPU Set enumeration contains a null row.' }
        $lp = [int]$row.LogicalProcessorIndex
        if ([uint16]$row.Group -ne $Group) { continue }
        if (-not (Test-CpuSetMaskBit $ProcessMask $lp)) { continue }
        if ([bool]$row.Allocated -and -not [bool]$row.AllocatedToTargetProcess) { continue }
        if (Test-CpuSetMaskBit $TargetCoreMask $lp) { continue }
        $id = [uint32]$row.Id
        if (-not $seen.ContainsKey([string]$id)) {
            $seen[[string]$id] = $true
            $ids.Add($id)
        }
    }
    $result = [UInt32[]]$ids.ToArray()
    [Array]::Sort($result)
    return ,$result
}
function New-DefaultCpuSetProposal([UInt32[]]$OriginalIds, [UInt32[]]$EligibleIds, [UInt32[]]$KnownIds) {
    [UInt32[]]$original = [UInt32[]]@()
    if ($null -ne $OriginalIds) { $original = [UInt32[]]$OriginalIds.Clone() }
    $known = @{}
    foreach ($id in $KnownIds) { $known[[string][uint32]$id] = $true }
    $eligible = @{}
    foreach ($id in $EligibleIds) { $eligible[[string][uint32]$id] = $true }
    $unknown = New-Object System.Collections.Generic.List[UInt32]
    $proposal = New-Object System.Collections.Generic.List[UInt32]
    $seenProposal = @{}
    foreach ($id in $original) {
        if (-not $known.ContainsKey([string]$id)) {
            $unknown.Add([uint32]$id)
            continue
        }
        if ($eligible.ContainsKey([string]$id) -and -not $seenProposal.ContainsKey([string]$id)) {
            $seenProposal[[string]$id] = $true
            $proposal.Add([uint32]$id)
        }
    }
    if ($original.Length -eq 0) {
        foreach ($id in $EligibleIds) {
            if (-not $seenProposal.ContainsKey([string]$id)) {
                $seenProposal[[string]$id] = $true
                $proposal.Add([uint32]$id)
            }
        }
    }
    $proposed = [UInt32[]]$proposal.ToArray()
    [Array]::Sort($proposed)
    $eligibleSorted = [UInt32[]]$EligibleIds.Clone()
    [Array]::Sort($eligibleSorted)
    $unknownIds = [UInt32[]]$unknown.ToArray()
    [Array]::Sort($unknownIds)
    $reason = if ($unknownIds.Length -gt 0) { 'Original default CPU Set IDs are absent from the current system list.' } elseif ($proposed.Length -eq 0) { 'Intersecting the original defaults with the eligible set produced an empty proposal.' } else { $null }
    return [pscustomobject]@{
        valid=($unknownIds.Length -eq 0 -and $proposed.Length -gt 0)
        originalIds=$original
        eligibleIds=$eligibleSorted
        proposedIds=$proposed
        unknownDefaultIds=$unknownIds
        reason=$reason
    }
}
function Invoke-GuardedCpuSetSetter([UInt32[]]$Ids, [scriptblock]$Setter) {
    if ($null -eq $Ids -or $Ids.Length -eq 0) {
        return [pscustomobject]@{attempted=$false;result=$null;reason='EMPTY_CPU_SET_LIST'}
    }
    $result = & $Setter -Ids ([UInt32[]]$Ids)
    return [pscustomobject]@{attempted=$true;result=$result;reason=$null}
}
function Get-CpuSetRecoveryDecision([bool]$ReadSucceeded, [UInt32[]]$CurrentIds, [UInt32[]]$OriginalIds, [UInt32[]]$AppliedIds) {
    if (-not $ReadSucceeded -or $null -eq $CurrentIds) { return [pscustomobject]@{action='READ_UNKNOWN';reason='Current default CPU Sets could not be read.'} }
    if (Test-IdArrayEqual $CurrentIds $OriginalIds) { return [pscustomobject]@{action='ALREADY_ORIGINAL';reason=$null} }
    if (Test-IdArrayEqual $CurrentIds $AppliedIds) { return [pscustomobject]@{action='RESTORE_ONCE';reason=$null} }
    return [pscustomobject]@{action='EXTERNAL_CONFLICT';reason='Current default CPU Sets match neither the recorded original nor the applied set.'}
}
function Invoke-CpuSetRecovery([UInt32[]]$OriginalIds, [UInt32[]]$AppliedIds, [scriptblock]$ReadCurrent, [scriptblock]$WriteOriginal, [bool]$AllowRestore=$true) {
    $before = $null
    try { $before = & $ReadCurrent } catch { $before = $null }
    $idsProperty = if ($null -ne $before) { $before.PSObject.Properties['ids'] } else { $null }
    $readSucceeded = $null -ne $before -and [bool]$before.succeeded -and $null -ne $idsProperty -and $idsProperty.Value -is [Array]
    [UInt32[]]$current = [UInt32[]]@()
    if ($readSucceeded) { $current = [UInt32[]]$idsProperty.Value }
    $readError = if ($null -ne $before -and $before.PSObject.Properties['win32Error']) { [int]$before.win32Error } else { 0 }
    $decision = Get-CpuSetRecoveryDecision $readSucceeded $current $OriginalIds $AppliedIds
    $result = [ordered]@{
        decision=$decision.action
        action=$decision.action
        readSucceeded=[bool]$readSucceeded
        currentBeforeIds=$null
        initialReadWin32Error=$readError
        writeAttempted=$false
        writeSucceeded=$false
        writeWin32Error=0
        readBackSucceeded=$false
        readBackIds=$null
        readBackWin32Error=0
        confirmedOriginal=$false
        error=$null
    }
    if ($readSucceeded) { $result.currentBeforeIds = [UInt32[]]$current }
    if ($decision.action -eq 'READ_UNKNOWN') { return [pscustomobject]$result }
    if ($decision.action -eq 'ALREADY_ORIGINAL') {
        $result.readBackSucceeded = $true
        $result.readBackIds = [UInt32[]]$current
        $result.confirmedOriginal = $true
        return [pscustomobject]$result
    }
    if ($decision.action -eq 'EXTERNAL_CONFLICT') { return [pscustomobject]$result }
    if (-not $AllowRestore) {
        $result.action = 'CONFIRM_ONLY_MISMATCH'
        $result.error = 'This receipt state permits readback confirmation only; no setter was called.'
        return [pscustomobject]$result
    }
    $result.writeAttempted = $true
    $write = $null
    try { $write = & $WriteOriginal -Ids ([UInt32[]]$OriginalIds) } catch { $result.error = $_.Exception.Message }
    if ($null -ne $write) {
        $result.writeSucceeded = [bool]$write.succeeded
        $result.writeWin32Error = if ($write.PSObject.Properties['win32Error']) { [int]$write.win32Error } else { 0 }
    }
    $after = $null
    try { $after = & $ReadCurrent } catch { $after = $null }
    $afterIdsProperty = if ($null -ne $after) { $after.PSObject.Properties['ids'] } else { $null }
    $afterSucceeded = $null -ne $after -and [bool]$after.succeeded -and $null -ne $afterIdsProperty -and $afterIdsProperty.Value -is [Array]
    $result.readBackSucceeded = [bool]$afterSucceeded
    $result.readBackWin32Error = if ($null -ne $after -and $after.PSObject.Properties['win32Error']) { [int]$after.win32Error } else { 0 }
    if ($afterSucceeded) {
        $result.readBackIds = [UInt32[]]$afterIdsProperty.Value
        $result.confirmedOriginal = Test-IdArrayEqual ([UInt32[]]$afterIdsProperty.Value) $OriginalIds
    }
    if (-not $result.confirmedOriginal -and [string]::IsNullOrEmpty([string]$result.error)) {
        $result.error = 'Original default CPU Sets were not confirmed after the single restore attempt.'
    }
    return [pscustomobject]$result
}
function Test-CpuSetRestoreReceipt($ReceiptObject) {
    $errors = New-Object System.Collections.Generic.List[string]
    if ($null -eq $ReceiptObject) { return [pscustomobject]@{valid=$false;errors=@('Receipt is null.');stateClass='REJECT';originalIds=$null;appliedIds=$null} }
    if ($ReceiptObject.schemaVersion -ne 1) { $errors.Add('Receipt schemaVersion must be 1.') }
    $state = [string]$ReceiptObject.state
    $recoverableStates = @('APPLIED','PREPARED','APPLY_READBACK_FAILURE_ROLLBACK_UNCONFIRMED','FINAL_RECEIPT_FAILURE_ROLLBACK_UNCONFIRMED','RESTORE_SET_READBACK_FAILED','RESTORE_SET_FAILED','RESTORE_READ_UNKNOWN','RESTORE_EXTERNAL_CONFLICT')
    $confirmOnlyStates = @('RESTORED','ROLLED_BACK_AFTER_APPLY_READBACK_FAILURE','ROLLED_BACK_AFTER_FINAL_RECEIPT_FAILURE')
    $stateClass = if ($recoverableStates -contains $state) { 'RECOVERABLE' } elseif ($confirmOnlyStates -contains $state) { 'CONFIRM_ONLY' } else { 'REJECT' }
    if ($stateClass -eq 'REJECT') { $errors.Add("Receipt state '$state' is not an allowed recovery state.") }
    $timestampName = switch ($state) {
        'PREPARED' { 'preparedUtc' }
        'APPLIED' { 'appliedUtc' }
        'RESTORED' { 'restoredUtc' }
        'APPLY_READBACK_FAILURE_ROLLBACK_UNCONFIRMED' { 'finishedUtc' }
        'FINAL_RECEIPT_FAILURE_ROLLBACK_UNCONFIRMED' { 'finishedUtc' }
        'ROLLED_BACK_AFTER_APPLY_READBACK_FAILURE' { 'finishedUtc' }
        'ROLLED_BACK_AFTER_FINAL_RECEIPT_FAILURE' { 'finishedUtc' }
        default { 'lastRestoreAttemptUtc' }
    }
    $timestampProperty = $ReceiptObject.PSObject.Properties[$timestampName]
    $timestampValue = if ($null -ne $timestampProperty) { [string]$timestampProperty.Value } else { '' }
    $timestampParsed = [DateTime]::MinValue
    if ([string]::IsNullOrWhiteSpace($timestampValue) -or -not [DateTime]::TryParse($timestampValue, [ref]$timestampParsed)) {
        $errors.Add("Receipt state '$state' requires a valid $timestampName; editing state alone cannot authorize recovery.")
    }
    $identityProperty = $ReceiptObject.PSObject.Properties['identity']
    $identity = if ($null -ne $identityProperty) { $identityProperty.Value } else { $null }
    if ($null -eq $identity) { $errors.Add('Receipt identity is missing.') }
    else {
        $pidValue = 0L
        $creationValue = [UInt64]0
        if (-not [Int64]::TryParse([string]$identity.pid, [ref]$pidValue) -or $pidValue -le 0 -or $pidValue -gt [UInt32]::MaxValue) { $errors.Add('Receipt PID is invalid.') }
        if (-not [UInt64]::TryParse([string]$identity.creationTimeFileTime, [ref]$creationValue) -or $creationValue -eq 0) { $errors.Add('Receipt creation FILETIME is invalid.') }
        if ([string]$identity.imagePath -ine $script:ExpectedImagePath -or [string]$identity.imageSha256 -cne $script:ExpectedImageSha256) { $errors.Add('Receipt image path/hash does not match the tool identity.') }
    }
    $parsedArrays = @{}
    foreach ($name in @('originalDefaultCpuSetIds','appliedDefaultCpuSetIds')) {
        $property = $ReceiptObject.PSObject.Properties[$name]
        if ($null -eq $property -or $null -eq $property.Value -or $property.Value -isnot [Array]) {
            $errors.Add("Receipt $name must be a numeric array.")
            continue
        }
        $values = New-Object System.Collections.Generic.List[UInt32]
        $seen = @{}
        foreach ($value in $property.Value) {
            $parsed = [UInt32]0
            if ($value -is [bool] -or $value -is [string] -or -not [UInt32]::TryParse([string]$value, [ref]$parsed)) {
                $errors.Add("Receipt $name contains a non-UInt32 ID.")
                continue
            }
            if ($seen.ContainsKey([string]$parsed)) { $errors.Add("Receipt $name contains duplicate ID $parsed."); continue }
            $seen[[string]$parsed] = $true
            $values.Add($parsed)
        }
        $parsedArrays[$name] = [UInt32[]]$values.ToArray()
    }
    if ($parsedArrays.ContainsKey('appliedDefaultCpuSetIds') -and $parsedArrays['appliedDefaultCpuSetIds'].Length -eq 0) { $errors.Add('Receipt appliedDefaultCpuSetIds must be non-empty.') }
    $originalResult = $null
    $appliedResult = $null
    if ($parsedArrays.ContainsKey('originalDefaultCpuSetIds')) { $originalResult = [UInt32[]]$parsedArrays['originalDefaultCpuSetIds'] }
    if ($parsedArrays.ContainsKey('appliedDefaultCpuSetIds')) { $appliedResult = [UInt32[]]$parsedArrays['appliedDefaultCpuSetIds'] }
    return [pscustomobject]@{
        valid=($errors.Count -eq 0)
        errors=@($errors.ToArray())
        stateClass=$stateClass
        originalIds=$originalResult
        appliedIds=$appliedResult
    }
}
function Get-CpuSetRestoreMode([string]$State, [bool]$IdentityMatches) {
    if (-not $IdentityMatches) { return 'IDENTITY_MISMATCH' }
    $recoverableStates = @('APPLIED','PREPARED','APPLY_READBACK_FAILURE_ROLLBACK_UNCONFIRMED','FINAL_RECEIPT_FAILURE_ROLLBACK_UNCONFIRMED','RESTORE_SET_READBACK_FAILED','RESTORE_SET_FAILED','RESTORE_READ_UNKNOWN','RESTORE_EXTERNAL_CONFLICT')
    $confirmOnlyStates = @('RESTORED','ROLLED_BACK_AFTER_APPLY_READBACK_FAILURE','ROLLED_BACK_AFTER_FINAL_RECEIPT_FAILURE')
    if ($recoverableStates -contains $State) { return 'RECOVERABLE' }
    if ($confirmOnlyStates -contains $State) { return 'CONFIRM_ONLY' }
    return 'REJECT_STATE'
}
function Test-SelfTestOrdinaryBuckets($Probe) {
    $results = [ordered]@{}
    foreach ($name in @('CallbackNormalBefore','CallbackNormalAfter','ObserverNormal')) {
        $counter = $Probe.$name
        if ($null -eq $counter) {
            $results[$name] = [ordered]@{samples=0;onTargetCore=0;pass=$false;reason='MISSING_BUCKET'}
            continue
        }
        $samples = [long]$counter.Samples
        $onTarget = [long]$counter.OnTargetCore
        $pass = $samples -ge 100 -and $onTarget -ge 0 -and $onTarget -le $samples -and ($onTarget * 20 -le $samples)
        $reason = if ($samples -lt 100) { 'INSUFFICIENT_SAMPLES' } elseif ($onTarget -lt 0 -or $onTarget -gt $samples) { 'INVALID_COUNTS' } elseif (-not $pass) { 'TARGET_SAMPLE_LIMIT_EXCEEDED' } else { $null }
        $results[$name] = [ordered]@{samples=$samples;onTargetCore=$onTarget;pass=$pass;reason=$reason}
    }
    $passAll = $true
    foreach ($name in $results.Keys) { if (-not $results[$name].pass) { $passAll = $false } }
    return [pscustomobject]@{pass=$passAll;buckets=$results}
}
function Assert-FreshOutput([string]$Path, [string]$Label) {
    if (-not [System.IO.Path]::IsPathRooted($Path)) { throw "$Label must be an absolute path." }
    $full = [System.IO.Path]::GetFullPath($Path)
    $parent = [System.IO.Path]::GetDirectoryName($full)
    if (-not [System.IO.Directory]::Exists($parent)) { throw "$Label parent directory must already exist: $parent" }
    if ([System.IO.File]::Exists($full) -or [System.IO.Directory]::Exists($full)) { throw ("Refusing to overwrite " + $Label + ": " + $full) }
    return $full
}
function Assert-ExistingInput([string]$Path, [string]$Label) {
    if ([string]::IsNullOrWhiteSpace($Path) -or -not [System.IO.Path]::IsPathRooted($Path)) { throw "$Label must be an explicit absolute path." }
    $full = [System.IO.Path]::GetFullPath($Path)
    if (-not [System.IO.File]::Exists($full)) { throw "$Label does not exist: $full" }
    return $full
}
function Get-ErrorText([int]$Code) {
    if ($Code -eq 0) { return 'no Win32 error reported' }
    $exception = New-Object System.ComponentModel.Win32Exception -ArgumentList $Code
    return $exception.Message + " (Win32=$Code)"
}
function Get-ProcessSelection([uint32]$RequestedPid, [string]$InputReportPath) {
    if ($RequestedPid -ne 0) { return $RequestedPid }
    if (-not [string]::IsNullOrWhiteSpace($InputReportPath)) {
        $input = Get-Content -LiteralPath $InputReportPath -Raw -Encoding UTF8 | ConvertFrom-Json
        if ($null -eq $input.process -or [uint32]$input.process.pid -eq 0) { throw 'Input report has no process PID.' }
        return [uint32]$input.process.pid
    }
    $games = @(Get-Process -Name 'BF2' -ErrorAction SilentlyContinue)
    if ($games.Count -ne 1) { throw "Expected exactly one BF2.exe process, found $($games.Count). Supply TargetPid or a current Inspect report." }
    return [uint32]$games[0].Id
}
function Read-ProcessSnapshot([uint32]$PidValue) {
    $snapshot = [ordered]@{
        status = 'INSPECT_FAILED'
        capturedUtc = [DateTime]::UtcNow.ToString('o')
        process = [ordered]@{ pid = [long]$PidValue }
        topology = $null
        cpuSets = @()
        originalDefaultCpuSetIds = @()
        target = $null
        eligibleDefaultCpuSetIds = @()
        proposedDefaultCpuSetIds = @()
        selectedCpuSetThreadCount = 0
        selectedCpuSetThreadIds = @()
        threadCpuSetQueryFailures = @()
        issues = @()
    }
    $issues = New-Object System.Collections.Generic.List[string]
    $queryHandle = [IntPtr]::Zero
    $affinityHandle = [IntPtr]::Zero
    $memoryHandle = [IntPtr]::Zero
    $processObject = $null
    try {
        $processObject = [System.Diagnostics.Process]::GetProcessById([int]$PidValue)
        if ($processObject.ProcessName -ine 'BF2') { $issues.Add("PID $PidValue is $($processObject.ProcessName), not BF2.exe.") }
        $queryHandle = [Bf2CpuSetNative]::OpenProcess([uint32]0x1000, $false, $PidValue)
        if ($queryHandle -eq [IntPtr]::Zero) {
            $errorCode = [Runtime.InteropServices.Marshal]::GetLastWin32Error()
            $issues.Add('OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION): ' + (Get-ErrorText $errorCode))
            return [pscustomobject]@{ snapshot=$snapshot; issues=@($issues.ToArray()) }
        }
        $creation = New-Object -TypeName 'Bf2CpuSetNative+NativeFileTime'
        $exit = New-Object -TypeName 'Bf2CpuSetNative+NativeFileTime'
        $kernel = New-Object -TypeName 'Bf2CpuSetNative+NativeFileTime'
        $user = New-Object -TypeName 'Bf2CpuSetNative+NativeFileTime'
        if (-not [Bf2CpuSetNative]::GetProcessTimes($queryHandle, [ref]$creation, [ref]$exit, [ref]$kernel, [ref]$user)) {
            $issues.Add('GetProcessTimes: ' + (Get-ErrorText ([Runtime.InteropServices.Marshal]::GetLastWin32Error())))
        }
        $imageBuffer = New-Object System.Text.StringBuilder 32768
        [uint32]$imageCapacity = $imageBuffer.Capacity
        $imagePath = $null
        if ([Bf2CpuSetNative]::QueryFullProcessImageName($queryHandle, 0, $imageBuffer, [ref]$imageCapacity)) {
            $imagePath = Normalize-ImagePath $imageBuffer.ToString()
        } else {
            $issues.Add('QueryFullProcessImageName: ' + (Get-ErrorText ([Runtime.InteropServices.Marshal]::GetLastWin32Error())))
        }
        $imageHash = $null
        if ($imagePath -and [System.IO.File]::Exists($imagePath)) {
            $imageHash = Get-Sha256Hex $imagePath
        } else {
            $issues.Add('Process image path is unavailable or is not a readable file.')
        }
        $snapshot.process = [ordered]@{
            pid = [long]$PidValue
            processName = $processObject.ProcessName
            creationTimeFileTime = [Bf2CpuSetNative]::FileTimeValue($creation).ToString()
            imagePath = $imagePath
            imageSha256 = $imageHash
        }
        if ($imagePath -and $imagePath -ine $script:ExpectedImagePath) { $issues.Add("Image path mismatch: observed '$imagePath', expected '$($script:ExpectedImagePath)'.") }
        if ($imageHash -and $imageHash -cne $script:ExpectedImageSha256) { $issues.Add("Image SHA-256 mismatch: observed $imageHash, expected $($script:ExpectedImageSha256).") }

        $defaultsError = 0
        $defaults = [Bf2CpuSetNative]::ReadProcessDefaults($queryHandle, [ref]$defaultsError)
        if ($null -eq $defaults -and $defaultsError -eq 0) { $defaults = [UInt32[]]@() }
        if ($null -eq $defaults) { $issues.Add('GetProcessDefaultCpuSets: ' + (Get-ErrorText $defaultsError)) }
        else { $snapshot.originalDefaultCpuSetIds = @($defaults | ForEach-Object { [uint32]$_ }) }
        $cpuSetError = 0
        $cpuSetRows = [Bf2CpuSetNative]::ReadSystemCpuSets($queryHandle, [ref]$cpuSetError)
        if ($null -eq $cpuSetRows) { $issues.Add('GetSystemCpuSetInformation: ' + (Get-ErrorText $cpuSetError)) }
        else {
            $snapshot.cpuSets = @($cpuSetRows | ForEach-Object {
                [ordered]@{
                    id=[uint32]$_.Id; group=[int]$_.Group; logicalProcessorIndex=[int]$_.LogicalProcessorIndex;
                    coreIndex=[int]$_.CoreIndex; efficiencyClass=[int]$_.EfficiencyClass; flags=('0x{0:X2}' -f $_.Flags);
                    parked=[bool]$_.Parked; allocated=[bool]$_.Allocated; allocatedToTargetProcess=[bool]$_.AllocatedToTargetProcess; realTime=[bool]$_.RealTime
                }
            })
        }

        [UIntPtr]$processMask = [UIntPtr]::Zero
        [UIntPtr]$systemMask = [UIntPtr]::Zero
        if ([Bf2CpuSetNative]::GetProcessAffinityMask($queryHandle, [ref]$processMask, [ref]$systemMask)) {
            $groupError = 0
            $groups = [Bf2CpuSetNative]::ReadProcessGroups($queryHandle, [ref]$groupError)
            $snapshot.process.hardAffinity = [ordered]@{
                processMask=(Format-HexMask $processMask.ToUInt64())
                systemMask=(Format-HexMask $systemMask.ToUInt64())
                groups=@($groups | ForEach-Object { [int]$_ })
            }
            if ($null -eq $groups) { $issues.Add('GetProcessGroupAffinity: ' + (Get-ErrorText $groupError)) }
            elseif ($groups.Length -ne 1) { $issues.Add('Multi-group process hard affinity is outside this tool mode; no group was guessed.') }
        } else {
            $issues.Add('GetProcessAffinityMask: ' + (Get-ErrorText ([Runtime.InteropServices.Marshal]::GetLastWin32Error())))
        }

        $coreError = 0
        $coreRows = [Bf2CpuSetNative]::ReadPhysicalCores([ref]$coreError)
        if ($null -eq $coreRows) { $issues.Add('GetLogicalProcessorInformationEx(RelationProcessorCore): ' + (Get-ErrorText $coreError)) }
        else {
            $snapshot.topology = [ordered]@{
                hostBitness=([IntPtr]::Size * 8)
                processorGroupCount=[int][Bf2CpuSetNative]::GetActiveProcessorGroupCount()
                activeLogicalProcessorCount=[int][Bf2CpuSetNative]::GetActiveProcessorCount([uint16]65535)
                physicalCoreCount=$coreRows.Length
                physicalCores=@($coreRows | ForEach-Object { [ordered]@{group=[int]$_.Group;logicalMask=(Format-HexMask $_.Mask)} })
            }
        }

        $memoryError = 0
        $memoryHandle = [Bf2CpuSetNative]::OpenProcessWithError([uint32]0x1010, $PidValue, [ref]$memoryError)
        $moduleBase = $null
        try {
            $module = $processObject.MainModule
            if ($module) {
                $moduleBase = [UInt64]$module.BaseAddress.ToInt64()
                $snapshot.process.loadedMainModulePath = Normalize-ImagePath $module.FileName
                $snapshot.process.loadedMainModuleBase = Format-HexMask $moduleBase
                $snapshot.process.loadedMainModuleBaseSource = 'PROCESS_MAINMODULE'
                if ($imagePath -and (Normalize-ImagePath $module.FileName) -ine $imagePath) {
                    $issues.Add('Loaded main module path differs from QueryFullProcessImageName.')
                }
            }
        } catch { $snapshot.process.mainModuleQueryError = $_.Exception.Message }
        if ($null -eq $moduleBase -and $imageHash -ceq $script:ExpectedImageSha256 -and $imagePath -ieq $script:ExpectedImagePath) {
            if ([System.IO.File]::Exists($script:StaticTargetEvidencePath) -and
                (Get-Sha256Hex $script:StaticTargetEvidencePath) -ceq $script:StaticTargetEvidenceSha256) {
                $moduleBase = $script:ExpectedImageBase
                $snapshot.process.loadedMainModuleBase = Format-HexMask $moduleBase
                $snapshot.process.loadedMainModuleBaseSource = 'HASH_BOUND_PREFERRED_BASE_PROBED_AGAINST_LOADED_CALLSITE'
            } else {
                $issues.Add('Main module base was unavailable and the hash-bound current-image disassembly receipt did not verify.')
            }
        } elseif ($null -eq $moduleBase) {
            $issues.Add('Main module base was unavailable and the image did not match the current-image receipt.')
        }
        $target = [ordered]@{
            expectedMaskRva=(Format-HexMask $script:TargetMaskRva)
            expectedMask=(Format-HexMask $script:ExpectedTargetMask)
            callsiteRva=(Format-HexMask $script:ExpectedCallsiteRva)
            expectedCallsiteBytes=$script:ExpectedCallsiteBytes
            callsiteBytes=$null
            configuredMask=$null
            group=$null
            logicalProcessorIndex=$null
            targetCoreMask=$null
            targetCoreCpuSetIds=@()
            moduleBaseSource=$snapshot.process.loadedMainModuleBaseSource
            status='NOT_READ'
        }
        if ($memoryHandle -eq [IntPtr]::Zero) {
            $issues.Add('OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|PROCESS_VM_READ) for exact loaded patch-target check: ' + (Get-ErrorText $memoryError))
        } elseif ($null -ne $moduleBase -and $imageHash -ceq $script:ExpectedImageSha256 -and $imagePath -ieq $script:ExpectedImagePath) {
            $readError = 0
            $callBytes = [Bf2CpuSetNative]::ReadRemote($memoryHandle, [Int64]($moduleBase + $script:ExpectedCallsiteRva), 5, [ref]$readError)
            if ($null -eq $callBytes) {
                $issues.Add('ReadProcessMemory callsite: ' + (Get-ErrorText $readError))
            } else {
                $callText = ([BitConverter]::ToString($callBytes)).Replace('-', ' ')
                $target.callsiteBytes = $callText
                if ($callText -cne $script:ExpectedCallsiteBytes) { $issues.Add("Loaded callsite bytes differ: observed '$callText'.") }
            }
            $targetBytes = [Bf2CpuSetNative]::ReadRemote($memoryHandle, [Int64]($moduleBase + $script:TargetMaskRva), 4, [ref]$readError)
            if ($null -eq $targetBytes) {
                $issues.Add('ReadProcessMemory target mask: ' + (Get-ErrorText $readError))
            } else {
                $targetMask = [UInt64][BitConverter]::ToUInt32($targetBytes, 0)
                $target.configuredMask = Format-HexMask $targetMask
                if (-not [Bf2CpuSetNative]::IsSingleBit($targetMask)) {
                    $issues.Add('Loaded target mask is not exactly one logical-processor bit.')
                } elseif ($targetMask -ne $script:ExpectedTargetMask) {
                    $issues.Add("Loaded target mask mismatch: observed $(Format-HexMask $targetMask), expected $(Format-HexMask $script:ExpectedTargetMask).")
                } else {
                    $groups = @($snapshot.process.hardAffinity.groups)
                    if ($groups.Count -ne 1) {
                        $issues.Add('Cannot bind target mask to a unique process group.')
                    } else {
                        $targetGroup = [uint16]$groups[0]
                        $targetBit = [Bf2CpuSetNative]::BitIndex($targetMask)
                        $target.group = [int]$targetGroup
                        $target.logicalProcessorIndex = $targetBit
                        $processMaskValue = Convert-HexMask $snapshot.process.hardAffinity.processMask
                        if (-not [Bf2CpuSetNative]::HasBit($processMaskValue, $targetBit)) {
                            $issues.Add('Process hard affinity does not include the verified patch target.')
                        }
                        $matchingCores = @($coreRows | Where-Object { $_.Group -eq $targetGroup -and [Bf2CpuSetNative]::HasBit($_.Mask, $targetBit) })
                        if ($matchingCores.Count -ne 1) {
                            $issues.Add("Target LP maps to $($matchingCores.Count) physical-core relations; expected exactly one.")
                        } else {
                            $targetCoreMask = [UInt64]$matchingCores[0].Mask
                            $target.targetCoreMask = Format-HexMask $targetCoreMask
                            $targetCoreIds = @($cpuSetRows | Where-Object {
                                $_.Group -eq $targetGroup -and [Bf2CpuSetNative]::HasBit($targetCoreMask, [int]$_.LogicalProcessorIndex)
                            } | ForEach-Object { [uint32]$_.Id })
                            $target.targetCoreCpuSetIds = $targetCoreIds
                            if ($targetCoreIds.Count -eq 0) { $issues.Add('No CPU Set IDs map to the target physical core.') }
                        }
                        $target.status = if ($issues.Count -eq 0) { 'MATCHED' } else { 'CHECKS_PENDING_OR_FAILED' }
                    }
                }
            }
        } else {
            $issues.Add('Loaded target address was not read because image path/hash did not match the authorized current-image receipt.')
        }
        $snapshot.target = $target

        try {
            $threads = @($processObject.Threads)
            $threadIdsWithSets = New-Object System.Collections.Generic.List[object]
            $threadFailures = New-Object System.Collections.Generic.List[object]
            $threadRows = New-Object System.Collections.Generic.List[object]
            foreach ($threadObject in $threads) {
                $tid = [uint32]$threadObject.Id
                $threadHandle = [Bf2CpuSetNative]::OpenThread([uint32]0x0800, $false, $tid)
                if ($threadHandle -eq [IntPtr]::Zero) {
                    $threadFailures.Add([ordered]@{tid=[long]$tid;status='OPEN_THREAD_FAILED';win32Error=[Runtime.InteropServices.Marshal]::GetLastWin32Error()})
                    $threadRows.Add([ordered]@{tid=[long]$tid;hardAffinity=$null;selectedCpuSetIds=$null;selectedCpuSetQuery='FAILED'})
                    continue
                }
                try {
                    $threadRow = [ordered]@{tid=[long]$tid;hardAffinity=$null;selectedCpuSetIds=$null;selectedCpuSetQuery='UNKNOWN'}
                    $threadAffinity = New-Object -TypeName 'Bf2CpuSetNative+GroupAffinity'
                    if ([Bf2CpuSetNative]::GetThreadGroupAffinity($threadHandle, [ref]$threadAffinity)) {
                        $threadRow.hardAffinity = [ordered]@{group=[int]$threadAffinity.Group;mask=(Format-HexMask $threadAffinity.Mask.ToUInt64())}
                    } else {
                        $threadRow.hardAffinityError = [Runtime.InteropServices.Marshal]::GetLastWin32Error()
                    }
                    $setError = 0
                    $selected = [Bf2CpuSetNative]::ReadThreadSelectedCpuSets($threadHandle, [ref]$setError)
                    if ($null -eq $selected -and $setError -eq 0) { $selected = [UInt32[]]@() }
                    if ($null -eq $selected) {
                        $threadRow.selectedCpuSetQuery = 'FAILED'
                        $threadRow.selectedCpuSetError = $setError
                        $threadFailures.Add([ordered]@{tid=[long]$tid;status='GET_THREAD_SELECTED_CPU_SETS_FAILED';win32Error=$setError})
                    } else {
                        $threadRow.selectedCpuSetQuery = 'CAPTURED'
                        $threadRow.selectedCpuSetIds = @($selected | ForEach-Object { [uint32]$_ })
                        if ($selected.Length -gt 0) { $threadIdsWithSets.Add([long]$tid) }
                    }
                    $threadRows.Add($threadRow)
                } finally { [Bf2CpuSetNative]::CloseHandle($threadHandle) | Out-Null }
            }
            $snapshot.process.threadCount = $threads.Count
            $snapshot.process.threads = @($threadRows.ToArray())
            $snapshot.selectedCpuSetThreadCount = $threadIdsWithSets.Count
            $snapshot.selectedCpuSetThreadIds = @($threadIdsWithSets.ToArray())
            $snapshot.threadCpuSetQueryFailures = @($threadFailures.ToArray())
        } catch {
            $issues.Add('Thread snapshot failed: ' + $_.Exception.Message)
        }

        if ($snapshot.process.hardAffinity -and $snapshot.process.hardAffinity.groups.Count -eq 1 -and
            $snapshot.target -and $snapshot.target.targetCoreMask -and $null -ne $defaults -and $null -ne $cpuSetRows) {
            $group = [uint16]$snapshot.process.hardAffinity.groups[0]
            $hardMask = Convert-HexMask $snapshot.process.hardAffinity.processMask
            $targetCoreMask = Convert-HexMask $snapshot.target.targetCoreMask
            $eligible = Get-EligibleCpuSetIds -CpuSetRows $cpuSetRows -ProcessMask $hardMask -Group $group -TargetCoreMask $targetCoreMask
            $snapshot.eligibleDefaultCpuSetIds = $eligible
            $knownIds = [UInt32[]]@($cpuSetRows | ForEach-Object { [uint32]$_.Id })
            $proposal = New-DefaultCpuSetProposal -OriginalIds ([UInt32[]]$defaults) -EligibleIds ([UInt32[]]$eligible) -KnownIds $knownIds
            if ($proposal.unknownDefaultIds.Length -gt 0) {
                foreach ($id in $proposal.unknownDefaultIds) { $issues.Add("Original default CPU Set ID $id is absent from the current system CPU Set list.") }
            }
            if (-not $proposal.valid) { $issues.Add([string]$proposal.reason) }
            $snapshot.proposedDefaultCpuSetIds = if ($proposal.valid) { @($proposal.proposedIds) } else { @() }
            $snapshot.defaultAlreadyAvoidsTarget = $proposal.valid -and (Test-IdArrayEqual ([UInt32[]]$defaults) ([UInt32[]]$proposal.proposedIds))
        } else {
            $issues.Add('Cannot derive a safe CPU Set proposal because process mask, target core, defaults, or CPU Set IDs are unavailable.')
        }
        $snapshot.issues = @($issues.ToArray())
        if ($issues.Count -eq 0) {
            $snapshot.status = if ($snapshot.defaultAlreadyAvoidsTarget) { 'INSPECT_PASS_ALREADY_AVOIDING' } else { 'INSPECT_PASS' }
            $snapshot.target.status = 'MATCHED'
        }
        return [pscustomobject]@{ snapshot=$snapshot; issues=@($issues.ToArray()) }
    } catch {
        $issues.Add($_.Exception.Message)
        $snapshot.issues = @($issues.ToArray())
        return [pscustomobject]@{ snapshot=$snapshot; issues=@($issues.ToArray()) }
    } finally {
        if ($memoryHandle -ne [IntPtr]::Zero) { [Bf2CpuSetNative]::CloseHandle($memoryHandle) | Out-Null }
        if ($affinityHandle -ne [IntPtr]::Zero) { [Bf2CpuSetNative]::CloseHandle($affinityHandle) | Out-Null }
        if ($queryHandle -ne [IntPtr]::Zero) { [Bf2CpuSetNative]::CloseHandle($queryHandle) | Out-Null }
        if ($processObject) { $processObject.Dispose() }
    }
}

function Get-TargetCoreForSelfTest([UInt16]$TargetGroup, [UInt64]$TargetMask) {
    $errorCode = 0
    $cores = [Bf2CpuSetNative]::ReadPhysicalCores([ref]$errorCode)
    if ($null -eq $cores) { throw 'Cannot read physical-core topology: ' + (Get-ErrorText $errorCode) }
    $bit = [Bf2CpuSetNative]::BitIndex($TargetMask)
    if ($bit -lt 0) { throw 'SelfTest target mask is not a single bit.' }
    $matches = @($cores | Where-Object { $_.Group -eq $TargetGroup -and [Bf2CpuSetNative]::HasBit($_.Mask, $bit) })
    if ($matches.Count -ne 1) { throw "SelfTest target maps to $($matches.Count) physical-core relations." }
    return [pscustomobject]@{ bit=$bit; coreMask=[UInt64]$matches[0].Mask }
}
function Get-SelfTestProposal([IntPtr]$Process, [UInt64]$ProcessMask, [UInt16]$Group, [UInt64]$TargetCoreMask) {
    $defaultError = 0
    $defaults = [Bf2CpuSetNative]::ReadProcessDefaults($Process, [ref]$defaultError)
    if ($null -eq $defaults -and $defaultError -eq 0) { $defaults = [UInt32[]]@() }
    if ($null -eq $defaults) { throw 'SelfTest GetProcessDefaultCpuSets failed: ' + (Get-ErrorText $defaultError) }
    $cpuError = 0
    $cpuRows = [Bf2CpuSetNative]::ReadSystemCpuSets($Process, [ref]$cpuError)
    if ($null -eq $cpuRows) { throw 'SelfTest GetSystemCpuSetInformation failed: ' + (Get-ErrorText $cpuError) }
    $eligible = Get-EligibleCpuSetIds -CpuSetRows $cpuRows -ProcessMask $ProcessMask -Group $Group -TargetCoreMask $TargetCoreMask
    $knownIds = [UInt32[]]@($cpuRows | ForEach-Object { [uint32]$_.Id })
    $proposal = New-DefaultCpuSetProposal -OriginalIds ([UInt32[]]$defaults) -EligibleIds ([UInt32[]]$eligible) -KnownIds $knownIds
    if ($proposal.unknownDefaultIds.Length -gt 0) {
        throw ('SelfTest original CPU Set IDs are not present in the system list: ' + (@($proposal.unknownDefaultIds) -join ', '))
    }
    if (-not $proposal.valid) { throw ('SelfTest cannot use the shared eligible proposal: ' + [string]$proposal.reason) }
    return [pscustomobject]@{ original=[UInt32[]]$proposal.originalIds; eligible=[UInt32[]]$proposal.eligibleIds; proposed=[UInt32[]]$proposal.proposedIds; cpuSetCount=$cpuRows.Length }
}

function Resolve-SelfTestTarget($InputReport) {
    if ($InputReport.status -in @('INSPECT_PASS','INSPECT_PASS_ALREADY_AVOIDING') -and $InputReport.target.status -eq 'MATCHED') {
        return [pscustomobject]@{group=[uint16]$InputReport.target.group;mask=(Convert-HexMask ([string]$InputReport.target.configuredMask));source='RUNTIME_INSPECT'}
    }
    if ($InputReport.process.imagePath -ine $script:ExpectedImagePath -or $InputReport.process.imageSha256 -cne $script:ExpectedImageSha256) {
        throw 'SelfTest static-target fallback requires the exact current image path and SHA-256 from Inspect.'
    }
    if ($null -eq $InputReport.process.hardAffinity -or @($InputReport.process.hardAffinity.groups).Count -ne 1) {
        throw 'SelfTest static-target fallback requires one observed process group; no group was guessed.'
    }
    $group = [uint16]$InputReport.process.hardAffinity.groups[0]
    $mask = $script:ExpectedTargetMask
    $processMask = Convert-HexMask ([string]$InputReport.process.hardAffinity.processMask)
    if (-not [Bf2CpuSetNative]::HasBit($processMask, [Bf2CpuSetNative]::BitIndex($mask))) {
        throw 'Observed BF2 process hard affinity does not include the hash-bound static target.'
    }
    if (-not [System.IO.File]::Exists($script:StaticTargetEvidencePath) -or
        (Get-Sha256Hex $script:StaticTargetEvidencePath) -cne $script:StaticTargetEvidenceSha256) {
        throw 'Hash-bound static target evidence is missing or changed; SelfTest cannot use a fallback target.'
    }
    $evidence = Get-Content -LiteralPath $script:StaticTargetEvidencePath -Raw -Encoding UTF8
    if ($evidence -notmatch [regex]::Escape("SHA256: $($script:ExpectedImageSha256)") -or
        $evidence -notmatch [regex]::Escape('D10EE call bytes: ' + $script:ExpectedCallsiteBytes) -or
        $evidence -notmatch [regex]::Escape('Wrapper mask global RVA 0x81F014 initial value: 0x2')) {
        throw 'Static target evidence contents do not match the exact current-image receipt.'
    }
    return [pscustomobject]@{group=$group;mask=$mask;source='HASH_BOUND_STATIC_ONLY_RUNTIME_TARGET_UNREAD'}
}
function Invoke-SelfTest($InputReport) {
    $targetEvidence = Resolve-SelfTestTarget $InputReport
    $targetGroup = [uint16]$targetEvidence.group
    $targetMask = [UInt64]$targetEvidence.mask
    $targetCore = Get-TargetCoreForSelfTest $targetGroup $targetMask
    $current = [Bf2CpuSetNative]::GetCurrentProcess()
    [UIntPtr]$processMask = [UIntPtr]::Zero
    [UIntPtr]$systemMask = [UIntPtr]::Zero
    if (-not [Bf2CpuSetNative]::GetProcessAffinityMask($current, [ref]$processMask, [ref]$systemMask)) {
        throw 'SelfTest GetProcessAffinityMask failed: ' + (Get-ErrorText ([Runtime.InteropServices.Marshal]::GetLastWin32Error()))
    }
    $groupsError = 0
    $groups = [Bf2CpuSetNative]::ReadProcessGroups($current, [ref]$groupsError)
    if ($null -eq $groups -or $groups.Length -ne 1 -or $groups[0] -ne $targetGroup) {
        throw 'SelfTest process group does not uniquely match the inspected target group.'
    }
    $processMaskValue = $processMask.ToUInt64()
    if (-not [Bf2CpuSetNative]::HasBit($processMaskValue, $targetCore.bit)) {
        throw 'SelfTest hard process mask does not include the inspected target LP; no hard mask was widened.'
    }
    $proposal = Get-SelfTestProposal $current $processMaskValue $targetGroup $targetCore.coreMask
    $result = [ordered]@{
        status='SELFTEST_FAILED'
        capturedUtc=[DateTime]::UtcNow.ToString('o')
        process=[ordered]@{name='current self-owned PowerShell process';pid=[Diagnostics.Process]::GetCurrentProcess().Id;hardProcessMask=(Format-HexMask $processMaskValue)}
        target=[ordered]@{group=[int]$targetGroup;mask=(Format-HexMask $targetMask);coreMask=(Format-HexMask $targetCore.coreMask);source=$targetEvidence.source;runtimeTargetRead=($targetEvidence.source -eq 'RUNTIME_INSPECT');staticEvidencePath=$(if($targetEvidence.source -ne 'RUNTIME_INSPECT'){$script:StaticTargetEvidencePath}else{$null});staticEvidenceSha256=$(if($targetEvidence.source -ne 'RUNTIME_INSPECT'){$script:StaticTargetEvidenceSha256}else{$null})}
        originalDefaultCpuSetIds=@($proposal.original)
        testDefaultCpuSetIds=@($proposal.proposed)
        defaultApiReadbackPass=$false
        callbackHardOverrideObserved=$false
        defaultReturnObserved=$false
        ordinaryBucketChecks=$null
        cleanupPass=$false
        processHardMaskUnchanged=$false
        probe=$null
        errors=@()
    }
    $setAttempted = $false
    $errors = New-Object System.Collections.Generic.List[string]
    try {
        $setAttempted = $true
        if (-not [Bf2CpuSetNative]::SetProcessDefaults($current, $proposal.proposed)) {
            $errors.Add('SetProcessDefaultCpuSets(SelfTest): ' + (Get-ErrorText ([Runtime.InteropServices.Marshal]::GetLastWin32Error())))
        } else {
            $readError = 0
            $readBack = [Bf2CpuSetNative]::ReadProcessDefaults($current, [ref]$readError)
            if ($null -eq $readBack -and $readError -eq 0) { $readBack = [UInt32[]]@() }
            if ($null -ne $readBack -and (Test-IdArrayEqual $readBack $proposal.proposed)) {
                $result.defaultApiReadbackPass = $true
                $probe = [Bf2CpuSetNative]::RunAffinityProbe($targetGroup, $targetMask, $targetCore.coreMask, 16, 8, 3)
                $result.probe = $probe
                $hard = $probe.CallbackHard
                $hardRatioPass = ($hard.Samples -ge 16 -and $hard.OnTargetCore -eq $hard.Samples -and
                    $probe.CallbackHardMaskExactCount -eq $probe.CallbackBindCount -and $probe.CallbackBindCount -eq 16)
                $restoreMaskPass = ($probe.CallbackRestoreExactCount -eq $probe.CallbackBindCount -and
                    $probe.CallbackRestoreMaskIncludesTargetCount -eq $probe.CallbackBindCount -and
                    $probe.CallbackInitialMaskIncludesTarget)
                $ordinaryBuckets = Test-SelfTestOrdinaryBuckets -Probe $probe
                $result.ordinaryBucketChecks = $ordinaryBuckets.buckets
                $ordinaryPass = [bool]$ordinaryBuckets.pass
                $result.callbackHardOverrideObserved = $hardRatioPass -and $restoreMaskPass
                $result.defaultReturnObserved = $ordinaryPass -and $probe.ObserverInitialMaskIncludesTarget -and
                    $probe.CallbackCleanupHardAffinityPassed
                if (-not $hardRatioPass) { $errors.Add('Hard-bind stage did not demonstrate all expected target-core samples and exact bind masks.') }
                if (-not $restoreMaskPass) { $errors.Add('Restored wide thread hard mask did not remain exact and include the target core.') }
                if (-not $ordinaryPass) { $errors.Add('Ordinary sample acceptance failed: each callback-before, callback-after, and observer bucket needs >=100 samples and <=5% on target core.') }
                if (-not $probe.ObserverSelectedCpuSetsQueryPassed -or -not $probe.CallbackSelectedCpuSetsQueryPassed) {
                    $errors.Add('Could not query selected CPU Sets on one or more self-owned probe threads.')
                } elseif ($probe.ObserverSelectedCpuSetIds.Length -gt 0 -or $probe.CallbackSelectedCpuSetIds.Length -gt 0) {
                    $errors.Add('A self-owned probe thread had explicit selected CPU Sets; it would override the process default.')
                }
                foreach ($message in $probe.Errors) { $errors.Add([string]$message) }
            } else {
                $errors.Add('SelfTest process-default readback mismatch: ' + (Get-ErrorText $readError))
            }
        }
    } catch {
        $errors.Add($_.Exception.Message)
    } finally {
        if ($setAttempted) {
            if (-not [Bf2CpuSetNative]::SetProcessDefaults($current, $proposal.original)) {
                $errors.Add('SelfTest cleanup SetProcessDefaultCpuSets failed: ' + (Get-ErrorText ([Runtime.InteropServices.Marshal]::GetLastWin32Error())))
            } else {
                $cleanupError = 0
                $cleanupReadBack = [Bf2CpuSetNative]::ReadProcessDefaults($current, [ref]$cleanupError)
                if ($null -eq $cleanupReadBack -and $cleanupError -eq 0) { $cleanupReadBack = [UInt32[]]@() }
                $result.cleanupPass = $null -ne $cleanupReadBack -and (Test-IdArrayEqual $cleanupReadBack $proposal.original)
                if (-not $result.cleanupPass) { $errors.Add('SelfTest cleanup readback mismatch: ' + (Get-ErrorText $cleanupError)) }
            }
        } else { $result.cleanupPass = $true }
        [UIntPtr]$afterProcessMask = [UIntPtr]::Zero
        [UIntPtr]$afterSystemMask = [UIntPtr]::Zero
        $result.processHardMaskUnchanged = [Bf2CpuSetNative]::GetProcessAffinityMask($current, [ref]$afterProcessMask, [ref]$afterSystemMask) -and
            $afterProcessMask.ToUInt64() -eq $processMaskValue
        if (-not $result.processHardMaskUnchanged) { $errors.Add('SelfTest process hard affinity changed unexpectedly.') }
        $result.errors = @($errors.ToArray())
        if ($result.defaultApiReadbackPass -and $result.callbackHardOverrideObserved -and $result.defaultReturnObserved -and
            $result.cleanupPass -and $result.processHardMaskUnchanged -and $errors.Count -eq 0) {
            $result.status = 'SELFTEST_PASS'
        }
    }
    return $result
}

function Assert-InspectUsable($InputReport) {
    if ($InputReport.status -notin @('INSPECT_PASS','INSPECT_PASS_ALREADY_AVOIDING')) {
        throw "Inspect report is not usable: status=$($InputReport.status); no BF2 setting will be changed."
    }
    if ($InputReport.process.imagePath -ine $script:ExpectedImagePath -or $InputReport.process.imageSha256 -cne $script:ExpectedImageSha256) {
        throw 'Inspect report image identity does not match the current verified image receipt.'
    }
    if ($InputReport.target.status -ne 'MATCHED') { throw 'Inspect report does not contain a verified current patch target.' }
    if (@($InputReport.proposedDefaultCpuSetIds).Count -eq 0) { throw 'Inspect report has an empty proposed default CPU Set list; no setter will be called.' }
}
function Compare-Identity($Expected, $Observed) {
    if ($null -eq $Expected -or $null -eq $Observed -or $null -eq $Observed.process) { return $false }
    return ([uint32]$Expected.pid -eq [uint32]$Observed.process.pid) -and
        ([string]$Expected.creationTimeFileTime -ceq [string]$Observed.process.creationTimeFileTime) -and
        ([string]$Expected.imagePath -ieq [string]$Observed.process.imagePath) -and
        ([string]$Expected.imageSha256 -ceq [string]$Observed.process.imageSha256)
}
function Read-IdentityFromHandle([IntPtr]$Handle, [uint32]$PidValue) {
    $creation = New-Object -TypeName 'Bf2CpuSetNative+NativeFileTime'
    $exit = New-Object -TypeName 'Bf2CpuSetNative+NativeFileTime'
    $kernel = New-Object -TypeName 'Bf2CpuSetNative+NativeFileTime'
    $user = New-Object -TypeName 'Bf2CpuSetNative+NativeFileTime'
    if (-not [Bf2CpuSetNative]::GetProcessTimes($Handle, [ref]$creation, [ref]$exit, [ref]$kernel, [ref]$user)) {
        throw 'GetProcessTimes on the mutation handle failed: ' + (Get-ErrorText ([Runtime.InteropServices.Marshal]::GetLastWin32Error()))
    }
    $buffer = New-Object System.Text.StringBuilder 32768
    [uint32]$capacity = $buffer.Capacity
    if (-not [Bf2CpuSetNative]::QueryFullProcessImageName($Handle, 0, $buffer, [ref]$capacity)) {
        throw 'QueryFullProcessImageName on the mutation handle failed: ' + (Get-ErrorText ([Runtime.InteropServices.Marshal]::GetLastWin32Error()))
    }
    $path = Normalize-ImagePath $buffer.ToString()
    if (-not [System.IO.File]::Exists($path)) { throw 'The mutation-handle image path is not a readable file.' }
    return [pscustomobject]@{process=[ordered]@{
        pid=[long]$PidValue
        creationTimeFileTime=[Bf2CpuSetNative]::FileTimeValue($creation).ToString()
        imagePath=$path
        imageSha256=(Get-Sha256Hex $path)
    }}
}
function Invoke-Apply($InputReport, [string]$Receipt) {
    Assert-InspectUsable $InputReport
    if ($InputReport.status -eq 'INSPECT_PASS_ALREADY_AVOIDING') {
        throw 'BF2 already has a non-empty default CPU Set list that excludes the target core; no Apply write is needed.'
    }
    $pidValue = [uint32]$InputReport.process.pid
    $freshResult = Read-ProcessSnapshot $pidValue
    $fresh = $freshResult.snapshot
    if ($fresh.status -ne 'INSPECT_PASS') { throw 'Fresh Inspect failed: ' + (@($freshResult.issues) -join ' | ') }
    if (@($fresh.proposedDefaultCpuSetIds).Count -eq 0) { throw 'Fresh Inspect produced an empty proposal; no receipt or setter will be created.' }
    if (-not (Compare-Identity $InputReport.process $fresh)) { throw 'Process identity changed since Inspect; no default CPU Sets write was issued.' }
    if ($InputReport.process.hardAffinity.processMask -cne $fresh.process.hardAffinity.processMask) { throw 'Process hard affinity changed since Inspect; no write was issued.' }
    if (-not (Test-IdArrayEqual ([UInt32[]]$InputReport.originalDefaultCpuSetIds) ([UInt32[]]$fresh.originalDefaultCpuSetIds))) {
        throw 'Process default CPU Sets changed since Inspect; no write was issued.'
    }
    if ($InputReport.target.group -ne $fresh.target.group -or $InputReport.target.configuredMask -cne $fresh.target.configuredMask -or
        $InputReport.target.targetCoreMask -cne $fresh.target.targetCoreMask) {
        throw 'Patch target or physical-core relation changed since Inspect; no write was issued.'
    }
    if (-not (Test-IdArrayEqual ([UInt32[]]$InputReport.proposedDefaultCpuSetIds) ([UInt32[]]$fresh.proposedDefaultCpuSetIds))) {
        throw 'CPU Set mapping/proposal changed since Inspect; no write was issued.'
    }
    $setHandle = [Bf2CpuSetNative]::OpenProcess([uint32]0x3000, $false, $pidValue)
    if ($setHandle -eq [IntPtr]::Zero) { throw 'OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|PROCESS_SET_LIMITED_INFORMATION) failed: ' + (Get-ErrorText ([Runtime.InteropServices.Marshal]::GetLastWin32Error())) }
    try {
        $handleIdentity = Read-IdentityFromHandle $setHandle $pidValue
        if (-not (Compare-Identity $fresh.process $handleIdentity)) { throw 'PID identity changed before Apply acquired its mutation handle; no write was issued.' }
        [UIntPtr]$handleProcessMask = [UIntPtr]::Zero
        [UIntPtr]$handleSystemMask = [UIntPtr]::Zero
        if (-not [Bf2CpuSetNative]::GetProcessAffinityMask($setHandle, [ref]$handleProcessMask, [ref]$handleSystemMask) -or
            (Format-HexMask $handleProcessMask.ToUInt64()) -cne $fresh.process.hardAffinity.processMask) {
            throw 'Process hard affinity changed before Apply acquired its mutation handle; no write was issued.'
        }
        $handleDefaultError = 0
        $handleDefaults = [Bf2CpuSetNative]::ReadProcessDefaults($setHandle, [ref]$handleDefaultError)
        if ($null -eq $handleDefaults -and $handleDefaultError -eq 0) { $handleDefaults = [UInt32[]]@() }
        if ($null -eq $handleDefaults -or -not (Test-IdArrayEqual $handleDefaults ([UInt32[]]$fresh.originalDefaultCpuSetIds))) {
            throw 'Process default CPU Sets changed before Apply acquired its mutation handle; no write was issued.'
        }
    } catch {
        [Bf2CpuSetNative]::CloseHandle($setHandle) | Out-Null
        throw
    }
    $receiptObject = [ordered]@{
        schemaVersion=1
        state='PREPARED'
        preparedUtc=[DateTime]::UtcNow.ToString('o')
        identity=$fresh.process
        target=$fresh.target
        originalDefaultCpuSetIds=@($fresh.originalDefaultCpuSetIds)
        appliedDefaultCpuSetIds=@($fresh.proposedDefaultCpuSetIds)
        processHardAffinityAtInspect=$fresh.process.hardAffinity
        note='Only SetProcessDefaultCpuSets is used. No BF2 process or thread hard-affinity setter is called.'
    }
    try {
        Write-JsonExclusive $Receipt $receiptObject
        $preWriteError = 0
        $preWriteDefaults = [Bf2CpuSetNative]::ReadProcessDefaults($setHandle, [ref]$preWriteError)
        if ($null -eq $preWriteDefaults -and $preWriteError -eq 0) { $preWriteDefaults = [UInt32[]]@() }
        if ($null -eq $preWriteDefaults -or -not (Test-IdArrayEqual $preWriteDefaults ([UInt32[]]$fresh.originalDefaultCpuSetIds))) {
            $receiptObject.state = 'ABORTED_PREAPPLY_DEFAULT_CONFLICT'
            $receiptObject.finishedUtc = [DateTime]::UtcNow.ToString('o')
            $receiptObject.preApplyReadbackWin32Error = $preWriteError
            try { Replace-JsonOwned $Receipt $receiptObject } catch {}
            throw 'Process default CPU Sets changed after PREPARED was written; SetProcessDefaultCpuSets was not called.'
        }
        $readDefaultsAction = {
            $readError = 0
            $ids = [Bf2CpuSetNative]::ReadProcessDefaults($setHandle, [ref]$readError)
            if ($null -eq $ids -and $readError -eq 0) { $ids = [UInt32[]]@() }
            return [pscustomobject]@{succeeded=($null -ne $ids);ids=$ids;win32Error=$readError}
        }.GetNewClosure()
        $writeDefaultsAction = {
            param([UInt32[]]$Ids)
            $ok = [Bf2CpuSetNative]::SetProcessDefaults($setHandle, $Ids)
            $errorCode = if ($ok) { 0 } else { [Runtime.InteropServices.Marshal]::GetLastWin32Error() }
            return [pscustomobject]@{succeeded=[bool]$ok;win32Error=[int]$errorCode}
        }.GetNewClosure()
        $applyWrite = Invoke-GuardedCpuSetSetter -Ids ([UInt32[]]$fresh.proposedDefaultCpuSetIds) -Setter $writeDefaultsAction
        if (-not $applyWrite.attempted) { throw 'Empty CPU Set proposal was blocked before SetProcessDefaultCpuSets.' }
        $setResult = [bool]$applyWrite.result.succeeded
        $setError = [int]$applyWrite.result.win32Error
        $readError = 0
        $readBack = [Bf2CpuSetNative]::ReadProcessDefaults($setHandle, [ref]$readError)
        if ($null -eq $readBack -and $readError -eq 0) { $readBack = [UInt32[]]@() }
        $readPass = $null -ne $readBack -and (Test-IdArrayEqual $readBack ([UInt32[]]$fresh.proposedDefaultCpuSetIds))
        if (-not $setResult -or -not $readPass) {
            $recovery = Invoke-CpuSetRecovery -OriginalIds ([UInt32[]]$fresh.originalDefaultCpuSetIds) -AppliedIds ([UInt32[]]$fresh.proposedDefaultCpuSetIds) -ReadCurrent $readDefaultsAction -WriteOriginal $writeDefaultsAction
            $rollbackPass = [bool]$recovery.confirmedOriginal
            $rollbackError = [int]$recovery.writeWin32Error
            $rollbackReadError = if ($recovery.readBackSucceeded) { 0 } elseif ($recovery.readBackWin32Error -ne 0) { [int]$recovery.readBackWin32Error } else { [int]$recovery.initialReadWin32Error }
            $receiptObject.state = if ($rollbackPass) { 'ROLLED_BACK_AFTER_APPLY_READBACK_FAILURE' } else { 'APPLY_READBACK_FAILURE_ROLLBACK_UNCONFIRMED' }
            $receiptObject.finishedUtc = [DateTime]::UtcNow.ToString('o')
            $receiptObject.applySetWin32Error = $setError
            $receiptObject.applyReadbackWin32Error = $readError
            $receiptObject.rollbackWin32Error = $rollbackError
            $receiptObject.rollbackReadbackWin32Error = $rollbackReadError
            $receiptObject.rollbackRecovery = $recovery
            try { Replace-JsonOwned $Receipt $receiptObject } catch {}
            throw "Apply did not pass readback; rollbackConfirmed=$rollbackPass; recovery=$($recovery.action). SetError=$(Get-ErrorText $setError); ReadbackError=$(Get-ErrorText $readError)."
        }
        $receiptObject.state = 'APPLIED'
        $receiptObject.appliedUtc = [DateTime]::UtcNow.ToString('o')
        try {
            Replace-JsonOwned $Receipt $receiptObject
        } catch {
            $receiptFailure = $_.Exception.Message
            $recovery = Invoke-CpuSetRecovery -OriginalIds ([UInt32[]]$fresh.originalDefaultCpuSetIds) -AppliedIds ([UInt32[]]$fresh.proposedDefaultCpuSetIds) -ReadCurrent $readDefaultsAction -WriteOriginal $writeDefaultsAction
            $rollbackPass = [bool]$recovery.confirmedOriginal
            $rollbackError = [int]$recovery.writeWin32Error
            $rollbackReadError = if ($recovery.readBackSucceeded) { 0 } elseif ($recovery.readBackWin32Error -ne 0) { [int]$recovery.readBackWin32Error } else { [int]$recovery.initialReadWin32Error }
            $receiptObject.state = if ($rollbackPass) { 'ROLLED_BACK_AFTER_FINAL_RECEIPT_FAILURE' } else { 'FINAL_RECEIPT_FAILURE_ROLLBACK_UNCONFIRMED' }
            $receiptObject.finishedUtc = [DateTime]::UtcNow.ToString('o')
            $receiptObject.finalReceiptFailure = $receiptFailure
            $receiptObject.rollbackWin32Error = $rollbackError
            $receiptObject.rollbackReadbackWin32Error = $rollbackReadError
            $receiptObject.rollbackRecovery = $recovery
            try { Replace-JsonOwned $Receipt $receiptObject } catch {}
            throw "Final APPLIED receipt could not be committed; rollbackConfirmed=$rollbackPass; recovery=$($recovery.action). $receiptFailure"
        }
        return [ordered]@{status='APPLIED_READBACK_PASS';identity=$fresh.process;originalDefaultCpuSetIds=@($fresh.originalDefaultCpuSetIds);appliedDefaultCpuSetIds=@($fresh.proposedDefaultCpuSetIds);receiptPath=$Receipt;processHardAffinityUnchangedByTool=$true;threadHardAffinityUnchangedByTool=$true}
    } finally {
        [Bf2CpuSetNative]::CloseHandle($setHandle) | Out-Null
    }
}
function Invoke-Restore([string]$Receipt) {
    $receiptObject = Get-Content -LiteralPath $Receipt -Raw -Encoding UTF8 | ConvertFrom-Json
    $receiptCheck = Test-CpuSetRestoreReceipt $receiptObject
    if (-not $receiptCheck.valid) { throw ('Restore receipt is invalid or not recoverable: ' + (@($receiptCheck.errors) -join ' | ')) }
    $pidValue = [uint32]$receiptObject.identity.pid
    $existingProcess = Get-Process -Id $pidValue -ErrorAction SilentlyContinue
    if ($null -eq $existingProcess) {
        $receiptObject.state = 'PROCESS_ENDED'
        $receiptObject | Add-Member -NotePropertyName processEndedUtc -NotePropertyValue ([DateTime]::UtcNow.ToString('o')) -Force
        $receiptObject | Add-Member -NotePropertyName lastRestoreAction -NotePropertyValue 'NO_LIVE_PROCESS_TARGET' -Force
        Replace-JsonOwned $Receipt $receiptObject
        return [ordered]@{status='PROCESS_ENDED_NO_LIVE_TARGET';identity=$receiptObject.identity;receiptPath=$Receipt;writeAttempted=$false}
    }
    $freshResult = Read-ProcessSnapshot $pidValue
    $fresh = $freshResult.snapshot
    if (-not (Compare-Identity $receiptObject.identity $fresh)) {
        if ($null -eq (Get-Process -Id $pidValue -ErrorAction SilentlyContinue)) {
            $receiptObject.state = 'PROCESS_ENDED'
            $receiptObject | Add-Member -NotePropertyName processEndedUtc -NotePropertyValue ([DateTime]::UtcNow.ToString('o')) -Force
            $receiptObject | Add-Member -NotePropertyName lastRestoreAction -NotePropertyValue 'PROCESS_EXITED_DURING_IDENTITY_CHECK' -Force
            Replace-JsonOwned $Receipt $receiptObject
            return [ordered]@{status='PROCESS_ENDED_NO_LIVE_TARGET';identity=$receiptObject.identity;receiptPath=$Receipt;writeAttempted=$false}
        }
        throw 'Process identity differs from the Apply receipt or the process exited/PID was reused; no Restore write was issued.'
    }
    $restoreMode = Get-CpuSetRestoreMode -State ([string]$receiptObject.state) -IdentityMatches $true
    if ($restoreMode -notin @('RECOVERABLE','CONFIRM_ONLY')) { throw "Restore state is not permitted: $($receiptObject.state)." }
    $setHandle = [Bf2CpuSetNative]::OpenProcess([uint32]0x3000, $false, $pidValue)
    if ($setHandle -eq [IntPtr]::Zero) { throw 'OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|PROCESS_SET_LIMITED_INFORMATION) failed: ' + (Get-ErrorText ([Runtime.InteropServices.Marshal]::GetLastWin32Error())) }
    try {
        $handleIdentity = Read-IdentityFromHandle $setHandle $pidValue
        if (-not (Compare-Identity $receiptObject.identity $handleIdentity)) {
            throw 'PID identity changed before Restore acquired its mutation handle; no write was issued.'
        }
        $readDefaultsAction = {
            $readError = 0
            $ids = [Bf2CpuSetNative]::ReadProcessDefaults($setHandle, [ref]$readError)
            if ($null -eq $ids -and $readError -eq 0) { $ids = [UInt32[]]@() }
            return [pscustomobject]@{succeeded=($null -ne $ids);ids=$ids;win32Error=$readError}
        }.GetNewClosure()
        $writeDefaultsAction = {
            param([UInt32[]]$Ids)
            $ok = [Bf2CpuSetNative]::SetProcessDefaults($setHandle, $Ids)
            $errorCode = if ($ok) { 0 } else { [Runtime.InteropServices.Marshal]::GetLastWin32Error() }
            return [pscustomobject]@{succeeded=[bool]$ok;win32Error=[int]$errorCode}
        }.GetNewClosure()
        $recovery = Invoke-CpuSetRecovery -OriginalIds ([UInt32[]]$receiptCheck.originalIds) -AppliedIds ([UInt32[]]$receiptCheck.appliedIds) -ReadCurrent $readDefaultsAction -WriteOriginal $writeDefaultsAction -AllowRestore ($restoreMode -eq 'RECOVERABLE')
        $receiptObject | Add-Member -NotePropertyName lastRestoreAttemptUtc -NotePropertyValue ([DateTime]::UtcNow.ToString('o')) -Force
        $receiptObject | Add-Member -NotePropertyName lastRestoreAction -NotePropertyValue ([string]$recovery.action) -Force
        $receiptObject | Add-Member -NotePropertyName lastRestoreRecovery -NotePropertyValue $recovery -Force
        if ($recovery.confirmedOriginal) {
            if ($restoreMode -eq 'RECOVERABLE') { $receiptObject.state = 'RESTORED' }
            $receiptObject | Add-Member -NotePropertyName restoredUtc -NotePropertyValue ([DateTime]::UtcNow.ToString('o')) -Force
        } elseif ($restoreMode -eq 'RECOVERABLE') {
            switch ([string]$recovery.action) {
                'EXTERNAL_CONFLICT' { $receiptObject.state = 'RESTORE_EXTERNAL_CONFLICT' }
                'READ_UNKNOWN' { $receiptObject.state = 'RESTORE_READ_UNKNOWN' }
                'CONFIRM_ONLY_MISMATCH' { }
                'RESTORE_ONCE' {
                    $receiptObject.state = if ($recovery.writeSucceeded) { 'RESTORE_SET_READBACK_FAILED' } else { 'RESTORE_SET_FAILED' }
                }
            }
        }
        $receiptObject | Add-Member -NotePropertyName restoreWriteAttempted -NotePropertyValue ([bool]$recovery.writeAttempted) -Force
        $receiptObject | Add-Member -NotePropertyName restoreSetWin32Error -NotePropertyValue ([int]$recovery.writeWin32Error) -Force
        $receiptObject | Add-Member -NotePropertyName restoreReadbackWin32Error -NotePropertyValue ([int]$recovery.readBackWin32Error) -Force
        try { Replace-JsonOwned $Receipt $receiptObject } catch {
            if ($recovery.confirmedOriginal) { throw "Original CPU Sets were readback-confirmed, but the receipt could not be updated: $($_.Exception.Message)" }
            throw
        }
        if (-not $recovery.confirmedOriginal) {
            throw "Restore did not confirm the original CPU Sets; action=$($recovery.action), writeAttempted=$($recovery.writeAttempted), setError=$(Get-ErrorText ([int]$recovery.writeWin32Error)), readError=$(Get-ErrorText ([int]$recovery.readBackWin32Error))."
        }
        $resultStatus = if ($recovery.writeAttempted) { 'RESTORED_READBACK_PASS' } else { 'RESTORED_ALREADY_ORIGINAL_READBACK_PASS' }
        return [ordered]@{status=$resultStatus;restoreAction=$recovery.action;identity=$receiptObject.identity;restoredDefaultCpuSetIds=@($receiptCheck.originalIds);receiptPath=$Receipt;writeAttempted=$recovery.writeAttempted;processHardAffinityUnchangedByTool=$true;threadHardAffinityUnchangedByTool=$true}
    } finally {
        [Bf2CpuSetNative]::CloseHandle($setHandle) | Out-Null
    }
}

$reportFull = $null
$exitCode = 0
$report = [ordered]@{
    mode=$Mode
    status='NOT_STARTED'
    startedUtc=[DateTime]::UtcNow.ToString('o')
    sourceScript=$PSCommandPath
    hostBitness=([IntPtr]::Size * 8)
}
try {
    $reportFull = Assert-FreshOutput $ReportPath 'ReportPath'
    if ($Mode -in @('SelfTest','Apply')) {
        $InputPath = Assert-ExistingInput $InputPath 'InputPath'
        $report.inputPath = $InputPath
    }
    if ($Mode -in @('Apply','Restore')) {
        if (-not $Commit) { throw "$Mode is a write mode and requires the explicit -Commit switch." }
        if ([string]::IsNullOrWhiteSpace($ReceiptPath) -or -not [System.IO.Path]::IsPathRooted($ReceiptPath)) {
            throw 'ReceiptPath must be an explicit absolute path.'
        }
        $ReceiptPath = [System.IO.Path]::GetFullPath($ReceiptPath)
        if ($Mode -eq 'Apply') {
            $receiptParent = [System.IO.Path]::GetDirectoryName($ReceiptPath)
            if (-not [System.IO.Directory]::Exists($receiptParent)) { throw "ReceiptPath parent directory must already exist: $receiptParent" }
            if ([System.IO.File]::Exists($ReceiptPath) -or [System.IO.Directory]::Exists($ReceiptPath)) { throw "Refusing to overwrite receipt: $ReceiptPath" }
            if ([string]::Equals($ReceiptPath, $reportFull, [StringComparison]::OrdinalIgnoreCase)) {
                throw 'ReceiptPath and ReportPath must be distinct.'
            }
        } elseif (-not [System.IO.File]::Exists($ReceiptPath)) {
            throw "Restore receipt does not exist: $ReceiptPath"
        }
        $report.receiptPath = $ReceiptPath
    }
    switch ($Mode) {
        'Inspect' {
            $pidValue = Get-ProcessSelection $TargetPid $null
            $snapshotResult = Read-ProcessSnapshot $pidValue
            $report = $snapshotResult.snapshot
            $report.mode = 'Inspect'
            $report.sourceScript = $PSCommandPath
            $report.status = $snapshotResult.snapshot.status
            if ($report.status -notin @('INSPECT_PASS','INSPECT_PASS_ALREADY_AVOIDING')) { $exitCode = 20 }
        }
        'SelfTest' {
            $inputReport = Get-Content -LiteralPath $InputPath -Raw -Encoding UTF8 | ConvertFrom-Json
            $report = Invoke-SelfTest $inputReport
            $report.mode = 'SelfTest'
            $report.inputPath = $InputPath
            $report.sourceScript = $PSCommandPath
            if ($report.status -ne 'SELFTEST_PASS') { $exitCode = 20 }
        }
        'Apply' {
            $inputReport = Get-Content -LiteralPath $InputPath -Raw -Encoding UTF8 | ConvertFrom-Json
            $applyResult = Invoke-Apply $inputReport $ReceiptPath
            $report.result = $applyResult
            $report.status = $applyResult.status
        }
        'Restore' {
            $restoreResult = Invoke-Restore $ReceiptPath
            $report.result = $restoreResult
            $report.status = $restoreResult.status
            if ($restoreResult.status -notin @('RESTORED_READBACK_PASS','RESTORED_ALREADY_ORIGINAL_READBACK_PASS')) { $exitCode = 20 }
        }
    }
} catch {
    $exitCode = 20
    $report.status = 'FAILED'
    $report.error = $_.Exception.Message
} finally {
    $report.finishedUtc = [DateTime]::UtcNow.ToString('o')
    if ($reportFull) {
        try { Write-JsonExclusive $reportFull $report }
        catch {
            [Console]::Error.WriteLine('REPORT_WRITE_FAILED: ' + $_.Exception.Message)
            $exitCode = 21
        }
    }
}
if ($reportFull) { Write-Output "$Mode $($report.status)"; Write-Output $reportFull }
exit $exitCode
