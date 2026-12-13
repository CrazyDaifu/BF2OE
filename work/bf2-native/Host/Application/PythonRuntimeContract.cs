using System;
using System.Collections.Generic;
using System.Linq;
namespace BF2Patcher {
    // Private per-application SxS deployment. The game's root dice_py.dll,
    // sqlite3.dll, and Python package files are deliberately not participants.
    internal static class PythonRuntimeContract {
        internal const string Role = "python-runtime";
        internal const string UpgradeKind = "python27-upgrade";
        internal const string RestoreKind = "python27-restore";
        internal const string BundleResource = "bf2oe-cpython27-runtime-bundle";
        internal const string DiceSha256 = "c892305b7e01f6f67581c2d4e81d9072be4d37f95b4d51502252c924e4c68d34";
        internal const string SqliteSha256 = "3c9770ae8510a6825697985a0e6f65377937c90681249d9b332139529e0ddf2f";
        internal const string LibrarySha256 = "096d1a08c5a45bde61575c77b5068aaaa6651349808fd830737ea3bdcac16759";
        internal const string BootstrapSha256 = "fb1508e02556f1190c122427abce93f8beab75bd4a6a7e4bfd0353a541512bf5";
        internal const string LicenseSha256 = "8129570d0752f342973e176c87123b7b7199b6f8a907a4b6704d4473b3dd2d3b";
        internal const string LibraryFile = "BF2OE.CPython27.Lib.zip";
        internal const string LicenseFile = PythonRuntimeRouting.LicensePath;
        internal const string PrivateLibraryFile = PythonRuntimeRouting.LibraryPath;
        internal const string DiceFile = PythonRuntimeRouting.DicePath;
        internal const string SqliteFile = PythonRuntimeRouting.SqlitePath;
        internal const string DiceZipFile = PythonRuntimeRouting.DiceZipPath;
        internal const string ApplicationManifestFile = PythonRuntimeRouting.ApplicationManifestPath;
        internal const string PrivateAssemblyManifestFile = PythonRuntimeRouting.PrivateAssemblyManifestPath;
        internal const string RequiredCrtVersion = "9.0.21022.8";
        internal static readonly string[] TargetPaths = new[] {
            DiceFile,
            SqliteFile,
            DiceZipFile,
            PrivateLibraryFile,
            PrivateAssemblyManifestFile,
            LicenseFile,
            "BF2.exe",
            ApplicationManifestFile
        };
        // Route disable leaves private runtime files available for other EXEs
        // and for a later re-enable.
        internal static readonly string[] RoutePaths = new[] { "BF2.exe", ApplicationManifestFile };
        internal static bool IsAllowedTarget(string path) {
            return TargetPaths.Contains(path, StringComparer.OrdinalIgnoreCase);
        }
        internal static bool IsRuntimeOnlyKind(string kind) {
            return kind == UpgradeKind || kind == RestoreKind;
        }
        internal static bool IsRuntimeOnlyRequests(string kind, IList<ParticipantRequest> requests) {
            if(requests==null||!requests.All(p=>p!=null&&p.Role==Role&&IsAllowedTarget(p.RelativePath)))return false;
            var paths=new HashSet<string>(requests.Select(p=>p.RelativePath),StringComparer.OrdinalIgnoreCase);
            if(paths.Count!=requests.Count)return false;
            if(kind==UpgradeKind)return paths.Contains("BF2.exe")&&requests.All(p=>!p.Remove);
            return kind==RestoreKind&&IsRestoreTargetSet(paths)&&requests.Any(p=>TargetPath.Same(p.RelativePath,"BF2.exe")&&!p.Remove);
        }
        static bool IsRestoreTargetSet(HashSet<string> paths){
            return paths.SetEquals(RoutePaths)||paths.Count==1&&paths.Contains("BF2.exe");
        }
    }
}
