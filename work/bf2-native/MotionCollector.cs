using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using System.Web.Script.Serialization;

namespace BF2MotionC3 {
    interface IMemory { byte[] Read(uint address, int bytes); void ReadInto(uint address,byte[] buffer,int bytes); }

    sealed class ProcessMemory : IMemory, IDisposable {
        [DllImport("kernel32.dll",SetLastError=true)] static extern IntPtr OpenProcess(uint access,bool inherit,int pid);
        [DllImport("kernel32.dll",SetLastError=true)] static extern bool ReadProcessMemory(IntPtr process,IntPtr address,byte[] buffer,UIntPtr size,out UIntPtr read);
        [DllImport("kernel32.dll",SetLastError=true)] static extern bool GetExitCodeProcess(IntPtr process,out uint exitCode);
        [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr handle);
        readonly IntPtr handle;
        public ProcessMemory(int pid) {
            // QUERY_LIMITED_INFORMATION | VM_READ. No write, operation, thread or terminate rights.
            handle=OpenProcess(0x1010,false,pid);
            if(handle==IntPtr.Zero) throw new Win32Exception(Marshal.GetLastWin32Error(),"OpenProcess 查询/只读失败；请核对 PID 和游戏权限级别。");
        }
        public bool Alive { get { uint code; if(!GetExitCodeProcess(handle,out code)) throw new Win32Exception(Marshal.GetLastWin32Error()); return code==259; } }
        public ulong ReadCalls,ReadBytes;
        public byte[] Read(uint address,int bytes) {byte[] b=new byte[bytes];ReadInto(address,b,bytes);return b;}
        public void ReadInto(uint address,byte[] buffer,int bytes) {
            if(buffer==null || bytes<0 || bytes>buffer.Length || (ulong)address+(ulong)bytes>0x100000000UL) throw new InvalidDataException("读取地址或 buffer 范围超出 PE32。");
            UIntPtr read;ReadCalls++;ReadBytes+=(uint)bytes;
            if(!ReadProcessMemory(handle,new IntPtr(unchecked((int)address)),buffer,(UIntPtr)(uint)bytes,out read) || read.ToUInt64()!=(ulong)bytes)
                throw new Win32Exception(Marshal.GetLastWin32Error(),"ReadProcessMemory 未取得完整数据，address=0x"+address.ToString("X8"));
        }
        public void Dispose(){ if(handle!=IntPtr.Zero) CloseHandle(handle); }
    }

    static class Abi {
        public const uint Magic=0x3344504d,Version=4;
        public const int HeaderBytes=64,RowBytes=512,Capacity=2048;
        public static readonly string[] Fields={"sequence","event","clockMs","threadId","passId","depth","flags","reason","caller","actor","weapon","context","skeleton","pose","definition","updateSerial","generation","ownerEpoch","actorProxy","weaponProxy","component","trigger","bundle","localSerial","rootBorrow","qpcLow","qpcHigh","deltaBits","timeLow","timeHigh","velocityQuality","matrixMask"};
        public static readonly string[] Matrices={"camera","root","mesh","nativeRelative","candidate","local"};
        public static uint U(byte[] b,int index){ return BitConverter.ToUInt32(b,index*4); }
        public static void Put(byte[] b,int index,uint value){Array.Copy(BitConverter.GetBytes(value),0,b,index*4,4);}
        public static uint Address(uint address,uint delta){ulong n=(ulong)address+delta;if(n>uint.MaxValue)throw new InvalidDataException("地址相加溢出。");return(uint)n;}
        public static uint RowAddress(uint journal,uint seq){return Address(journal,(uint)(HeaderBytes+((seq-1)&(Capacity-1))*RowBytes));}
        public static uint[] Words(byte[] b){uint[] result=new uint[b.Length/4];Buffer.BlockCopy(b,0,result,0,b.Length);return result;}
        public static void Validate(byte[] h){
            if(h.Length!=HeaderBytes || U(h,0)!=Magic || U(h,1)!=Version || U(h,2)!=HeaderBytes || U(h,3)!=RowBytes || U(h,4)!=Capacity)
                throw new InvalidDataException("C3 journal ABI 不匹配；需要 magic/version/header64/row512/cap2048。");
            if(U(h,8)>1)throw new InvalidDataException("C3 writerBusy 值非法。");
        }
    }

    sealed class Stats {
        public ulong Accepted,PreexistingUnavailable,RetentionLost,ZeroOrBusy,SlotMismatch,Torn,InvalidRow,AcceptedSequenceGaps,HeaderUnstable,EpochChanges,RowsUnavailableAtEpochChange;
        public readonly Dictionary<string,ulong> Events=new Dictionary<string,ulong>();
        public Dictionary<string,object> ToJson(){return new Dictionary<string,object>{
            {"acceptedRows",Accepted},{"preexistingUnavailable",PreexistingUnavailable},{"retentionLostDuringCapture",RetentionLost},
            {"zeroOrBusySlots",ZeroOrBusy},{"slotSequenceMismatch",SlotMismatch},{"tornRows",Torn},{"invalidRows",InvalidRow},
            {"acceptedSequenceGaps",AcceptedSequenceGaps},{"unstableHeaderPolls",HeaderUnstable},{"sequenceEpochChanges",EpochChanges},
            {"rowsUnavailableAtEpochChange",RowsUnavailableAtEpochChange},{"events",Events},
            {"lossExplanation","Preexisting unavailable precedes attach. Retention/slot/torn/invalid counters identify reader loss. BusyDrops is a separate native dropped-observation counter without assigned sequence. Sequence gaps overlap these categories; do not sum gaps again."}};}
    }

    sealed class Drain {
        readonly IMemory memory;readonly uint journal;readonly Action<Dictionary<string,object>> emit;
        public readonly Stats Stats=new Stats();
        public const int BatchRows=128;
        readonly byte[] beforeBlock=new byte[BatchRows*Abi.RowBytes],payloadBlock=new byte[BatchRows*Abi.RowBytes],afterBlock=new byte[BatchRows*Abi.RowBytes];
        readonly byte[] frozen=new byte[Abi.Capacity*Abi.RowBytes],classification=new byte[Abi.Capacity];
        public ulong Polls,EpochChangedDuringReadBatches;
        public long PollElapsedTicks,MaxPollElapsedTicks;
        public bool PendingWork {get;private set;}
        uint last,lastAccepted,epoch;bool initialized,haveAccepted;
        public byte[] FirstHeader,LastHeader;
        public Drain(IMemory m,uint j,Action<Dictionary<string,object>> e){memory=m;journal=j;emit=e;}
        byte[] StableHeader(){
            for(int n=0;n<3;n++){
                byte[] a=memory.Read(journal,Abi.HeaderBytes),b=memory.Read(journal,Abi.HeaderBytes);
                Abi.Validate(a);Abi.Validate(b);
                if(Abi.U(a,8)==0 && Abi.U(b,8)==0 && Abi.U(a,5)==Abi.U(b,5) && Abi.U(a,10)==Abi.U(b,10))return b;
            }
            Stats.HeaderUnstable++;return null;
        }
        public void Poll(){
            long started=Stopwatch.GetTimestamp();Polls++;PendingWork=false;
            try{PollCore();}finally{long elapsed=Stopwatch.GetTimestamp()-started;PollElapsedTicks+=elapsed;if(elapsed>MaxPollElapsedTicks)MaxPollElapsedTicks=elapsed;}
        }
        void PollCore(){
            byte[] h=StableHeader();if(h==null)return;
            if(FirstHeader==null)FirstHeader=(byte[])h.Clone();LastHeader=(byte[])h.Clone();
            uint published=Abi.U(h,5),newEpoch=Abi.U(h,10);
            if(!initialized){epoch=newEpoch;initialized=true;last=published>Abi.Capacity?published-Abi.Capacity:0;Stats.PreexistingUnavailable=last;}
            else if(newEpoch!=epoch){Stats.EpochChanges++;Stats.RowsUnavailableAtEpochChange+=uint.MaxValue-last;epoch=newEpoch;last=0;haveAccepted=false;}
            else if(published<last)throw new InvalidDataException("journal sequence 倒退且 epoch 未改变；停止采集。");
            uint oldest=published>Abi.Capacity?published-Abi.Capacity+1:1;
            if((ulong)last+1<oldest){Stats.RetentionLost+=(ulong)oldest-last-1;last=oldest-1;}
            uint first=last+1;int count=(int)((ulong)published-last),copied=0;
            // Freeze at most one retained ring. Every slot still has three ordered reads.
            // Contiguous batches split at the physical ring boundary; no read spans an unrelated address.
            while(copied<count){
                uint wanted=first+(uint)copied;int ring=(int)((wanted-1)&(Abi.Capacity-1));
                int take=Math.Min(Math.Min(BatchRows,count-copied),Abi.Capacity-ring),bytes=take*Abi.RowBytes;
                uint address=Abi.RowAddress(journal,wanted);
                memory.ReadInto(address,beforeBlock,bytes);memory.ReadInto(address,payloadBlock,bytes);memory.ReadInto(address,afterBlock,bytes);
                for(int slot=0;slot<take;slot++){
                    int local=slot*Abi.RowBytes/4,index=copied+slot;uint expected=wanted+(uint)slot;
                    uint before=Abi.U(beforeBlock,local),inside=Abi.U(payloadBlock,local),after=Abi.U(afterBlock,local);byte state=0;
                    if(before==0||inside==0||after==0)state=1;
                    else if(before!=expected||inside!=expected||after!=expected)state=(byte)(before!=inside||inside!=after?3:2);
                    else if(Abi.U(payloadBlock,local+1)<1||Abi.U(payloadBlock,local+1)>10||(Abi.U(payloadBlock,local+31)&~63U)!=0)state=4;
                    classification[index]=state;
                    if(state==0)Buffer.BlockCopy(payloadBlock,slot*Abi.RowBytes,frozen,index*Abi.RowBytes,Abi.RowBytes);
                }
                copied+=take;
                // A changed epoch invalidates the uncommitted snapshot. Do not guess its attribution.
                // The next stable header accounts old unavailable sequences and starts the new epoch.
                if(Abi.U(memory.Read(Abi.Address(journal,40),4),0)!=epoch){EpochChangedDuringReadBatches++;PendingWork=true;return;}
            }
            // JSON uses only the frozen local bytes; emitting one row cannot expose later rows to overwrite.
            for(int index=0;index<count;index++){
                uint wanted=first+(uint)index;byte state=classification[index];
                if(state!=0){if(state==1)Stats.ZeroOrBusy++;else if(state==2)Stats.SlotMismatch++;else if(state==3)Stats.Torn++;else Stats.InvalidRow++;last=wanted;continue;}
                int wordBase=index*Abi.RowBytes/4;uint kind=Abi.U(frozen,wordBase+1),mask=Abi.U(frozen,wordBase+31);
                if(haveAccepted&&wanted>lastAccepted+1)Stats.AcceptedSequenceGaps+=(ulong)wanted-lastAccepted-1;
                var decoded=new Dictionary<string,object>();for(int i=0;i<Abi.Fields.Length;i++)decoded.Add(Abi.Fields[i],Abi.U(frozen,wordBase+i));
                var matrices=new Dictionary<string,object>();for(int i=0;i<6;i++)if((mask&(1U<<i))!=0){uint[] w=new uint[16];Buffer.BlockCopy(frozen,index*Abi.RowBytes+128+i*64,w,0,64);matrices.Add(Abi.Matrices[i],w);}
                decoded.Add("sequenceEpoch",epoch);decoded.Add("sequenceBefore",wanted);decoded.Add("sequenceInside",wanted);decoded.Add("sequenceAfter",wanted);
                decoded.Add("recordType","row");decoded.Add("matrixWords",matrices);uint[] raw=new uint[128];Buffer.BlockCopy(frozen,index*Abi.RowBytes,raw,0,Abi.RowBytes);decoded.Add("rawWords",raw);
                if(kind==10)decoded.Add("p1Decision",new Dictionary<string,object>{{"status",decoded["reason"]},{"phase",decoded["trigger"]},{"ammoState",decoded["bundle"]},{"priorWriterBorrow",decoded["deltaBits"]},{"active",(Abi.U(frozen,wordBase+30)&1U)!=0},{"waitingForTargetMotion",(Abi.U(frozen,wordBase+30)&2U)!=0},{"beganMs",decoded["timeLow"]},{"previousCommittedPhase",decoded["timeHigh"]},{"matrixSemantics","candidate=pre-P1 existing-writer target; local=anchor; nativeRelative=postblend native. Final candidate is event6 of the same pass. Event10 overloaded words are not velocities or received-time."}});
                decoded.Add("pairingBoundary","passId is a hierarchy invocation; relatedPass is only a skeleton/pose/definition-matched last-completed hint, never a frame ID.");
                emit(decoded);Stats.Accepted++;string key=kind.ToString(CultureInfo.InvariantCulture);if(!Stats.Events.ContainsKey(key))Stats.Events[key]=0;Stats.Events[key]++;
                last=wanted;lastAccepted=wanted;haveAccepted=true;
            }
            byte[] current=memory.Read(journal,Abi.HeaderBytes);Abi.Validate(current);
            PendingWork=Abi.U(current,10)!=epoch||Abi.U(current,5)>last;
        }
        public Dictionary<string,object> Summary(){
            var s=Stats.ToJson();s.Add("firstHeaderWords",FirstHeader==null?null:Abi.Words(FirstHeader));s.Add("lastHeaderWords",LastHeader==null?null:Abi.Words(LastHeader));
            if(FirstHeader!=null && LastHeader!=null){
                s.Add("nativeBusyDropsDelta",unchecked(Abi.U(LastHeader,6)-Abi.U(FirstHeader,6)));
                s.Add("nativeInvalidProfileDelta",unchecked(Abi.U(LastHeader,7)-Abi.U(FirstHeader,7)));
                s.Add("nativeOverwriteCountDelta",unchecked(Abi.U(LastHeader,9)-Abi.U(FirstHeader,9)));
            }
            s.Add("lastConsumedSequence",last);s.Add("sequenceEpoch",epoch);
            s.Add("epochChangedDuringReadBatches",EpochChangedDuringReadBatches);
            s.Add("readerTransport",new Dictionary<string,object>{{"mode","block-before-payload-after"},{"batchRows",BatchRows},{"maximumFrozenRows",Abi.Capacity},{"polls",Polls},{"totalPollMilliseconds",PollElapsedTicks*1000.0/Stopwatch.Frequency},{"maximumPollMilliseconds",MaxPollElapsedTicks*1000.0/Stopwatch.Frequency},{"pollScheduling","100ms cycle deadline with immediate catch-up for pending publications"}});return s;
        }
    }

    sealed class FakeMemory : IMemory {
        public const uint Base=0x10000000;
        public readonly byte[] Bytes=new byte[Abi.HeaderBytes+Abi.Capacity*Abi.RowBytes];
        public Action<uint,int> BeforeRead;public int Reads;
        public FakeMemory(){Abi.Put(Bytes,0,Abi.Magic);Abi.Put(Bytes,1,Abi.Version);Abi.Put(Bytes,2,Abi.HeaderBytes);Abi.Put(Bytes,3,Abi.RowBytes);Abi.Put(Bytes,4,Abi.Capacity);}
        public void Header(int index,uint value){Abi.Put(Bytes,index,value);}
        public void Row(uint seq,uint kind){int offset=checked((int)(Abi.RowAddress(Base,seq)-Base));byte[] row=new byte[Abi.RowBytes];Abi.Put(row,0,seq);Abi.Put(row,1,kind);Abi.Put(row,31,1);Abi.Put(row,32,0x3F800000);Array.Copy(row,0,Bytes,offset,row.Length);}
        public byte[] Read(uint address,int count){byte[] b=new byte[count];ReadInto(address,b,count);return b;}
        public void ReadInto(uint address,byte[] buffer,int count){Reads++;if(BeforeRead!=null)BeforeRead(address,count);Array.Copy(Bytes,checked((int)(address-Base)),buffer,0,count);}
    }

    static class MotionCollector {
        static readonly JavaScriptSerializer Json=new JavaScriptSerializer{MaxJsonLength=16*1024*1024};
        static uint N(object o){return Convert.ToUInt32(o,CultureInfo.InvariantCulture);}
        static Dictionary<string,object> Dict(object o){return(Dictionary<string,object>)o;}
        static byte[] Hex(string s){if((s.Length&1)!=0)throw new InvalidDataException("guard hex 长度非法。");byte[] b=new byte[s.Length/2];for(int i=0;i<b.Length;i++)b[i]=byte.Parse(s.Substring(i*2,2),NumberStyles.HexNumber,CultureInfo.InvariantCulture);return b;}
        static void Equal(byte[] a,byte[] b,string label){if(a.Length!=b.Length)throw new InvalidDataException(label+" 长度不符。");for(int i=0;i<a.Length;i++)if(a[i]!=b[i])throw new InvalidDataException(label+" 字节不符，offset="+i);}
        static void ValidateImage(IMemory m,uint module,Dictionary<string,object> metadata){
            var pe=Dict(metadata["pe"]);byte[] dos=m.Read(module,64);
            if(dos[0]!=0x4d||dos[1]!=0x5a)throw new InvalidDataException("主模块 DOS header 不符。");
            uint nt=Abi.U(dos,15);if(nt<64||nt>0x100000)throw new InvalidDataException("主模块 NT header 偏移非法。");
            byte[] h=m.Read(Abi.Address(module,nt),96);
            if(Abi.U(h,0)!=0x4550 || BitConverter.ToUInt16(h,4)!=0x14c || BitConverter.ToUInt16(h,24)!=0x10b)
                throw new InvalidDataException("需要当前 C3 PE32/i386 主模块。");
            uint headerBase=Abi.U(h,13);bool baseMatches=headerBase==N(pe["preferredImageBase"])||headerBase==module;
            if(Abi.U(h,2)!=N(pe["timeDateStamp"]) || Abi.U(h,20)!=N(pe["sizeOfImage"]) || !baseMatches)
                throw new InvalidDataException("当前主模块 PE 身份字段与 C3 template 不符。actual timestamp/size/headerBase="+Abi.U(h,2).ToString("X8")+"/"+Abi.U(h,20).ToString("X8")+"/"+Abi.U(h,13).ToString("X8")+"；expected="+N(pe["timeDateStamp"]).ToString("X8")+"/"+N(pe["sizeOfImage"]).ToString("X8")+"/"+N(pe["preferredImageBase"]).ToString("X8"));
            foreach(object item in (System.Collections.IEnumerable)metadata["guards"]){var g=Dict(item);byte[] expected=Hex((string)g["bytes"]);Equal(m.Read(Abi.Address(module,N(g["rva"])),expected.Length),expected,(string)g["label"]);}
            var abi=Dict(metadata["abi"]);
            if(N(abi["magic"])!=Abi.Magic||N(abi["version"])!=Abi.Version||N(abi["headerBytes"])!=Abi.HeaderBytes||N(abi["rowBytes"])!=Abi.RowBytes||N(abi["capacity"])!=Abi.Capacity)
                throw new InvalidDataException("metadata ABI 与 reader 编译 ABI 不符。");
        }
        static int SelfTest(string output){
            int checks=0;var names=new List<string>();Action<bool,string> test=delegate(bool ok,string name){checks++;if(!ok)throw new Exception("SELFTEST FAIL: "+name);names.Add(name);};
            var mem=new FakeMemory();var rows=new List<Dictionary<string,object>>();var drain=new Drain(mem,FakeMemory.Base,rows.Add);
            mem.Row(1,6);mem.Header(5,1);drain.Poll();test(rows.Count==1&&N(rows[0]["actorProxy"])==0,"consistent row decode");
            test(((uint[])Dict(rows[0]["matrixWords"])["camera"])[0]==0x3F800000,"matrix raw words preserved");
            drain.Poll();test(rows.Count==1,"repeat poll no duplicate");
            var wrap=new FakeMemory();for(uint i=1;i<=Abi.Capacity+3;i++)wrap.Row(i,1);wrap.Header(5,Abi.Capacity+3);var wr=new List<Dictionary<string,object>>();var dw=new Drain(wrap,FakeMemory.Base,wr.Add);dw.Poll();
            test(wr.Count==Abi.Capacity&&N(wr[0]["sequence"])==4,"ring wrap retains last capacity");test(dw.Stats.PreexistingUnavailable==3,"pre-attach unavailable explicit");
            var live=new FakeMemory();var dl=new Drain(live,FakeMemory.Base,delegate(Dictionary<string,object> r){});dl.Poll();for(uint i=1;i<=Abi.Capacity+5;i++)live.Row(i,2);live.Header(5,Abi.Capacity+5);dl.Poll();test(dl.Stats.RetentionLost==5,"during-capture retention loss");
            var torn=new FakeMemory();torn.Row(1,1);torn.Header(5,1);int slotReads=0;torn.BeforeRead=delegate(uint a,int count){if(a==Abi.RowAddress(FakeMemory.Base,1)&&++slotReads==3)torn.Row(2049,1);};var dt=new Drain(torn,FakeMemory.Base,delegate(Dictionary<string,object> r){});dt.Poll();test(dt.Stats.Torn==1&&dt.Stats.Accepted==0,"seq before row after detects torn");
            var missing=new FakeMemory();missing.Row(1,1);missing.Row(3,1);missing.Header(5,3);var dm=new Drain(missing,FakeMemory.Base,delegate(Dictionary<string,object> r){});dm.Poll();test(dm.Stats.ZeroOrBusy==1&&dm.Stats.AcceptedSequenceGaps==1,"zero slot and sequence gap explicit");
            var mismatch=new FakeMemory();mismatch.Row(2049,1);mismatch.Header(5,1);var ds=new Drain(mismatch,FakeMemory.Base,delegate(Dictionary<string,object> r){});ds.Poll();test(ds.Stats.SlotMismatch==1,"overwritten slot mismatch");
            var invalid=new FakeMemory();invalid.Row(1,11);invalid.Header(5,1);var di=new Drain(invalid,FakeMemory.Base,delegate(Dictionary<string,object> r){});di.Poll();test(di.Stats.InvalidRow==1,"invalid event rejected");
            foreach(int field in new[]{0,1,2,3,4,8}){var bad=new FakeMemory();bad.Header(field,field==8?2U:999U);bool denied=false;try{new Drain(bad,FakeMemory.Base,delegate(Dictionary<string,object> r){}).Poll();}catch(InvalidDataException){denied=true;}test(denied,"bad header field "+field);}
            var epoch=new FakeMemory();epoch.Row(1,1);epoch.Header(5,1);var de=new Drain(epoch,FakeMemory.Base,delegate(Dictionary<string,object> r){});de.Poll();epoch.Header(10,1);epoch.Row(1,1);de.Poll();test(de.Stats.EpochChanges==1&&de.Stats.Accepted==2,"uint sequence epoch hard boundary");
            var midpoint=new FakeMemory();midpoint.Row(1,1);midpoint.Header(5,1);var dp=new Drain(midpoint,FakeMemory.Base,delegate(Dictionary<string,object> r){});dp.Poll();midpoint.Header(10,1);midpoint.Header(5,uint.MaxValue);midpoint.Header(8,1);dp.Poll();test(dp.Stats.HeaderUnstable==1&&dp.Stats.EpochChanges==0&&dp.Stats.Accepted==1,"wrap counter before publication while busy rejected");midpoint.Row(1,1);midpoint.Header(5,1);midpoint.Header(8,0);dp.Poll();test(dp.Stats.EpochChanges==1&&dp.Stats.Accepted==2,"published epoch after busy clears accepted");
            var unstable=new FakeMemory();unstable.BeforeRead=delegate(uint a,int c){if(a==FakeMemory.Base&&c==64)unstable.Header(5,(uint)unstable.Reads);};var du=new Drain(unstable,FakeMemory.Base,delegate(Dictionary<string,object> r){});du.Poll();test(du.Stats.HeaderUnstable==1&&du.Stats.Accepted==0,"unstable header deferred");
            var image=new FakeMemory();image.Bytes[0]=0x4d;image.Bytes[1]=0x5a;Abi.Put(image.Bytes,15,0x100);Abi.Put(image.Bytes,64,0x4550);Abi.Put(image.Bytes,65,0x14c);Abi.Put(image.Bytes,66,7);Abi.Put(image.Bytes,70,0x10b);Abi.Put(image.Bytes,77,FakeMemory.Base);Abi.Put(image.Bytes,84,0x100000);image.Bytes[0x200]=0xe8;
            var metadata=new Dictionary<string,object>{{"pe",new Dictionary<string,object>{{"timeDateStamp",7},{"sizeOfImage",0x100000},{"preferredImageBase",FakeMemory.Base}}},{"abi",new Dictionary<string,object>{{"magic",Abi.Magic},{"version",Abi.Version},{"headerBytes",Abi.HeaderBytes},{"rowBytes",Abi.RowBytes},{"capacity",Abi.Capacity}}},{"guards",new object[]{new Dictionary<string,object>{{"label","testGuard"},{"rva",0x200},{"bytes","e8"}}}}};
            var roundTrip=Json.Deserialize<Dictionary<string,object>>(Json.Serialize(metadata));ValidateImage(image,FakeMemory.Base,roundTrip);test(true,"JSON metadata parse and actual-base PE guards");
            image.Bytes[0x200]=0x90;bool guardDenied=false;try{ValidateImage(image,FakeMemory.Base,roundTrip);}catch(InvalidDataException){guardDenied=true;}test(guardDenied,"candidate patch mismatch denied");
            var complete=new FakeMemory();complete.Row(1,7);complete.Header(5,1);
            int ro=Abi.HeaderBytes;Abi.Put(complete.Bytes,(ro+124)/4,63);
            Abi.Put(complete.Bytes,(ro+448)/4,0x80000000);Abi.Put(complete.Bytes,(ro+448+60)/4,0x3F800000);
            Abi.Put(complete.Bytes,(ro+116)/4,77);Abi.Put(complete.Bytes,(ro+100)/4,123456);
            var cr=new List<Dictionary<string,object>>();var dc=new Drain(complete,FakeMemory.Base,cr.Add);dc.Poll();
            test(cr.Count==1&&dc.Stats.InvalidRow==0&&N(cr[0]["event"])==7,"C3 event7 accepted");
            test(Dict(cr[0]["matrixWords"]).Count==6,"C3 mask63 all six matrices decoded");
            test(((uint[])Dict(cr[0]["matrixWords"])["local"])[0]==0x80000000,"C3 output preserves negative-zero raw word");
            test(N(cr[0]["timeHigh"])==77&&N(cr[0]["qpcLow"])==123456,"C3 received-time high word and observer QPC preserved");
            var settingsMem=new FakeMemory();Abi.Put(settingsMem.Bytes,1024,0x32434642);Abi.Put(settingsMem.Bytes,1025,BF2Patcher.SettingsRegistry.ConfigVersion);Abi.Put(settingsMem.Bytes,1024+452/4,1);
            var settingsMeta=new Dictionary<string,object>{{"firstPersonTransitionModeRva",2048},{"configuration",new Dictionary<string,object>{{"rva",4096},{"bytes",BF2Patcher.SettingsRegistry.ConfigBytes},{"magic",0x32434642},{"version",BF2Patcher.SettingsRegistry.ConfigVersion},{"offsets",new Dictionary<string,object>{{"AdsFovTimingEnabled",452}}}}}};
            var snapshot=CaptureSettings(settingsMem,FakeMemory.Base,settingsMeta);test(N(Dict(snapshot["fields"])["AdsFovTimingEnabled"])==1&&((uint[])snapshot["rawWords"]).Length==BF2Patcher.SettingsRegistry.ConfigWordCount,"C3 actual config snapshot fields/raw words");
            Abi.Put(settingsMem.Bytes,1025,BF2Patcher.SettingsRegistry.ConfigVersion-1);bool configDenied=false;try{CaptureSettings(settingsMem,FakeMemory.Base,settingsMeta);}catch(InvalidDataException){configDenied=true;}test(configDenied,"C3 wrong config version rejected");
            var newer=new FakeMemory();newer.Row(1,8);newer.Row(2,9);newer.Header(5,2);
            var nr=new List<Dictionary<string,object>>();var nd=new Drain(newer,FakeMemory.Base,nr.Add);nd.Poll();
            test(nr.Count==2&&N(nr[0]["event"])==8&&N(nr[1]["event"])==9,"C3 hierarchy and restoration events accepted");
            var p2mem=new FakeMemory();p2mem.Row(1,10);p2mem.Header(5,1);int p2row=Abi.HeaderBytes/4;Abi.Put(p2mem.Bytes,p2row+7,10);Abi.Put(p2mem.Bytes,p2row+21,14);Abi.Put(p2mem.Bytes,p2row+22,3);Abi.Put(p2mem.Bytes,p2row+27,1);Abi.Put(p2mem.Bytes,p2row+30,3);
            var p2rows=new List<Dictionary<string,object>>();new Drain(p2mem,FakeMemory.Base,p2rows.Add).Poll();test(p2rows.Count==1&&N(Dict(p2rows[0]["p1Decision"])["phase"])==14&&N(Dict(p2rows[0]["p1Decision"])["ammoState"])==3,"P4 decision event has explicit semantics");
            var oldabi=new FakeMemory();oldabi.Header(1,3);bool oldDenied=false;try{new Drain(oldabi,FakeMemory.Base,delegate(Dictionary<string,object> row){}).Poll();}catch(InvalidDataException){oldDenied=true;}test(oldDenied,"P4 reader rejects old ABI3 rather than misinterpreting event fields");
            var modeMemory=new FakeMemory();var modeMeta=new Dictionary<string,object>{{"firstPersonTransitionModeRva",2048}};
            test(ReadFirstPersonMode(modeMemory,FakeMemory.Base,modeMeta)==0,"P1 separate mode off DWORD read");Abi.Put(modeMemory.Bytes,512,1);
            test(ReadFirstPersonMode(modeMemory,FakeMemory.Base,modeMeta)==1,"P1 separate mode on DWORD read");Abi.Put(modeMemory.Bytes,512,2);bool invalidMode=false;try{ReadFirstPersonMode(modeMemory,FakeMemory.Base,modeMeta);}catch(InvalidDataException){invalidMode=true;}test(invalidMode,"P1 invalid mode DWORD rejected");
            bool missingMode=false;try{ReadFirstPersonMode(modeMemory,FakeMemory.Base,new Dictionary<string,object>());}catch(InvalidDataException){missingMode=true;}test(missingMode,"P1 missing mode address rejected");
            Directory.CreateDirectory(Path.GetDirectoryName(output));File.WriteAllText(output,Json.Serialize(new{status="PASS",checks=checks,failures=0,tests=names,scope="OFFLINE synthetic ring only; no target process opened"}),new UTF8Encoding(false));Console.WriteLine("SELFTEST PASS: "+checks+" checks. "+output);return 0;
        }
        static Dictionary<string,object> CaptureSettings(IMemory memory,uint module,Dictionary<string,object> metadata){
            var config=Dict(metadata["configuration"]);uint size=N(config["bytes"]);
            if(size!=BF2Patcher.SettingsRegistry.ConfigBytes||N(config["version"])!=BF2Patcher.SettingsRegistry.ConfigVersion)throw new InvalidDataException("C3 configuration ABI mismatch");
            byte[] bytes=memory.Read(Abi.Address(module,N(config["rva"])),(int)size);
            if(Abi.U(bytes,0)!=N(config["magic"])||Abi.U(bytes,1)!=BF2Patcher.SettingsRegistry.ConfigVersion)throw new InvalidDataException("C3 actual configuration header mismatch");
            var selected=new Dictionary<string,object>();foreach(var pair in Dict(config["offsets"])){
                uint offset=N(pair.Value);if(offset%4!=0||offset+4>size)throw new InvalidDataException("Configuration field offset invalid");
                selected.Add(pair.Key,Abi.U(bytes,(int)offset/4));
            }
            return new Dictionary<string,object>{{"rawWords",Abi.Words(bytes)},{"fields",selected},{"firstPersonTransitionMode",ReadFirstPersonMode(memory,module,metadata)},{"boundary","Actual startup configuration and separate native-transition mode DWORD snapshot only; not action generation or continuously sampled state."}};
        }
        static uint ReadFirstPersonMode(IMemory memory,uint module,Dictionary<string,object> metadata){
            if(!metadata.ContainsKey("firstPersonTransitionModeRva"))throw new InvalidDataException("P1 metadata 缺少独立动作过渡开关地址。");
            uint mode=Abi.U(memory.Read(Abi.Address(module,N(metadata["firstPersonTransitionModeRva"])),4),0);
            if(mode>1)throw new InvalidDataException("P1 动作过渡开关 DWORD 不是0/1。");return mode;
        }
        internal static int Run(string[] args){
            // The host is a WinExe. Output writers are prepared by its CLI
            // entry without requiring a console code-page handle.
            try{
                string directory=AppDomain.CurrentDomain.BaseDirectory,metadataPath=Path.Combine(directory,"diagnostics","metadata.json"),output=null,label="unlabelled";int pid=0;double seconds=60;bool self=false;
                for(int i=0;i<args.Length;i++){
                    string a=args[i];if(a=="--self-test"){self=true;continue;}if(a=="--help"){Console.WriteLine("BF2OE N4 --collect-motion [--pid PID] [--seconds 60] [--output PATH.jsonl] [--metadata metadata.json] | --self-test [--output report.json]");return 0;}
                    if(i+1>=args.Length)throw new ArgumentException("参数缺少值: "+a);string v=args[++i];
                    if(a=="--pid")pid=int.Parse(v,CultureInfo.InvariantCulture);else if(a=="--seconds")seconds=double.Parse(v,CultureInfo.InvariantCulture);else if(a=="--output")output=Path.GetFullPath(v);else if(a=="--metadata")metadataPath=Path.GetFullPath(v);else if(a=="--label")label=v;else throw new ArgumentException("未知参数: "+a);
                }
                if(self)return SelfTest(output??Path.Combine(directory,"selftest-report.json"));
                if(double.IsNaN(seconds)||double.IsInfinity(seconds)||seconds<0.1||seconds>3600)throw new ArgumentException("seconds 需要在0.1到3600之间。");
                if(pid<0)throw new ArgumentException("PID 必须为正整数。");
                var metadata=Json.Deserialize<Dictionary<string,object>>(File.ReadAllText(metadataPath,Encoding.UTF8));
                if(pid==0){Process[] list=Process.GetProcessesByName("BF2");try{if(list.Length!=1)throw new InvalidOperationException("需要恰好一个 BF2.exe 进程；多个进程请用 --pid 指定。当前数量="+list.Length);pid=list[0].Id;}finally{foreach(Process item in list)item.Dispose();}}
                using(Process process=Process.GetProcessById(pid))using(var memory=new ProcessMemory(pid)){
                    uint module=unchecked((uint)process.MainModule.BaseAddress.ToInt64());string path=process.MainModule.FileName;
                    ValidateImage(memory,module,metadata);uint journal=Abi.Address(module,N(metadata["journalRva"]));
                    output=output??Path.Combine(directory,"diagnostics","results",DateTime.Now.ToString("yyyyMMdd-HHmmss-fff")+"-pid"+pid+"-"+Guid.NewGuid().ToString("N").Substring(0,8)+".jsonl");Directory.CreateDirectory(Path.GetDirectoryName(output));
                    string summaryPath=Path.ChangeExtension(output,"summary.json");if(File.Exists(summaryPath))throw new IOException("已有 summary，拒绝覆盖: "+summaryPath);
                    var identity=new Dictionary<string,object>{{"recordType","captureIdentity"},{"pid",pid},{"processPath",path},{"processStartUtc",process.StartTime.ToUniversalTime().ToString("o")},{"mainModuleBase",module},{"journalAddress",journal},{"metadata",metadata},{"requestedSeconds",seconds},{"pollMilliseconds",100},{"openedAccessMask",0x1010},{"scope","ReadProcessMemory journal only; no gameplay object dereference or target call"}};
                    identity.Add("trialLabel",label);identity.Add("configurationSnapshot",CaptureSettings(memory,module,metadata));
                    var watch=Stopwatch.StartNew();string stop="durationComplete";string failure=null;Drain drain;double nextProgress=5;
                    using(var writer=new StreamWriter(new FileStream(output,FileMode.CreateNew,FileAccess.Write,FileShare.Read),new UTF8Encoding(false))){
                        writer.WriteLine(Json.Serialize(identity));drain=new Drain(memory,journal,delegate(Dictionary<string,object> row){writer.WriteLine(Json.Serialize(row));});
                        Console.WriteLine("已附加 PID="+pid+"，主模块基址=0x"+module.ToString("X8"));Console.WriteLine(path);Console.WriteLine("采集 "+seconds.ToString(CultureInfo.InvariantCulture)+" 秒，输出: "+output);
                        try{double nextFlush=watch.Elapsed.TotalMilliseconds+100;
                            while(watch.Elapsed.TotalSeconds<seconds){
                                double cycleStart=watch.Elapsed.TotalMilliseconds;if(!memory.Alive){stop="processExited";break;}drain.Poll();
                                if(watch.Elapsed.TotalMilliseconds>=nextFlush){writer.Flush();nextFlush=watch.Elapsed.TotalMilliseconds+100;}
                                if(watch.Elapsed.TotalSeconds>=nextProgress){Console.WriteLine("已采 "+watch.Elapsed.TotalSeconds.ToString("F1",CultureInfo.InvariantCulture)+"s，rows="+drain.Stats.Accepted+"，reader loss="+(drain.Stats.RetentionLost+drain.Stats.ZeroOrBusy+drain.Stats.SlotMismatch+drain.Stats.Torn+drain.Stats.InvalidRow));nextProgress+=5;}
                                double remaining=100-(watch.Elapsed.TotalMilliseconds-cycleStart);
                                if(!drain.PendingWork&&remaining>0){remaining=Math.Min(remaining,seconds*1000-watch.Elapsed.TotalMilliseconds);if(remaining>=1)Thread.Sleep((int)remaining);}
                            }if(memory.Alive)drain.Poll();}
                        catch(Exception e){stop="readFailed";failure=e.ToString();}
                    }
                    var summary=drain.Summary();summary.Add("status",failure==null?"COLLECTED":"FAILED");summary.Add("stopReason",stop);summary.Add("failure",failure);summary.Add("elapsedSeconds",watch.Elapsed.TotalSeconds);summary.Add("rawJsonl",output);summary.Add("identity",identity);summary.Add("readerReadCalls",memory.ReadCalls);summary.Add("readerReadBytes",memory.ReadBytes);
                    using(var summaryWriter=new StreamWriter(new FileStream(summaryPath,FileMode.CreateNew,FileAccess.Write,FileShare.Read),new UTF8Encoding(false)))summaryWriter.Write(Json.Serialize(summary));
                    Console.WriteLine("采集结束。rows="+drain.Stats.Accepted+"，reader loss="+(drain.Stats.RetentionLost+drain.Stats.ZeroOrBusy+drain.Stats.SlotMismatch+drain.Stats.Torn+drain.Stats.InvalidRow));Console.WriteLine(output);Console.WriteLine(summaryPath);
                    if(failure!=null)throw new IOException("采集过程中读取失败；原始记录与 summary 已保存。"+Environment.NewLine+failure);
                    return 0;
                }
            }catch(Exception e){Console.Error.WriteLine("C3 COLLECTOR STOP: "+e);return 1;}
        }
    }
}
