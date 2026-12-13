using System.Collections.Generic;
using System.Security.Cryptography;
using System.Web.Script.Serialization;

namespace BF2Patcher {
    // Stubs are limited to unrelated host services. The test compiles the
    // candidate runtime service, journal, coordinator, and Windows file layer.
    internal sealed class HudShaderPreview {}
    internal sealed class AudioEnhancementPreview {}
    internal static class ResourcePlanner {
        internal const string RootAiDll="BF2OE/bin/AIDLL.dll";
        internal static readonly HashSet<string> TrackedResourcePaths=new HashSet<string>();
    }
    internal static class ReleaseInfo { internal const string ProgramVersion="runtime-test"; }
    internal static class PatchEngine {
        internal static JavaScriptSerializer Serializer(){return new JavaScriptSerializer{MaxJsonLength=16000000,RecursionLimit=100};}
        internal static string Hash(byte[] bytes){using(var sha=SHA256.Create())return System.BitConverter.ToString(sha.ComputeHash(bytes)).Replace("-","").ToLowerInvariant();}
    }
    internal static class TargetPath {
        internal static string Resolve(string path){return System.IO.Path.GetFullPath(path);}
        internal static bool Same(string left,string right){return System.String.Equals(left,right,System.StringComparison.OrdinalIgnoreCase);}
    }
    internal static class GameProcess {
        internal static void RequireDirectoryStopped(string path){}
    }
}
