using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Xml;

namespace BF2Patcher {
    internal enum PythonRuntimeRouteState { Disabled, Enabled, Conflict }
    // Static-only preparation for the embedded BF2 CPython host. No code in
    // this class loads a PE image or executes its contents.
    internal sealed class PythonRuntimeRoutingArtifacts {
        internal byte[] Executable;
        internal byte[] ApplicationManifest;
        internal byte[] PrivateAssemblyManifest;
        internal byte[] DiceZip;
    }

    internal static partial class PythonRuntimeRouting {
        // A separate-file private SxS manifest is found in a directory named
        // after its assembly identity. Keep all runtime files outside the game root.
        internal const string PrivateDirectory = "BF2OE.CPython27";
        internal const string ApplicationManifestPath = "BF2.exe.manifest";
        internal const string PrivateAssemblyManifestPath = PrivateDirectory + "/BF2OE.CPython27.manifest";
        internal const string DicePath = PrivateDirectory + "/dice_py.dll";
        internal const string SqlitePath = PrivateDirectory + "/sqlite3.dll";
        internal const string DiceZipPath = PrivateDirectory + "/dice_py.zip";
        internal const string LibraryPath = PrivateDirectory + "/BF2OE.CPython27.Lib.zip";
        internal const string LicensePath = PrivateDirectory + "/LICENSE.txt";
        internal const string AssemblyName = "BF2OE.CPython27";
        internal const string AssemblyVersion = "1.0.0.0";
        internal const string OriginalSysPathPrefix = "import sys\nsys.path = [ 'pylib-2.3.4.zip', '";

        const int MaxImageBytes = 128 * 1024 * 1024;
        const int MaxSections = 96;
        const int MaxImports = 4096;
        const int MaxSymbolsPerModule = 8192;
        const uint ImageScnInitializedDataRead = 0x40000040;
        const string OwnedConfigSectionName = ".wfcfg";
        const int OwnedRouteTrailerBytes = 24;
        static readonly byte[] OwnedRouteTrailerMagic = Encoding.ASCII.GetBytes("BF2OECPY27ROUTE1");

        sealed class Section {
            internal string Name;
            internal uint VirtualSize, VirtualAddress, RawSize, RawPointer, Characteristics;
        }
        sealed class OwnedRouteData {
            internal Section Section;
            internal uint StartSpan, RouteRva;
            internal string Source;
        }
        sealed class PeImage {
            readonly byte[] bytes;
            readonly List<Section> sections = new List<Section>();
            internal readonly int PeOffset, OptionalOffset, OptionalSize, SectionTable;
            internal readonly uint ImageBase, SectionAlignment, FileAlignment, SizeOfHeaders;
            internal readonly ushort Machine, Characteristics, SectionCount;
            internal readonly uint Checksum;

            internal PeImage(byte[] input) {
                if (input == null || input.Length < 256 || input.Length > MaxImageBytes || input[0] != 'M' || input[1] != 'Z') throw new InvalidDataException("BF2.exe is not a bounded PE image.");
                bytes = input;
                PeOffset = CheckedInt(U32(0x3c));
                if (U32(PeOffset) != 0x00004550) throw new InvalidDataException("BF2.exe has no PE signature.");
                Machine = U16(PeOffset + 4); SectionCount = U16(PeOffset + 6); OptionalSize = U16(PeOffset + 20); Characteristics = U16(PeOffset + 22);
                if (Machine != 0x014c || SectionCount < 1 || SectionCount > MaxSections) throw new InvalidDataException("BF2.exe must be an x86 PE image with a supported section count.");
                OptionalOffset = PeOffset + 24; SectionTable = OptionalOffset + OptionalSize;
                if (U16(OptionalOffset) != 0x010b || OptionalSize < 96 + 16 * 8) throw new InvalidDataException("BF2.exe must use the PE32 optional header.");
                ImageBase = U32(OptionalOffset + 28); SectionAlignment = U32(OptionalOffset + 32); FileAlignment = U32(OptionalOffset + 36); SizeOfHeaders = U32(OptionalOffset + 60); Checksum = U32(OptionalOffset + 64);
                if (!PowerOfTwo(SectionAlignment) || !PowerOfTwo(FileAlignment) || SectionAlignment < FileAlignment || SizeOfHeaders > bytes.Length || SectionTable + SectionCount * 40 > SizeOfHeaders) throw new InvalidDataException("BF2.exe has invalid PE alignment or header bounds.");
                for (int i = 0; i < SectionCount; i++) {
                    int p = SectionTable + i * 40; string name = Encoding.ASCII.GetString(bytes, p, 8).TrimEnd('\0');
                    uint va = U32(p + 12), vs = U32(p + 8), raw = U32(p + 16), ptr = U32(p + 20), flags = U32(p + 36);
                    if (String.IsNullOrEmpty(name) || (raw != 0 && ((ulong)ptr + raw > (ulong)bytes.Length)) || (ulong)va + Math.Max(vs, raw) > UInt32.MaxValue) throw new InvalidDataException("BF2.exe contains an invalid PE section.");
                    sections.Add(new Section { Name = name, VirtualAddress = va, VirtualSize = vs, RawSize = raw, RawPointer = ptr, Characteristics = flags });
                }
            }
            static bool PowerOfTwo(uint value) { return value != 0 && (value & (value - 1)) == 0; }
            static int CheckedInt(uint value) { if (value > Int32.MaxValue) throw new InvalidDataException("PE offset is out of range."); return (int)value; }
            internal ushort U16(int offset) { Bounds(offset, 2); return BitConverter.ToUInt16(bytes, offset); }
            internal uint U32(int offset) { Bounds(offset, 4); return BitConverter.ToUInt32(bytes, offset); }
            void Bounds(int offset, int count) { if (offset < 0 || count < 0 || offset > bytes.Length - count) throw new InvalidDataException("Truncated PE field."); }
            internal int OffsetForRva(uint rva) {
                foreach (var s in sections) {
                    uint span = Math.Max(s.VirtualSize, s.RawSize);
                    if (rva >= s.VirtualAddress && (ulong)rva - s.VirtualAddress < span) {
                        uint delta = rva - s.VirtualAddress;
                        if (delta >= s.RawSize || (ulong)s.RawPointer + delta >= (ulong)bytes.Length) throw new InvalidDataException("PE RVA is not file-backed.");
                        return CheckedInt(s.RawPointer + delta);
                    }
                }
                throw new InvalidDataException("PE RVA is outside the section table.");
            }
            internal uint RvaForOffset(int offset) {
                foreach (var s in sections) if (offset >= s.RawPointer && (ulong)offset < (ulong)s.RawPointer + s.RawSize) return s.VirtualAddress + (uint)(offset - s.RawPointer);
                throw new InvalidDataException("File offset is outside a PE section.");
            }
            internal Section SectionForRva(uint rva) { return sections.SingleOrDefault(s => rva >= s.VirtualAddress && (ulong)rva - s.VirtualAddress < Math.Max(s.VirtualSize, s.RawSize)); }
            internal string CStringAtRva(uint rva, int maximum) {
                int offset = OffsetForRva(rva), end = offset, stop = Math.Min(bytes.Length, offset + maximum);
                while (end < stop && bytes[end] != 0) end++;
                if (end == stop) throw new InvalidDataException("PE string is not terminated within its bound.");
                return Encoding.ASCII.GetString(bytes, offset, end - offset);
            }
            internal Dictionary<string, HashSet<string>> Imports() {
                uint importRva = U32(OptionalOffset + 96 + 8), importSize = U32(OptionalOffset + 96 + 12);
                if (importRva == 0 || importSize < 20) throw new InvalidDataException("BF2.exe has no bounded import table.");
                int start = OffsetForRva(importRva); var result = new Dictionary<string, HashSet<string>>(StringComparer.OrdinalIgnoreCase);
                for (int i = 0; i < MaxImports; i++) {
                    int p = start + i * 20; Bounds(p, 20);
                    uint original = U32(p), stamp = U32(p + 4), chain = U32(p + 8), nameRva = U32(p + 12), first = U32(p + 16);
                    if ((original | stamp | chain | nameRva | first) == 0) return result;
                    if (nameRva == 0 || first == 0) throw new InvalidDataException("Malformed PE import descriptor.");
                    string dll = CStringAtRva(nameRva, 260); if (result.ContainsKey(dll)) throw new InvalidDataException("Duplicate PE import descriptor.");
                    uint thunkRva = original == 0 ? first : original; int thunk = OffsetForRva(thunkRva); var symbols = new HashSet<string>(StringComparer.Ordinal);
                    for (int j = 0; j < MaxSymbolsPerModule; j++) {
                        uint value = U32(thunk + j * 4); if (value == 0) break;
                        if ((value & 0x80000000) != 0) continue;
                        int name = OffsetForRva(value); Bounds(name, 3); int end = name + 2, limit = Math.Min(bytes.Length, name + 2 + 512);
                        while (end < limit && bytes[end] != 0) end++;
                        if (end == limit) throw new InvalidDataException("Malformed PE import symbol name.");
                        if (!symbols.Add(Encoding.ASCII.GetString(bytes, name + 2, end - name - 2))) throw new InvalidDataException("Duplicate PE import symbol.");
                        if (j == MaxSymbolsPerModule - 1) throw new InvalidDataException("PE import symbol count exceeds the static limit.");
                    }
                    result.Add(dll, symbols);
                }
                throw new InvalidDataException("PE import descriptor count exceeds the static limit.");
            }
            internal HashSet<string> Exports() {
                uint exportRva = U32(OptionalOffset + 96), exportSize = U32(OptionalOffset + 100);
                if (exportRva == 0 || exportSize < 40) throw new InvalidDataException("Pinned dice_py.dll has no bounded export table.");
                int p = OffsetForRva(exportRva); uint count = U32(p + 24), namesRva = U32(p + 32);
                if (count == 0 || count > 65536) throw new InvalidDataException("Pinned dice_py.dll export count is invalid.");
                int names = OffsetForRva(namesRva); var result = new HashSet<string>(StringComparer.Ordinal);
                for (uint i = 0; i < count; i++) {
                    string name = CStringAtRva(U32(names + checked((int)i * 4)), 512);
                    if (!result.Add(name)) throw new InvalidDataException("Pinned dice_py.dll has duplicate named exports.");
                }
                return result;
            }
            internal List<int> FindVaReferences(uint va) {
                byte[] marker = BitConverter.GetBytes(va); var locations = new List<int>();
                foreach (var s in sections.Where(x => (x.Characteristics & 0x20000000) != 0)) {
                    int start = CheckedInt(s.RawPointer), end = CheckedInt(s.RawPointer + s.RawSize);
                    for (int i = start; i <= end - marker.Length; i++) if (bytes[i] == marker[0] && bytes[i + 1] == marker[1] && bytes[i + 2] == marker[2] && bytes[i + 3] == marker[3]) locations.Add(i);
                }
                return locations;
            }
            internal bool HasHighLowRelocationForOffset(int offset) {
                uint rva = RvaForOffset(offset), relocRva = U32(OptionalOffset + 96 + 5 * 8), relocSize = U32(OptionalOffset + 96 + 5 * 8 + 4);
                if (relocRva == 0 || relocSize < 8) return false;
                int cursor = OffsetForRva(relocRva), limit = checked(cursor + (int)relocSize);
                while (cursor + 8 <= limit) {
                    uint page = U32(cursor), blockSize = U32(cursor + 4);
                    if (blockSize < 8 || (blockSize & 1) != 0 || (ulong)cursor + blockSize > (ulong)limit) throw new InvalidDataException("Malformed PE base relocation table.");
                    for (int at = cursor + 8; at < cursor + blockSize; at += 2) {
                        ushort entry = U16(at); int type = entry >> 12; uint target = page + (uint)(entry & 0x0fff);
                        if (type == 3 && target == rva) return true;
                    }
                    cursor += (int)blockSize;
                }
                return false;
            }
            internal byte[] Data { get { return bytes; } }
            internal List<Section> Sections { get { return sections; } }
        }

        internal static PythonRuntimeRoutingArtifacts Prepare(byte[] executable, byte[] dice, byte[] sqlite, byte[] library) {
            if (library == null || library.Length == 0) throw new InvalidDataException("Pinned CPython 2.7 standard library archive is missing.");
            ValidateHostApi(executable, dice, sqlite);
            var patched = PatchSysPath(executable);
            return new PythonRuntimeRoutingArtifacts {
                Executable = patched,
                ApplicationManifest = Utf8(BuildApplicationManifest()),
                PrivateAssemblyManifest = Utf8(BuildPrivateAssemblyManifest()),
                DiceZip = (byte[])library.Clone()
            };
        }
        internal static PythonRuntimeRoutingArtifacts CreateArtifacts(byte[] dice,byte[] sqlite,byte[] library){
            if(dice==null||sqlite==null||library==null||library.Length==0)throw new InvalidDataException("Pinned CPython runtime artifacts are incomplete.");
            return new PythonRuntimeRoutingArtifacts{ApplicationManifest=Utf8(BuildApplicationManifest()),PrivateAssemblyManifest=Utf8(BuildPrivateAssemblyManifest()),DiceZip=(byte[])library.Clone()};
        }
        // BuildCurrent should call this on its route-free composed host image
        // before final PE identity/AI stamping and before SettingsRecord append.
        // Each Apply rebuilds from its canonical template, carrying `enabled`
        // from the current route inspection rather than patching the old EXE.
        internal static PythonRuntimeRoutingArtifacts ComposeForBuild(byte[] routeFreeImage,bool enabled,byte[] dice,byte[] sqlite,byte[] library) {
            if(routeFreeImage==null)throw new ArgumentNullException("routeFreeImage");
            var state=Recognize(routeFreeImage,null,null);
            if(state!=PythonRuntimeRouteState.Disabled)throw new InvalidDataException("Python route composition requires a route-free canonical build image.");
            if(enabled)return Prepare(routeFreeImage,dice,sqlite,library);
            return new PythonRuntimeRoutingArtifacts{Executable=(byte[])routeFreeImage.Clone()};
        }
        // The application dependency activates the route only with its owned PE section.
        internal static PythonRuntimeRouteState Recognize(byte[] executable,byte[] applicationManifest,byte[] privateAssemblyManifest) {
            bool hasDependency=HasPrivateApplicationDependency(applicationManifest);
            bool legacyRouteSection,markerPresent,validOwnedRoute;
            try{
                var image=new PeImage(executable);
                legacyRouteSection=image.Sections.Any(s=>String.Equals(s.Name,".b2oe",StringComparison.Ordinal));
                OwnedRouteData route;validOwnedRoute=TryReadOwnedRouteData(executable,out route,out markerPresent);
            }
            catch{
                // A malformed PE cannot prove an active private route. Preserve the
                // unknown sidecar and allow canonical settings recovery; an owned
                // BF2OE application manifest still requires route recovery first.
                return hasDependency?PythonRuntimeRouteState.Conflict:PythonRuntimeRouteState.Disabled;
            }
            bool routeSection=legacyRouteSection||markerPresent;
            if(!routeSection&&!hasDependency)return PythonRuntimeRouteState.Disabled;
            if(!routeSection||(!legacyRouteSection&&!validOwnedRoute)||!hasDependency||privateAssemblyManifest==null)return PythonRuntimeRouteState.Conflict;
            if(!PatchedImageHasStaticRoute(executable))return PythonRuntimeRouteState.Conflict;
            if(!privateAssemblyManifest.SequenceEqual(Utf8(BuildPrivateAssemblyManifest())))return PythonRuntimeRouteState.Conflict;
            return PythonRuntimeRouteState.Enabled;
        }
        internal static bool PatchedImageHasStaticRoute(byte[] executable) {
            try {
                var image = new PeImage(executable);var imports=image.Imports();HashSet<string> symbols;
                if(!imports.TryGetValue("dice_py.dll",out symbols)||symbols.Count!=47)return false;
                OwnedRouteData owned;bool markerPresent;uint routeRva;string text;
                if(TryReadOwnedRouteData(executable,out owned,out markerPresent)){routeRva=owned.RouteRva;text=owned.Source+"\0";}
                else{var section=image.Sections.SingleOrDefault(s=>s.Name==".b2oe");if(section==null)return false;routeRva=section.VirtualAddress;text=RoutedPythonSource(executable);}
                var references=image.FindVaReferences(checked(image.ImageBase+routeRva));
                if(references.Count!=1||references[0]==0||image.Data[references[0]-1]!=0x68||!image.HasHighLowRelocationForOffset(references[0]))return false;
                return text.StartsWith("import sys,os,ctypes\n",StringComparison.Ordinal)&&
                    text.Contains("GetModuleFileNameW")&&text.Contains("BF2OE.CPython27.Lib.zip")&&
                    text.TrimEnd('\0').EndsWith(", '",StringComparison.Ordinal);
            }catch{return false;}
        }
        internal static bool HasExactGeneratedRouteSource(byte[] executable) {
            return String.Equals(RoutedPythonSource(executable),BuildCwdIndependentPythonPrefix()+"\0",StringComparison.Ordinal);
        }
        internal static bool HasExactPrivateExecutableRoute(byte[] executable) {
            return PatchedImageHasStaticRoute(executable)&&HasExactGeneratedRouteSource(executable);
        }
        internal static string RoutedPythonSource(byte[] executable) {
            OwnedRouteData owned;bool markerPresent;if(TryReadOwnedRouteData(executable,out owned,out markerPresent))return owned.Source+"\0";
            var image=new PeImage(executable);var section=image.Sections.SingleOrDefault(s=>s.Name==".b2oe");
            if(section==null||section.VirtualSize==0||section.VirtualSize>section.RawSize)throw new InvalidDataException("Private Python route section is missing or malformed.");
            int start=checked((int)section.RawPointer),length=checked((int)section.VirtualSize),end=start;
            while(end<start+length&&image.Data[end]!=0)end++;
            if(end==start+length)throw new InvalidDataException("Private Python route source is not terminated.");
            return Encoding.ASCII.GetString(image.Data,start,end-start)+"\0";
        }
        static bool TryReadOwnedRouteData(byte[] executable,out OwnedRouteData route,out bool markerPresent) {
            route=null;markerPresent=false;
            try {
                var image=new PeImage(executable);var section=image.Sections.SingleOrDefault(s=>String.Equals(s.Name,OwnedConfigSectionName,StringComparison.Ordinal));
                if(section==null||section.VirtualSize<OwnedRouteTrailerBytes||section.VirtualSize>section.RawSize||
                    (ulong)section.RawPointer+section.RawSize>(ulong)executable.Length||
                    (section.Characteristics&0x02000000)!=0||(section.Characteristics&0x40000000)==0)return false;
                int trailer=checked((int)((ulong)section.RawPointer+section.VirtualSize-OwnedRouteTrailerBytes));
                for(int i=0;i<OwnedRouteTrailerMagic.Length;i++)if(executable[trailer+i]!=OwnedRouteTrailerMagic[i])return false;
                markerPresent=true;
                uint sourceLength=BitConverter.ToUInt32(executable,trailer+16),startSpan=BitConverter.ToUInt32(executable,trailer+20);
                long sourceStart=(long)section.RawPointer+startSpan;
                if(sourceLength==0||sourceLength>32768||startSpan>section.VirtualSize-OwnedRouteTrailerBytes||
                    sourceStart<0||sourceStart+sourceLength+1!=trailer||sourceStart+sourceLength>=executable.Length||executable[(int)(sourceStart+sourceLength)]!=0)return false;
                for(int i=0;i<(int)sourceLength;i++)if(executable[(int)sourceStart+i]==0||executable[(int)sourceStart+i]>0x7f)return false;
                route=new OwnedRouteData{Section=section,StartSpan=startSpan,RouteRva=checked(section.VirtualAddress+startSpan),Source=Encoding.ASCII.GetString(executable,(int)sourceStart,(int)sourceLength)};
                return true;
            }catch{return false;}
        }
        internal static void ValidateHostApi(byte[] executable, byte[] dice, byte[] sqlite) {
            var host = new PeImage(executable); var runtime = new PeImage(dice); var sqliteImage = new PeImage(sqlite);
            var hostImports = host.Imports(); HashSet<string> pythonImports;
            if (!hostImports.TryGetValue("dice_py.dll", out pythonImports) || pythonImports.Count != 47) throw new InvalidDataException("BF2.exe no longer has the reviewed x86 dice_py.dll host import set (47 named imports); refusing to rewire an unknown host build.");
            var exports = runtime.Exports(); string missing = pythonImports.FirstOrDefault(name => !exports.Contains(name));
            if (missing != null) throw new InvalidDataException("Pinned BF2-CPython dice_py.dll does not export a host-required API: " + missing);
            var runtimeImports = runtime.Imports(); var sqliteImports = sqliteImage.Imports();
            if (!runtimeImports.ContainsKey("sqlite3.dll") || !runtimeImports.ContainsKey("MSVCR90.dll") || !sqliteImports.ContainsKey("MSVCR90.dll")) throw new InvalidDataException("Pinned private runtime dependency set differs from sqlite3.dll plus VC90 CRT.");
            if (runtimeImports.Keys.Any(name => (name.StartsWith("MSVCR", StringComparison.OrdinalIgnoreCase) || name.StartsWith("MSVCP", StringComparison.OrdinalIgnoreCase) || name.StartsWith("MSVCM", StringComparison.OrdinalIgnoreCase)) && !String.Equals(name, "MSVCR90.dll", StringComparison.OrdinalIgnoreCase))) throw new InvalidDataException("Pinned runtime imports an unreviewed Microsoft CRT DLL.");
        }
        static byte[] PatchSysPath(byte[] executable) {
            var image = new PeImage(executable);
            uint certificateOffset=image.U32(image.OptionalOffset+96+4*8),certificateSize=image.U32(image.OptionalOffset+96+4*8+4);
            if(certificateOffset!=0||certificateSize!=0)throw new InvalidDataException("BF2.exe has a certificate table; private route patching will not alter a signed image.");
            uint clrRva=image.U32(image.OptionalOffset+96+14*8),clrSize=image.U32(image.OptionalOffset+96+14*8+4);
            if(clrRva!=0||clrSize!=0)throw new InvalidDataException("BF2.exe has a CLR directory; private route patching supports only the reviewed native host.");
            if(image.Checksum!=0){try{AiNativeBuildIdentity.Require(executable);}catch{throw new InvalidDataException("BF2.exe has a nonzero PE checksum but no valid BF2OE final-image identity.");}}
            OwnedRouteData existingRoute;bool routeMarker;TryReadOwnedRouteData(executable,out existingRoute,out routeMarker);
            if(routeMarker||image.Sections.Any(s=>String.Equals(s.Name,".b2oe",StringComparison.Ordinal)))throw new InvalidDataException("BF2.exe already contains a private Python route.");
            var imports = image.Imports(); if (!imports.ContainsKey("dice_py.dll")) throw new InvalidDataException("BF2.exe no longer statically imports dice_py.dll.");
            byte[] anchor = Encoding.ASCII.GetBytes(OriginalSysPathPrefix); var found = new List<int>();
            for (int i = 0; i <= executable.Length - anchor.Length; i++) { bool same = true; for (int j = 0; j < anchor.Length; j++) if (executable[i + j] != anchor[j]) { same = false; break; } if (same) found.Add(i); }
            if (found.Count != 1) throw new InvalidDataException("BF2.exe must contain exactly one reviewed CPython 2.3 sys.path prefix.");
            int oldOffset = found[0]; uint oldRva = image.RvaForOffset(oldOffset), oldVa = checked(image.ImageBase + oldRva);
            var references = image.FindVaReferences(oldVa);
            bool relocatable=references.Count==1&&references[0]+4<=executable.Length&&image.HasHighLowRelocationForOffset(references[0]);
            if (references.Count != 1 || references[0] == 0 || executable[references[0] - 1] != 0x68 || !relocatable) throw new InvalidDataException("BF2.exe sys.path source does not have one relocatable PUSH reference; refs="+references.Count+", opcode="+(references.Count==1&&references[0]>0?executable[references[0]-1].ToString("X2"):"none")+", relocation="+relocatable+".");
            int zero = oldOffset; while (zero < executable.Length && executable[zero] != 0) zero++;
            if (zero == executable.Length || Encoding.ASCII.GetString(executable, oldOffset, zero - oldOffset) != OriginalSysPathPrefix) throw new InvalidDataException("BF2.exe sys.path prefix layout is not the pinned source anchor.");
            int sourceEnd=Array.IndexOf(executable,(byte)0,oldOffset);
            if(sourceEnd<0)throw new InvalidDataException("BF2.exe sys.path source is not terminated.");
            string originalSource=Encoding.ASCII.GetString(executable,oldOffset,sourceEnd-oldOffset);
            if(!originalSource.StartsWith(OriginalSysPathPrefix,StringComparison.Ordinal))throw new InvalidDataException("BF2.exe host Python source changed after anchor validation.");
            // This string is the first fragment of a native std::string build;
            // the host appends its separate /python, mod, and admin fragments.
            // Replace only that anchored first fragment so the existing native
            // concatenation and its list terminator remain untouched.
            var source = BuildCwdIndependentPythonPrefix();
            var patched = AppendRouteDataAndRedirect(image, references[0], source);
            // Verify the changed host remains x86 and keeps its complete import table.
            var check = new PeImage(patched);
            if (check.Imports()["dice_py.dll"].Count != 47 || !Encoding.ASCII.GetString(patched).Contains(source)) throw new InvalidDataException("Static sys.path route patch failed its read-back checks.");
            return patched;
        }
        static string BuildCwdIndependentPythonPrefix() {
            // CPython initializes from the DLL-adjacent dice_py.zip before the
            // BF2 host replaces sys.path. ctypes/os therefore come from the
            // pinned private stdlib while this host expression is evaluated.
            return "import sys,os,ctypes\n" +
                "_bf2oe_k=ctypes.windll.kernel32\n" +
                "_bf2oe_k.GetModuleHandleW.argtypes=[ctypes.c_wchar_p];_bf2oe_k.GetModuleHandleW.restype=ctypes.c_void_p\n" +
                "_bf2oe_k.GetModuleFileNameW.argtypes=[ctypes.c_void_p,ctypes.c_wchar_p,ctypes.c_uint];_bf2oe_k.GetModuleFileNameW.restype=ctypes.c_uint\n" +
                "_bf2oe_buf=ctypes.create_unicode_buffer(32768)\n" +
                "_bf2oe_n=_bf2oe_k.GetModuleFileNameW(_bf2oe_k.GetModuleHandleW(u'dice_py.dll'),_bf2oe_buf,32768)\n" +
                "if not _bf2oe_n or _bf2oe_n>=32767:\n" +
                " raise RuntimeError('BF2OE cannot resolve private dice_py.dll path')\n" +
                "_bf2oe_root=os.path.dirname(_bf2oe_buf.value)\n" +
                BuildLegacySourceCompatibilityPrelude() +
                "sys.path=[os.path.join(_bf2oe_root,'BF2OE.CPython27.Lib.zip'), '";
        }
        // Python 2.3 accepted undeclared non-ASCII source bytes using Latin-1
        // semantics. Keep that narrow compatibility in memory for game source
        // directories only; never rewrite mods, DLLs, stdlib ZIPs or bytecode.
        // This is the single source of the ASCII prelude and its fixture tests.
        static string BuildLegacySourceCompatibilityPrelude() {
            return @"def _bf2oe_install_legacy_source_compat(private_root):
 if getattr(sys,'_bf2oe_legacy_source_compat',None) is not None:
  return
 import imp,pkgutil,re
 game_root=os.path.dirname(os.path.realpath(private_root))
 roots=tuple(os.path.normcase(os.path.join(game_root,name)) for name in ('python','admin','mods'))
 def applicable(path):
  try:
   directory=os.path.normcase(os.path.realpath(path))
   return os.path.isdir(directory) and any(directory==root or directory.startswith(root+os.sep) for root in roots)
  except (TypeError,ValueError):
   return False
 class SourceLoader(object):
  def __init__(self,fullname,delegate,filename,source,offset,package):
   self.fullname=fullname;self.delegate=delegate;self.filename=filename
   self.source=source;self.offset=offset;self.package=package
  def is_package(self,fullname):
   return self.package
  def get_filename(self,fullname):
   return self.filename
  def get_source(self,fullname):
   return self.source
  def get_data(self,path):
   return self.delegate.get_data(path)
  def load_module(self,fullname):
   if fullname!=self.fullname:
    raise ImportError('BF2OE source loader module name mismatch')
   created=fullname not in sys.modules
   module=imp.new_module(fullname) if created else sys.modules[fullname]
   if created:
    sys.modules[fullname]=module
   try:
    module.__file__=self.filename;module.__loader__=self
    module.__package__=fullname if self.package else fullname.rpartition('.')[0]
    if self.package:
     module.__path__=[os.path.dirname(self.filename)]
    module.__bf2oe_source_line_offset__=self.offset
    filename=self.filename
    if self.offset:
     filename+=' [BF2OE legacy source: subtract 1 from line numbers]'
    code=compile(self.source,filename,'exec',0,True)
    eval(code,module.__dict__)
   except:
    if created and sys.modules.get(fullname) is module:
     del sys.modules[fullname]
    raise
   return module
 class SourceDirectory(object):
  cookie=re.compile(b'^[ \\t\\f]*#.*?coding[:=][ \\t]*([-_.a-zA-Z0-9]+)')
  def __init__(self,path):
   self.path=path;self.delegate=pkgutil.ImpImporter(path)
  @staticmethod
  def prepare(source):
   if source.startswith((b'\xef\xbb\xbf',b'\xff\xfe',b'\xfe\xff',b'\x00\x00\xfe\xff')):
    return None
   lines=source.split(b'\n',2)
   if any(SourceDirectory.cookie.match(line) for line in lines[:2]):
    return None
   try:
    source.decode('ascii')
    return None
   except UnicodeDecodeError:
    pass
   first=lines[0].lstrip(b' \t\f')
   if not first or first.startswith(b'#') and not first.startswith(b'#!'):
    end=source.find(b'\n')
    return (b'# coding: latin-1'+(source[end:] if end>=0 else b'\n'),0)
   if first.startswith(b'#!') and len(lines)>1:
    second=lines[1].lstrip(b' \t\f')
    if not second or second.startswith(b'#'):
     lines[1]=b'# coding: latin-1'
     return (b'\n'.join(lines),0)
   return (b'# coding: latin-1\n'+source,1)
  def find_module(self,fullname):
   loader=self.delegate.find_module(fullname)
   if loader is None:
    return None
   # ImpImporter uses realpath internally; restore the original search-path
   # spelling so __file__ and package paths do not become temporary paths.
   loader.filename=os.path.join(self.path,os.path.relpath(loader.filename,os.path.realpath(self.path)))
   kind=loader.etc[2]
   if kind not in (imp.PY_SOURCE,imp.PKG_DIRECTORY):
    return loader
   package=kind==imp.PKG_DIRECTORY
   source_loader=pkgutil.ImpImporter(loader.filename).find_module('__init__') if package else loader
   if source_loader is None or source_loader.etc[2]!=imp.PY_SOURCE:
    return loader
   source=source_loader.get_source()
   prepared=self.prepare(source)
   if prepared is None:
    return loader
   filename=os.path.join(self.path,os.path.relpath(source_loader.filename,os.path.realpath(self.path)))
   return SourceLoader(fullname,loader,filename,prepared[0],prepared[1],package)
 def directory_hook(path):
  if not applicable(path):
   raise ImportError('Not a BF2 game source directory')
  return SourceDirectory(path)
 # Existing custom importers and ZIP support keep their original priority.
 sys.path_hooks.append(directory_hook)
 for path,importer in list(sys.path_importer_cache.items()):
  if importer is None and applicable(path):
   del sys.path_importer_cache[path]
 sys._bf2oe_legacy_source_compat=directory_hook
_bf2oe_install_legacy_source_compat(_bf2oe_root)
";
        }
        static byte[] AppendRouteDataAndRedirect(PeImage image,int pointerOperand,string source) {
            var owned=image.Sections.SingleOrDefault(s=>String.Equals(s.Name,OwnedConfigSectionName,StringComparison.Ordinal));
            return owned!=null?AppendToOwnedConfigSectionAndRedirect(image,owned,pointerOperand,source):AppendNewReadOnlySectionAndRedirect(image,pointerOperand,source);
        }
        static byte[] AppendToOwnedConfigSectionAndRedirect(PeImage image,Section section,int pointerOperand,string source) {
            byte[] original=image.Data;int sectionIndex=image.Sections.IndexOf(section);
            if(sectionIndex!=image.SectionCount-1)throw new InvalidDataException("The owned BF2OE config section is not the final PE section.");
            if((ulong)section.RawPointer+section.RawSize!=(ulong)original.Length)throw new InvalidDataException("The owned BF2OE config section has an overlay or is not the final file range.");
            if((section.Characteristics&0x02000000)!=0||(section.Characteristics&0x40000000)==0)throw new InvalidDataException("The owned BF2OE config section is not readable initialized product data.");
            uint startSpan=Math.Max(section.VirtualSize,section.RawSize);byte[] sourceBytes=Encoding.ASCII.GetBytes(source);
            uint payloadBytes=checked((uint)sourceBytes.Length+1u+(uint)OwnedRouteTrailerBytes);
            uint newVirtualSize=checked(startSpan+payloadBytes),newRawSize=Align(newVirtualSize,image.FileAlignment);
            uint rawDelta=checked(newRawSize-section.RawSize);long newFileLength=(long)section.RawPointer+newRawSize,routeOffset=(long)section.RawPointer+startSpan;
            if(newFileLength>MaxImageBytes||newFileLength>Int32.MaxValue||routeOffset<0||routeOffset+payloadBytes>newFileLength)
                throw new InvalidDataException("The owned BF2OE config route extension exceeds PE bounds.");
            byte[] result=new byte[(int)newFileLength];Buffer.BlockCopy(original,0,result,0,original.Length);
            int start=checked((int)routeOffset);Buffer.BlockCopy(sourceBytes,0,result,start,sourceBytes.Length);result[start+sourceBytes.Length]=0;
            int trailer=start+sourceBytes.Length+1;Buffer.BlockCopy(OwnedRouteTrailerMagic,0,result,trailer,OwnedRouteTrailerMagic.Length);
            WriteU32(result,trailer+16,(uint)sourceBytes.Length);WriteU32(result,trailer+20,startSpan);
            int header=image.SectionTable+sectionIndex*40;WriteU32(result,header+8,newVirtualSize);WriteU32(result,header+16,newRawSize);
            int optional=image.OptionalOffset;WriteU32(result,optional+56,Align(checked(section.VirtualAddress+newVirtualSize),image.SectionAlignment));
            if((section.Characteristics&0x00000020)!=0)WriteU32(result,optional+4,checked(BitConverter.ToUInt32(result,optional+4)+rawDelta));
            if((section.Characteristics&0x00000040)!=0)WriteU32(result,optional+8,checked(BitConverter.ToUInt32(result,optional+8)+rawDelta));
            uint routeVa=checked(image.ImageBase+section.VirtualAddress+startSpan);Buffer.BlockCopy(BitConverter.GetBytes(routeVa),0,result,pointerOperand,4);
            return result;
        }
        static byte[] AppendNewReadOnlySectionAndRedirect(PeImage image, int pointerOperand, string source) {
            byte[] original = image.Data;
            int sectionSlot = image.SectionTable + image.SectionCount * 40;
            if (sectionSlot > image.SizeOfHeaders - 40 || sectionSlot > original.Length - 40) throw new InvalidDataException("BF2.exe has no spare PE section-header slot for the controlled sys.path source.");
            for (int i = 0; i < 40; i++) if (original[sectionSlot + i] != 0) throw new InvalidDataException("BF2.exe PE section-header area is occupied by unknown data.");
            uint lastVirtualEnd = 0;
            foreach (var section in image.Sections) lastVirtualEnd = Math.Max(lastVirtualEnd, checked(section.VirtualAddress + Math.Max(section.VirtualSize, section.RawSize)));
            uint newRva = Align(lastVirtualEnd, image.SectionAlignment); byte[] payload = Encoding.ASCII.GetBytes(source + "\0");
            uint rawPointer = Align((uint)original.Length, image.FileAlignment), rawSize = Align((uint)payload.Length, image.FileAlignment);
            if ((ulong)newRva + (ulong)payload.Length > UInt32.MaxValue || (ulong)rawPointer + rawSize > Int32.MaxValue) throw new InvalidDataException("BF2.exe route section exceeds PE bounds.");
            var result = new byte[(int)(rawPointer + rawSize)]; Buffer.BlockCopy(original, 0, result, 0, original.Length); Buffer.BlockCopy(payload, 0, result, (int)rawPointer, payload.Length);
            int pe = image.PeOffset, optional = image.OptionalOffset; ushort count = (ushort)(image.SectionCount + 1);
            Buffer.BlockCopy(BitConverter.GetBytes(count), 0, result, pe + 6, 2);
            int header = sectionSlot; byte[] name = Encoding.ASCII.GetBytes(".b2oe\0\0\0"); Buffer.BlockCopy(name, 0, result, header, 8);
            WriteU32(result, header + 8, (uint)payload.Length); WriteU32(result, header + 12, newRva); WriteU32(result, header + 16, rawSize); WriteU32(result, header + 20, rawPointer); WriteU32(result, header + 36, ImageScnInitializedDataRead);
            WriteU32(result, optional + 56, Align(checked(newRva + (uint)payload.Length), image.SectionAlignment));
            WriteU32(result, optional + 8, checked(BitConverter.ToUInt32(result, optional + 8) + rawSize));
            uint newVa = checked(image.ImageBase + newRva); Buffer.BlockCopy(BitConverter.GetBytes(newVa), 0, result, pointerOperand, 4);
            return result;
        }
        static uint Align(uint value, uint alignment) { ulong result = ((ulong)value + alignment - 1) / alignment * alignment; if (result > UInt32.MaxValue) throw new InvalidDataException("PE alignment overflow."); return (uint)result; }
        static void WriteU32(byte[] target, int offset, uint value) { Buffer.BlockCopy(BitConverter.GetBytes(value), 0, target, offset, 4); }
        static byte[] Utf8(string text) { return new UTF8Encoding(false).GetBytes(text); }

        const string ManifestNamespace="urn:schemas-microsoft-com:asm.v1";
        static XmlDocument ReadApplicationManifest(byte[] applicationManifest) {
            var document=new XmlDocument{PreserveWhitespace=true,XmlResolver=null};
            try {
                using(var stream=new MemoryStream(applicationManifest,false))
                using(var reader=XmlReader.Create(stream,new XmlReaderSettings{DtdProcessing=DtdProcessing.Prohibit,XmlResolver=null}))
                    document.Load(reader);
            }
            catch(XmlException error) {
                throw new InvalidDataException("BF2.exe.manifest 无法安全解析。",error);
            }
            return document;
        }

        static XmlElement FindPrivateApplicationDependency(XmlDocument document) {
            var matchingIdentities=document.GetElementsByTagName("assemblyIdentity","*").Cast<XmlElement>()
                .Where(node=>node.Attributes.Cast<XmlAttribute>().Any(attribute=>
                    attribute.LocalName=="name"&&String.Equals(attribute.Value.Trim(),AssemblyName,StringComparison.OrdinalIgnoreCase))).ToArray();
            if(matchingIdentities.Length==0)return null;
            if(matchingIdentities.Length!=1)throw new InvalidDataException("BF2.exe.manifest 中有多个 BF2OE Python 依赖标识。");

            var identity=matchingIdentities[0];
            var dependentAssembly=identity.ParentNode as XmlElement;
            var dependency=dependentAssembly==null?null:dependentAssembly.ParentNode as XmlElement;
            var root=document.DocumentElement;
            var identityAttributes=ManifestAttributes(identity).ToArray();
            if(!ManifestElement(identity,"assemblyIdentity",ManifestNamespace)||
               !ManifestElement(dependentAssembly,"dependentAssembly",ManifestNamespace)||
               !ManifestElement(dependency,"dependency",ManifestNamespace)||
               !ManifestElement(root,"assembly",ManifestNamespace)||dependency.ParentNode!=root||
               identityAttributes.Length!=4||
               identity.GetAttribute("name")!=AssemblyName||identity.GetAttribute("type")!="win32"||
               identity.GetAttribute("version")!=AssemblyVersion||identity.GetAttribute("processorArchitecture")!="x86"||
               ManifestAttributes(dependency).Any()||ManifestAttributes(dependentAssembly).Any()||
               ManifestChildren(identity).Any()||ManifestChildren(dependentAssembly).Any(node=>node!=identity))
                throw new InvalidDataException("BF2.exe.manifest 中的 BF2OE Python 依赖与已知格式不同。");

            return dependentAssembly;
        }
        internal static bool HasPrivateApplicationDependency(byte[] applicationManifest) {
            if(applicationManifest==null)return false;
            try{return FindPrivateApplicationDependency(ReadApplicationManifest(applicationManifest))!=null;}
            catch(InvalidDataException){return false;}
        }
        internal static byte[] EnablePrivateApplicationDependency(byte[] applicationManifest,byte[] generatedManifest) {
            if(applicationManifest==null)return generatedManifest;
            var document=ReadApplicationManifest(applicationManifest);
            if(FindPrivateApplicationDependency(document)!=null)return applicationManifest;
            if(!ManifestElement(document.DocumentElement,"assembly",ManifestNamespace))
                throw new InvalidDataException("无法在现有 BF2.exe.manifest 中添加私有 Python 依赖，文件已保留。");
            var generated=ReadApplicationManifest(generatedManifest);
            var dependency=FindPrivateApplicationDependency(generated).ParentNode;
            document.DocumentElement.AppendChild(document.ImportNode(dependency,true));
            return WriteApplicationManifest(document);
        }
        internal static byte[] DisablePrivateApplicationDependency(byte[] applicationManifest) {
            if(applicationManifest==null||applicationManifest.SequenceEqual(Utf8(BuildApplicationManifest())))return null;
            var document=ReadApplicationManifest(applicationManifest);
            var dependentAssembly=FindPrivateApplicationDependency(document);
            if(dependentAssembly==null)return applicationManifest;
            var dependency=(XmlElement)dependentAssembly.ParentNode;
            dependency.RemoveChild(dependentAssembly);
            if(!ManifestChildren(dependency).Any())document.DocumentElement.RemoveChild(dependency);
            return WriteApplicationManifest(document);
        }
        static byte[] WriteApplicationManifest(XmlDocument document) {
            using(var stream=new MemoryStream()){
                var settings=new XmlWriterSettings{Encoding=new UTF8Encoding(false),NewLineHandling=NewLineHandling.None,
                    OmitXmlDeclaration=!(document.FirstChild is XmlDeclaration)};
                using(var writer=XmlWriter.Create(stream,settings))document.Save(writer);
                return stream.ToArray();
            }
        }
        static bool ManifestElement(XmlElement element,string name,string namespaceUri) {
            return element!=null&&element.LocalName==name&&element.NamespaceURI==namespaceUri;
        }
        static IEnumerable<XmlAttribute> ManifestAttributes(XmlElement element) {
            return element.Attributes.Cast<XmlAttribute>().Where(attribute=>attribute.NamespaceURI!="http://www.w3.org/2000/xmlns/");
        }
        static IEnumerable<XmlNode> ManifestChildren(XmlElement element) {
            return element.ChildNodes.Cast<XmlNode>().Where(node=>node.NodeType!=XmlNodeType.Whitespace&&node.NodeType!=XmlNodeType.SignificantWhitespace);
        }
        internal static string BuildApplicationManifest() {
            return "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\r\n" +
                "<assembly xmlns=\"urn:schemas-microsoft-com:asm.v1\" manifestVersion=\"1.0\">\r\n" +
                "  <assemblyIdentity type=\"win32\" name=\"BF2\" version=\"1.0.0.0\" processorArchitecture=\"x86\"/>\r\n" +
                "  <dependency><dependentAssembly><assemblyIdentity type=\"win32\" name=\"BF2OE.CPython27\" version=\"1.0.0.0\" processorArchitecture=\"x86\"/></dependentAssembly></dependency>\r\n" +
                "</assembly>\r\n";
        }
        internal static string BuildPrivateAssemblyManifest() {
            return "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\r\n" +
                "<assembly xmlns=\"urn:schemas-microsoft-com:asm.v1\" manifestVersion=\"1.0\">\r\n" +
                "  <assemblyIdentity type=\"win32\" name=\"BF2OE.CPython27\" version=\"1.0.0.0\" processorArchitecture=\"x86\"/>\r\n" +
                "  <dependency><dependentAssembly><assemblyIdentity type=\"win32\" name=\"Microsoft.VC90.CRT\" version=\"9.0.21022.8\" processorArchitecture=\"x86\" publicKeyToken=\"1fc8b3b9a1e18e3b\" language=\"*\"/></dependentAssembly></dependency>\r\n" +
                "  <file name=\"dice_py.dll\"/><file name=\"sqlite3.dll\"/>\r\n" +
                "</assembly>\r\n";
        }
        internal static void ValidateGeneratedManifests(byte[] application, byte[] assembly) {
            ValidateManifest(application, "BF2OE.CPython27"); ValidateManifest(assembly, null);
        }
        static void ValidateManifest(byte[] bytes, string expectedDependency) {
            var document = new XmlDocument { XmlResolver = null }; using (var stream = new MemoryStream(bytes, false)) document.Load(stream);
            XmlNode root = document.SelectSingleNode("/*[local-name()='assembly']"); if (root == null) throw new InvalidDataException("Generated SxS manifest has no assembly root.");
            if (expectedDependency != null) {
                XmlNode identity = document.SelectSingleNode("//*[local-name()='dependentAssembly']/*[local-name()='assemblyIdentity']");
                var name = identity == null ? null : identity.Attributes["name"];
                if (name == null || name.Value != expectedDependency) throw new InvalidDataException("Application manifest does not depend on the private BF2OE assembly.");
            } else {
                var files = document.SelectNodes("//*[local-name()='file']").Cast<XmlNode>().Select(n => n.Attributes["name"] == null ? "" : n.Attributes["name"].Value).ToArray();
                if (!files.Contains("dice_py.dll") || !files.Contains("sqlite3.dll") || files.Any(x => Path.GetFileName(x) != x)) throw new InvalidDataException("Private assembly manifest does not redirect both reviewed runtime DLLs by basename.");
                XmlNode crt = document.SelectSingleNode("//*[local-name()='dependentAssembly']/*[local-name()='assemblyIdentity' and @name='Microsoft.VC90.CRT' and @processorArchitecture='x86']");
                if (crt == null || crt.Attributes["version"] == null || crt.Attributes["version"].Value != "9.0.21022.8") throw new InvalidDataException("Private assembly manifest omits the reviewed x86 VC90 CRT identity.");
            }
        }
    }
}
