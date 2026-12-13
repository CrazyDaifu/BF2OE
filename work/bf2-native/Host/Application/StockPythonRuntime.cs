using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;

namespace BF2Patcher {
    // The return path uses this installation's existing runtime and standard library.
    internal sealed class StockPythonRuntime {
        const string DiceFile = "dice_py.dll";
        const string LibraryFile = "pylib-2.3.4.zip";
        const int MaxFileBytes = 16 * 1024 * 1024;
        const int MaxModuleBytes = 512 * 1024;
        static readonly string[] StartupModules = {
            "site.py", "os.py", "stat.py", "types.py", "codecs.py", "encodings/__init__.py", "__future__.py"
        };

        readonly FileSnapshot dice;
        readonly FileSnapshot library;

        StockPythonRuntime(FileSnapshot dice, FileSnapshot library) {
            this.dice = dice;
            this.library = library;
        }

        internal static StockPythonRuntime Read(InstallationBinding binding, byte[] executableBytes) {
            byte[] dll, zip;
            var dice = ReadRequired(binding, DiceFile, out dll);
            PythonRuntimeRouting.ValidateStockDice(executableBytes, dll);
            var library = ReadRequired(binding, LibraryFile, out zip);
            ValidateLibrary(zip);
            return new StockPythonRuntime(dice, library);
        }

        static FileSnapshot ReadRequired(InstallationBinding binding, string name, out byte[] bytes) {
            string path = WindowsFileOps.ValidateRelative(binding, name, true);
            var snapshot = WindowsFileOps.Read(path, MaxFileBytes, out bytes);
            if (!snapshot.Exists)
                throw new FileNotFoundException("当前游戏目录缺少原版 Python 2.3.4 文件：" + name, path);
            return snapshot;
        }

        internal void RequireUnchanged(InstallationBinding binding) {
            WindowsFileOps.RequireMatch(WindowsFileOps.ValidateRelative(binding, DiceFile, false), dice, MaxFileBytes);
            WindowsFileOps.RequireMatch(WindowsFileOps.ValidateRelative(binding, LibraryFile, false), library, MaxFileBytes);
        }

        internal static void ValidateLibrary(byte[] bytes) {
            using (var stream = new MemoryStream(bytes, false))
            using (var archive = new ZipArchive(stream, ZipArchiveMode.Read, false)) {
                PythonRuntimeUpgradeService.ValidateZipEntries(archive, LibraryFile, 4096);
                var buffer = new byte[MaxModuleBytes + 1];
                foreach (string name in StartupModules) {
                    var entry = archive.GetEntry(name);
                    if (entry == null || entry.Length <= 0 || entry.Length > MaxModuleBytes)
                        throw new InvalidDataException("原版 Python 标准库缺少或包含无效的启动模块：" + name);
                    int used = 0;
                    using (var input = entry.Open()) {
                        while (used < buffer.Length) {
                            int count = input.Read(buffer, used, buffer.Length - used);
                            if (count == 0) break;
                            used += count;
                        }
                    }
                    if (used != entry.Length)
                        throw new InvalidDataException("原版 Python 标准库的启动模块损坏：" + name);
                    if (name == "__future__.py") {
                        var declarations = Regex.Matches(Encoding.ASCII.GetString(buffer, 0, used),
                            @"(?m)^([a-z_]+)[ 	]*=[ 	]*_Feature\(");
                        var features = new HashSet<string>(declarations.Cast<Match>().Select(m => m.Groups[1].Value), StringComparer.Ordinal);
                        if (!features.SetEquals(new[] { "nested_scopes", "generators", "division" }))
                            throw new InvalidDataException("pylib-2.3.4.zip 的语言特性定义不符合 Python 2.3.4。");
                    }
                }
            }
        }
    }

    internal static partial class PythonRuntimeRouting {
        internal static void ValidateStockDice(byte[] executable, byte[] dll) {
            var host = new PeImage(executable);
            var runtime = new PeImage(dll);
            if ((runtime.Characteristics & 0x2000) == 0)
                throw new InvalidDataException("游戏根目录的 dice_py.dll 不是有效的 x86 DLL。");

            HashSet<string> required;
            if (!host.Imports().TryGetValue("dice_py.dll", out required) || required.Count != 47)
                throw new InvalidDataException("所选 BF2.exe 的原版 Python 导入不符合已支持的 1.5 版本。");
            uint version = ValidateStockExports(runtime, required);
            if (!StockVersionSourceMatches(runtime, version))
                throw new InvalidDataException("游戏根目录的 dice_py.dll 无法核验为 Python 2.3.4。");
        }

        static uint ValidateStockExports(PeImage runtime, HashSet<string> required) {
            uint exportRva = runtime.U32(runtime.OptionalOffset + 96);
            uint exportSize = runtime.U32(runtime.OptionalOffset + 100);
            if (exportRva == 0 || exportSize < 40)
                throw new InvalidDataException("原版 dice_py.dll 的导出表无效。");
            int directory = runtime.OffsetForRva(exportRva);
            uint functions = runtime.U32(directory + 20);
            uint names = runtime.U32(directory + 24);
            if (functions == 0 || functions > 65536 || names == 0 || names > 65536)
                throw new InvalidDataException("原版 dice_py.dll 的导出表无效。");
            int entries = runtime.OffsetForRva(runtime.U32(directory + 32));
            int ordinals = runtime.OffsetForRva(runtime.U32(directory + 36));
            int addresses = runtime.OffsetForRva(runtime.U32(directory + 28));
            var remaining = new HashSet<string>(required, StringComparer.Ordinal) { "Py_GetVersion" };
            var seen = new HashSet<string>(StringComparer.Ordinal);
            uint version = 0;
            for (int i = 0; i < names; i++) {
                string name = runtime.CStringAtRva(runtime.U32(entries + i * 4), 512);
                if (!seen.Add(name))
                    throw new InvalidDataException("原版 dice_py.dll 包含重复的导出名称。");
                if (!remaining.Remove(name)) continue;
                uint ordinal = runtime.U16(ordinals + i * 2);
                if (ordinal >= functions)
                    throw new InvalidDataException("原版 dice_py.dll 的导出无效：" + name);
                uint address = runtime.U32(addresses + (int)ordinal * 4);
                if (address == 0 || runtime.SectionForRva(address) == null ||
                    (ulong)address >= exportRva && (ulong)address - exportRva < exportSize)
                    throw new InvalidDataException("原版 dice_py.dll 的导出位置无效：" + name);
                if (name == "Py_GetVersion") version = address;
            }
            if (remaining.Count != 0)
                throw new InvalidDataException("游戏根目录的 dice_py.dll 缺少此 BF2.exe 所需的导出：" + remaining.First());
            return version;
        }

        static bool StockVersionSourceMatches(PeImage runtime, uint version) {
            const uint Executable = 0x20000000;
            const uint Readable = 0x40000000;
            var code = runtime.SectionForRva(version);
            if (code == null || (code.Characteristics & Executable) == 0 ||
                version - code.VirtualAddress >= code.RawSize) return false;

            int start = runtime.OffsetForRva(version);
            int length = (int)Math.Min(96u, code.RawSize - (version - code.VirtualAddress));
            // The shipped x86 interpreter passes the constant version string to
            // its formatter. A build returning a static string can move it into EAX.
            for (int offset = start; offset <= start + length - 5; offset++) {
                byte op = runtime.Data[offset];
                if (op != 0x68 && op != 0xb8) continue;
                uint address = runtime.U32(offset + 1);
                if (address < runtime.ImageBase) continue;
                uint rva = address - runtime.ImageBase;
                var data = runtime.SectionForRva(rva);
                if (data == null || (data.Characteristics & (Readable | Executable)) != Readable ||
                    (ulong)rva - data.VirtualAddress + 6 > data.RawSize) continue;
                int text = runtime.OffsetForRva(rva);
                var bytes = runtime.Data;
                if (bytes[text] == '2' && bytes[text + 1] == '.' && bytes[text + 2] == '3' &&
                    bytes[text + 3] == '.' && bytes[text + 4] == '4' && (bytes[text + 5] == 0 || bytes[text + 5] == ' '))
                    return true;
            }
            return false;
        }
    }
}
