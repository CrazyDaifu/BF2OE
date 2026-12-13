using System;using System.IO;using System.Linq;using System.Text;using System.Collections.Generic;
namespace BF2Patcher {
    internal static class TrustedStockProvider {
        internal const string CanonicalSHA256="f34587e6975df383ff7e43ab30175f4e365d784ed79302e7fcf8a1fe3b8f1f0c";
        internal static byte[] ReadCanonical(FeatureCatalog catalog){
            var original=EmbeddedStock.Read();var pe=PeDiskMap.Read(original);
            if(original.Length!=6556160||BitConverter.ToUInt32(original,pe.ChecksumOffset)!=0)throw new InvalidDataException("精确原版身份不符。");
            Buffer.BlockCopy(BitConverter.GetBytes(0x00640c20u),0,original,pe.ChecksumOffset,4);
            if(PatchEngine.Hash(original)!=CanonicalSHA256||catalog.BaselineSHA256.ToLowerInvariant()!=CanonicalSHA256||catalog.BaselineLength!=original.Length||catalog.ChecksumOffset!=pe.ChecksumOffset)throw new InvalidDataException("原版到当前基底的已登记规范化不匹配。");return original;
        }
    }
    internal sealed class PlannedWrite {
        internal readonly int Offset;internal readonly string Group;readonly byte[] value;
        internal PlannedWrite(int offset,string group,byte[] bytes){Offset=offset;Group=group;value=(byte[])bytes.Clone();}
        internal byte[] Copy(){return (byte[])value.Clone();}
        internal int Length {get{return value.Length;}}
        internal bool Matches(byte[] bytes){return Offset>=0&&Offset<=bytes.Length-value.Length&&Enumerable.Range(0,value.Length).All(i=>bytes[Offset+i]==value[i]);}
        internal void Apply(byte[] bytes){Buffer.BlockCopy(value,0,bytes,Offset,value.Length);}
    }
    internal sealed class RuntimeProjection {
        internal readonly PlannedWrite[] Writes;
        internal readonly string Digest;
        internal RuntimeProjection(int configOffset,ConditionalEdit[] conditional,byte[] template,ValidatedSettings settings){
            var s=settings.Copy();var list=new List<PlannedWrite>();var words=SettingsRegistry.ConfigWords(s);var config=new byte[words.Length*4];for(int i=0;i<words.Length;i++)Buffer.BlockCopy(BitConverter.GetBytes(words[i]),0,config,i*4,4);
            list.Add(new PlannedWrite(configOffset,"current-config",config));
            int impactCount=0;
            foreach(var p in conditional){
                bool enabled=CurrentDispatch.Enabled(p.Group,s);byte[] bytes=PatchEngine.DecodeHex(enabled?p.After:p.Before);
                if(p.Group=="slide-dive-impact"&&p.Before.Length==10&&p.After.Length==10&&p.Before.StartsWith("68",StringComparison.Ordinal)&&p.After.StartsWith("68",StringComparison.Ordinal)){
                    impactCount++;if(enabled){bytes[0]=0x68;Buffer.BlockCopy(BitConverter.GetBytes((float)s.SlideImpactSpeedMps),0,bytes,1,4);}
                }
                list.Add(new PlannedWrite(p.Offset,p.Group,bytes));
            }
            if(impactCount!=4)throw new InvalidDataException("当前速度伤害四处写入契约不完整。");
            var pe=PeDiskMap.Read(template);byte flags=template[pe.CharacteristicsOffset];flags=(byte)(s.LargeAddressAware?flags|32:flags&~32);list.Add(new PlannedWrite(pe.CharacteristicsOffset,"large-address",new[]{flags}));
            Writes=list.OrderBy(w=>w.Offset).ToArray();for(int i=0;i<Writes.Length;i++){var w=Writes[i];if(w.Offset<0||w.Offset>template.Length-w.Length)throw new InvalidDataException("当前写集合越界。");if(i>0&&w.Offset<Writes[i-1].Offset+Writes[i-1].Length)throw new InvalidDataException("当前写集合存在重复所有者。");}
            Digest=PatchEngine.Hash(StrictJson.Canonical(Writes.Select(w=>(object)new Dictionary<string,object>{{"offset",w.Offset},{"group",w.Group},{"hex",BitConverter.ToString(w.Copy()).Replace("-","").ToLowerInvariant()}}).ToArray()));
        }
        internal byte[] Apply(byte[] template){var bytes=(byte[])template.Clone();foreach(var w in Writes)w.Apply(bytes);return bytes;}
        internal string ImmutableHash(byte[] image){var pe=PeDiskMap.Read(image);var bytes=new byte[pe.ImageEnd];Buffer.BlockCopy(image,0,bytes,0,bytes.Length);foreach(var w in Writes)Array.Clear(bytes,w.Offset,w.Length);Array.Clear(bytes,pe.ChecksumOffset,4);return PatchEngine.Hash(bytes);}
    }
    internal sealed class CurrentBuildPlan {
        internal readonly ValidatedSettings Settings;
        internal readonly RuntimeProjection Projection;
        internal readonly ProducerIdentity Producer;
        internal readonly string ImageBinding,ImmutableHash;internal readonly int ImageLength;
        readonly byte[] finalImage;
        internal CurrentBuildPlan(ValidatedSettings settings,RuntimeProjection projection,ProducerIdentity producer,string binding,string immutable,byte[] image){Settings=settings;Projection=projection;Producer=producer;ImageBinding=binding;ImmutableHash=immutable;finalImage=(byte[])image.Clone();ImageLength=image.Length;}
        internal byte[] CopyFinalImage(){return (byte[])finalImage.Clone();}
        internal bool MatchesFinalImage(byte[] output,int imageLength){if(output==null||imageLength!=ImageLength||output.Length<finalImage.Length)return false;var pe=PeDiskMap.Read(finalImage);for(int i=0;i<finalImage.Length;i++){if(i>=pe.ChecksumOffset&&i<pe.ChecksumOffset+4)continue;if(output[i]!=finalImage[i])return false;}return true;}
    }
    internal sealed class BuiltImage {
        readonly byte[] bytes;internal readonly string SHA256;internal readonly CurrentBuildPlan Plan;
        internal BuiltImage(byte[] b,CurrentBuildPlan plan){bytes=(byte[])b.Clone();SHA256=PatchEngine.Hash(b);Plan=plan;}
        internal byte[] Copy(){return (byte[])bytes.Clone();}
    }
    internal sealed class CurrentPeBuilder {
        readonly string runtimeBuildId;
        readonly int configOffset;
        readonly ConditionalEdit[] conditional;
        readonly byte[] template;
        internal CurrentPeBuilder(FeatureCatalog current){
            if(current.Schema!=2||current.ConfigVersion!=SettingsRegistry.ConfigVersion||current.Conditional==null||current.Modules==null)throw new InvalidDataException("当前构建目录不受支持。");
            // Retain only the inputs required after construction. The editable
            // catalog does not own either the template or these conditional rows.
            runtimeBuildId=current.TemplateSHA256.ToLowerInvariant();
            configOffset=current.ConfigOffset;
            conditional=current.Conditional.Select(e=>new ConditionalEdit{Offset=e.Offset,Group=e.Group,Before=e.Before,After=e.After}).ToArray();
            var baseline=TrustedStockProvider.ReadCanonical(current);
            byte[] tail=Convert.FromBase64String(current.Append);
            template=new byte[baseline.Length+tail.Length];
            Buffer.BlockCopy(baseline,0,template,0,baseline.Length);
            Buffer.BlockCopy(tail,0,template,baseline.Length,tail.Length);
            foreach(var edit in current.Edits){
                byte[] before=edit.OldBytes,after=edit.NewBytes;
                if(edit.Offset<0||edit.Offset>baseline.Length-before.Length||before.Length!=after.Length||
                    !Enumerable.Range(0,before.Length).All(i=>baseline[edit.Offset+i]==before[i]))
                    throw new InvalidDataException("当前基底补丁Before不匹配。");
                Buffer.BlockCopy(after,0,template,edit.Offset,after.Length);
            }
            if(PatchEngine.Hash(template)!=runtimeBuildId)throw new InvalidDataException("当前唯一载荷模板身份不符。");
            var pe=AiNativeBuildIdentity.Require(template);
            if(pe.ImageEnd!=template.Length||!pe.ContainsRaw(configOffset,SettingsRegistry.ConfigBytes))throw new InvalidDataException("当前载荷配置没有完整磁盘映射。");
        }
        internal string RuntimeBuildId {get{return runtimeBuildId;}}
        internal CurrentBuildPlan Plan(ValidatedSettings settings){return Plan(settings,null);}
        // The optional finalizer is a trusted static post-projection transform
        // (the private CPython route). It receives a fresh canonical image;
        // final identity and all downstream verification use its completed PE.
        internal CurrentBuildPlan Plan(ValidatedSettings settings,Func<byte[],byte[]> finalizer){
            using(HostOperationTiming.Measure("pe-build-plan"))return PlanCore(settings,finalizer);
        }
        CurrentBuildPlan PlanCore(ValidatedSettings settings,Func<byte[],byte[]> finalizer){
            HudWidescreenReadiness.RequireSupported(settings.Copy());
            var projection=new RuntimeProjection(configOffset,conditional,template,settings);byte[] expected=projection.Apply(template);
            if(finalizer!=null){var projectedPe=PeDiskMap.Read(expected);Array.Clear(expected,projectedPe.ChecksumOffset,4);byte[] transformed=finalizer((byte[])expected.Clone());if(transformed==null)throw new InvalidDataException("Final image transform returned no PE image.");expected=transformed;}
            expected=AiNativeBuildIdentity.SealFinalImage(expected);var pe=PeDiskMap.Read(expected);
            if(pe.ImageEnd!=expected.Length||!pe.ContainsRaw(configOffset,SettingsRegistry.ConfigBytes))throw new InvalidDataException("Final transformed image has an unsupported PE extent or lost the native configuration.");
            var producer=new ProducerIdentity(ReleaseInfo.ProgramVersion,SettingsRegistry.ConfigVersion,RuntimeBuildId,EmbeddedStock.Sha256,SettingsRegistry.Digest,projection.Digest);
            return new CurrentBuildPlan(settings,projection,producer,pe.ImageBinding(expected),projection.ImmutableHash(expected),expected);
        }
        internal BuiltImage Build(ValidatedSettings settings){return Build(Plan(settings));}
        internal BuiltImage Build(ValidatedSettings settings,Func<byte[],byte[]> finalizer){return Build(Plan(settings,finalizer));}
        internal BuiltImage Build(CurrentBuildPlan plan){
            using(HostOperationTiming.Measure("pe-build-verify"))return BuildCore(plan);
        }
        BuiltImage BuildCore(CurrentBuildPlan plan){
            if(plan.Producer.RuntimeBuildId!=RuntimeBuildId||plan.Producer.RegistrySha256!=SettingsRegistry.Digest)throw new InvalidDataException("构建计划与当前资产不符。");
            // The only body input is the plan's sealed canonical image (with an
            // optional trusted route transform), never the old target bytes.
            var bytes=SettingsRecord.Append(plan.CopyFinalImage(),plan.Settings,plan.Producer);
            OutputVerifier.Verify(bytes,plan,plan.ImageLength);
            return new BuiltImage(bytes,plan);
        }
        internal bool IsExactCurrent(byte[] bytes,SettingsReadResult read){
            return IsExactCurrent(bytes,read,null);
        }
        internal bool IsExactCurrent(byte[] bytes,SettingsReadResult read,Func<byte[],byte[]> finalizer){
            if(!read.Report.HasTable||!read.Report.ImageBindingMatches||read.Report.DefaultedCount!=0||read.Report.UnknownKeys.Count!=0)return false;
            // These fields can rule out the current producer. An equal producer
            // still has to pass the independently generated plan and byte checks.
            var producer=read.Producer;
            if(producer==null||!Object.Equals(producer["productVersion"],ReleaseInfo.ProgramVersion)||
                !Object.Equals(producer["runtimeAbi"],SettingsRegistry.ConfigVersion)||!Object.Equals(producer["runtimeBuildId"],RuntimeBuildId)||
                !Object.Equals(producer["stockSha256"],EmbeddedStock.Sha256)||!Object.Equals(producer["registrySha256"],SettingsRegistry.Digest))
                return false;
            try{var plan=Plan(new ValidatedSettings(read.Copy()),finalizer);OutputVerifier.VerifyReadImage(bytes,plan,plan.ImageLength,read);return true;}catch(InvalidDataException){return false;}
        }
    }
    internal static class OutputVerifier {
        internal static void Verify(byte[] bytes,CurrentBuildPlan plan,int imageLength){
            VerifyReadImage(bytes,plan,imageLength,null);
        }
        // Inspection already decoded the settings from these same in-memory bytes.
        // Build and staging callers always go through Verify and parse their own inputs.
        internal static void VerifyReadImage(byte[] bytes,CurrentBuildPlan plan,int imageLength,SettingsReadResult read){
            var pe=AiNativeBuildIdentity.Require(bytes);
            if(pe.ImageEnd!=imageLength)throw new InvalidDataException("新产物PE长度不符。");
            if(!plan.MatchesFinalImage(bytes,imageLength))throw new InvalidDataException("The non-table PE bytes differ from the final image produced by this plan.");
            if(read==null)read=SettingsRecord.Read(bytes);
            if(!read.Report.HasTable||read.Report.DefaultedCount!=0||read.Report.UnknownKeys.Count!=0||!read.Report.ImageBindingMatches||!SettingsRegistry.Equal(read.Copy(),plan.Settings.Copy()))throw new InvalidDataException("新产物稳定表与完整设置不一致。");
            if(read.Producer==null||!StrictJson.Canonical(read.Producer).SequenceEqual(StrictJson.Canonical(plan.Producer.ToMap())))throw new InvalidDataException("新产物来源与外部构建计划不符。");
            if(pe.ImageBinding(bytes)!=plan.ImageBinding||plan.Projection.ImmutableHash(bytes)!=plan.ImmutableHash)throw new InvalidDataException("新产物映像与预期不可变字节不符。");
            foreach(var w in plan.Projection.Writes)if(!w.Matches(bytes))throw new InvalidDataException("新产物native/static投影不符："+w.Group+" @"+w.Offset);
        }
    }
}
