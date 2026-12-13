using System;using System.Collections.Generic;
namespace BF2Patcher {
    public sealed class ConditionalEdit {public string Group{get;set;}public int Offset{get;set;}public string Before{get;set;}public string After{get;set;}}
    public sealed class SpanRange {public int Offset{get;set;}public int Length{get;set;}}
    public sealed class OwnedSite {public int Offset{get;set;}public int Length{get;set;}public string Group{get;set;}public List<string> Patterns{get;set;}}
    public sealed class FeatureCatalog {
        public string ProductVersion{get;set;}
        public int Schema{get;set;}public int ConfigVersion{get;set;}public int ConfigOffset{get;set;}public int ChecksumOffset{get;set;}
        public string BaselineSHA256{get;set;}public int BaselineLength{get;set;}public uint BaselineChecksum{get;set;}public string TemplateSHA256{get;set;}
        public List<Edit> Edits{get;set;}public string Append{get;set;}public List<PatchModule> Modules{get;set;}
        public List<ConditionalEdit> Conditional{get;set;}public List<OwnedSite> OwnedSites{get;set;}public List<Edit> BodySpans{get;set;}public List<SpanRange> TextSpans{get;set;}public List<Edit> InformationalSpans{get;set;}
        public bool FeatureCompatibility{get;set;}public bool SupportsSharedExecutable{get;set;}
    }
    public sealed class FeatureInspection {
        public bool Supported{get;internal set;}public string SHA256{get;internal set;}public string Message{get;internal set;}public string Format{get;internal set;}public Settings Config{get;internal set;}
        public List<ModuleState> Modules{get;internal set;}
        public SettingsReadReport SettingsRecovery{get;internal set;}public bool RuntimeDiagnosticsCapability{get;internal set;}public bool RequiresRebuild{get;internal set;}public bool FamilyRecognized{get;internal set;}
        public string HudShaderStatus{get;internal set;}
        internal TargetSnapshot Snapshot;
    }
}
