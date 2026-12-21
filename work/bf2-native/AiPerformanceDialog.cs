using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Security.Cryptography;
using System.Text;
using System.Web.Script.Serialization;
using System.Windows.Forms;
namespace BF2Patcher {
    public sealed class AiPerformanceDialog : Form {
        readonly string gamePath;
        readonly NumericUpDown seconds=new ClickToEditNumericUpDown{Minimum=10,Maximum=300,Value=30,Width=75};
        readonly ComboBox mode=new ClickToEditComboBox{DropDownStyle=ComboBoxStyle.DropDownList,Width=120};
        readonly TextBox label=new TextBox{Width=240,MaxLength=80};
        readonly CheckBox stacks=new CheckBox{Text=AiPerformanceText.Get("同时采集 CPU 调用栈（WPR，需要管理员权限）"),AutoSize=true};
        readonly CheckBox frames=new CheckBox{Text=AiPerformanceText.Get("同时采集 FPS / Low / 帧时间（PresentMon）"),AutoSize=true,Checked=true};
        readonly Button start=new Button{Text=AiPerformanceText.Get("开始采样"),AutoSize=true};
        readonly Button cancel=new Button{Text=AiPerformanceText.Get("提前结束并保存"),AutoSize=true,Enabled=false};
        readonly Button open=new Button{Text=AiPerformanceText.Get("打开报告目录"),AutoSize=true,Enabled=false};
        readonly TextBox report=new TextBox{Multiline=true,ReadOnly=true,ScrollBars=ScrollBars.Vertical,Dock=DockStyle.Fill};
        readonly Timer timer=new Timer{Interval=500};
        readonly JavaScriptSerializer json=new JavaScriptSerializer{MaxJsonLength=1024*1024};
        Process collector;
        static readonly object logGate=new object();
        string output,cancelPath;
        bool closeRequested;
        public AiPerformanceDialog(string selected) {
            gamePath=selected;Text=AiPerformanceText.Get("AI 性能采样");Width=780;Height=500;MinimumSize=new Size(680,420);
            StartPosition=FormStartPosition.CenterParent;
            mode.Items.AddRange(new object[]{"AI 状态未标记","AI 开启对照","AI 关闭对照"});mode.SelectedIndex=0;
            if(UiLanguage.IsEnglish)mode.Width=190;
            var layout=new TableLayoutPanel{Dock=DockStyle.Fill,ColumnCount=1,RowCount=4,Padding=new Padding(12)};
            layout.RowStyles.Add(new RowStyle(SizeType.AutoSize));layout.RowStyles.Add(new RowStyle(SizeType.AutoSize));
            layout.RowStyles.Add(new RowStyle(SizeType.AutoSize));layout.RowStyles.Add(new RowStyle(SizeType.Percent,100));
            var explanation=new Label{AutoSize=true,MaximumSize=new Size(720,0),Text=AiPerformanceText.Get("保持相同地图、视角、Bot 数量和限帧条件，分别采集 AI 开启与关闭的报告。自动记录平均 FPS、1% / 0.1% Low、帧时间及进程 / 线程 CPU；AI 状态变化分段统计，最忙线程不自动视作主线程。")};
            var options=new FlowLayoutPanel{AutoSize=true,Dock=DockStyle.Fill,WrapContents=true};
            options.Controls.Add(new Label{Text=AiPerformanceText.Get("时长（秒）"),AutoSize=true,Padding=new Padding(0,5,0,0)});options.Controls.Add(seconds);options.Controls.Add(mode);
            options.Controls.Add(new Label{Text=AiPerformanceText.Get("场景 / Bot"),AutoSize=true,Padding=new Padding(8,5,0,0)});options.Controls.Add(label);options.Controls.Add(frames);options.Controls.Add(stacks);
            var buttons=new FlowLayoutPanel{AutoSize=true,Dock=DockStyle.Fill};buttons.Controls.Add(start);buttons.Controls.Add(cancel);buttons.Controls.Add(open);
            layout.Controls.Add(explanation);layout.Controls.Add(options);layout.Controls.Add(buttons);layout.Controls.Add(report);Controls.Add(layout);
            report.Text=AiPerformanceText.Get("普通采样每 2 秒读取一次 OS CPU 计时，支持 AI 关闭时使用。兼容版本同时记录碰撞批次的探针数、接触数、抽样 TSC 耗时及候选面分布；只在采集期间开启内建诊断。PresentMon 独立采集提交帧，各 swapchain 分开统计。CPU 帧字段缺失时显示未知。可选采集失败会保留具体原因，CPU 采样仍可继续。");
            start.Click+=(s,e)=>BeginCapture();cancel.Click+=(s,e)=>RequestStop();
            open.Click+=(s,e)=>{if(output!=null)Process.Start(new ProcessStartInfo(output){UseShellExecute=true});};
            timer.Tick+=(s,e)=>Poll();FormClosing+=(s,e)=>{if(collector!=null){closeRequested=true;RequestStop();e.Cancel=true;}};
        }
        static string Hash(byte[] bytes){using(var sha=SHA256.Create())return BitConverter.ToString(sha.ComputeHash(bytes)).Replace("-","").ToLowerInvariant();}
        internal static string Quote(string value) {
            var b=new StringBuilder("\"");int slash=0;
            foreach(char c in value){if(c=='\\'){slash++;continue;}if(c=='\"'){b.Append('\\',slash*2+1);b.Append(c);}else{b.Append('\\',slash);b.Append(c);}slash=0;}
            b.Append('\\',slash*2);return b.Append('"').ToString();
        }
        internal static string EnsureTools() {
            string[] names={"Collect-AIPerformance.ps1","AIPerformance.Cpu.ps1","AIPerformance.Collision.ps1","AIPerformance.Stacks.ps1","AIPerformance.wprp","AIPerformance.Frames.ps1","PresentMon-2.3.1-x64.exe","PresentMon-LICENSE.txt"};
            var resources=new Dictionary<string,byte[]>();var fingerprint=new StringBuilder();
            foreach(string name in names)using(var stream=Assembly.GetExecutingAssembly().GetManifestResourceStream("ai-monitor-"+name)){
                if(stream==null)throw new FileNotFoundException(AiPerformanceText.Get("内嵌性能采样工具缺失：")+name);
                using(var memory=new MemoryStream()){stream.CopyTo(memory);resources[name]=memory.ToArray();fingerprint.Append(Hash(resources[name]));}
            }
            string key=Hash(Encoding.ASCII.GetBytes(fingerprint.ToString()));
            string folder=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"BF2OE","Tools","AI-monitor",key);
            Directory.CreateDirectory(folder);
            foreach(var item in resources){string path=Path.Combine(folder,item.Key);if(!File.Exists(path)||Hash(File.ReadAllBytes(path))!=Hash(item.Value))File.WriteAllBytes(path,item.Value);}
            return Path.Combine(folder,names[0]);
        }
        static void Log(string path,string line){if(line==null)return;try{lock(logGate){if(!File.Exists(path)||new FileInfo(path).Length<1024*1024)File.AppendAllText(path,line+Environment.NewLine,Encoding.UTF8);}}catch(IOException){}catch(UnauthorizedAccessException){}}
        static string Value(Dictionary<string,object> row,string key){object value;return row.TryGetValue(key,out value)&&value!=null?Convert.ToString(value,CultureInfo.InvariantCulture):AiPerformanceText.Get("未知");}
        static string Percent(Dictionary<string,object> row,string key){object value;return row.TryGetValue(key,out value)&&value!=null?(100*Convert.ToDouble(value,CultureInfo.InvariantCulture)).ToString("F1",CultureInfo.InvariantCulture)+"%":AiPerformanceText.Get("未知");}
        internal static string FormatCpuSummary(Dictionary<string,object> summary) {
            var text=new StringBuilder(AiPerformanceText.Get("CPU：100% = 一个逻辑核持续运行。进程值为所有线程合计。\r\n"));
            text.Append(AiPerformanceText.Get("采样状态：")).Append(Value(summary,"status")).Append(AiPerformanceText.Get("；窗口：")).Append(Value(summary,"elapsedSeconds")).Append(AiPerformanceText.Get(" 秒\r\n"));
            object rows;
            if(summary.TryGetValue("processes",out rows)&&rows is System.Collections.IEnumerable)
                foreach(object item in (System.Collections.IEnumerable)rows){var row=item as Dictionary<string,object>;if(row==null)continue;text.Append(Value(row,"role")).Append(" / PID ").Append(Value(row,"pid")).Append(AiPerformanceText.Get("：平均 ")).Append(Percent(row,"averageCoreEquivalents")).Append(AiPerformanceText.Get("；观测 ")).Append(Value(row,"observedSeconds")).Append(AiPerformanceText.Get(" 秒\r\n"));}
            text.Append(AiPerformanceText.Get("\r\n最忙线程（采样区间峰值；不自动判作主线程）：\r\n"));int count=0;
            if(summary.TryGetValue("hottestThreads",out rows)&&rows is System.Collections.IEnumerable)
                foreach(object item in (System.Collections.IEnumerable)rows){var row=item as Dictionary<string,object>;if(row==null)continue;text.Append(Value(row,"role")).Append(" / PID ").Append(Value(row,"pid")).Append(" / TID ").Append(Value(row,"tid")).Append("：").Append(Percent(row,"peakCoreEquivalents")).Append("\r\n");if(++count==8)break;}
            if(count==0)text.Append(AiPerformanceText.Get("没有足够的同一线程连续样本。\r\n"));
            object activityValue;
            if(summary.TryGetValue("aiActivity",out activityValue)) {
                var activity=activityValue as Dictionary<string,object>;
                text.Append(AiPerformanceText.Get("\r\nAI 任务计量（对应以下有效覆盖区间）：\r\n"));
                object serviceValue;
                var service=activity!=null&&activity.TryGetValue("serviceStatus",out serviceValue)?serviceValue as Dictionary<string,object>:null;
                if(service!=null&&service.ContainsKey("identityVerified")&&Object.Equals(service["identityVerified"],true)) {
                    text.Append(AiPerformanceText.Get("服务最后状态：")).Append(Value(service,"state"));
                    if(service.ContainsKey("precedesCapture")&&Object.Equals(service["precedesCapture"],true))text.Append(AiPerformanceText.Get("（采样前的历史状态，不计入窗口任务）"));
                    text.Append(AiPerformanceText.Get("；时间 ")).Append(Value(service,"emittedUtc")).Append("\r\n");
                    object error;
                    if(service.TryGetValue("error",out error)&&error is string&&!String.IsNullOrWhiteSpace((string)error))text.Append(AiPerformanceText.Get("服务错误：")).Append((string)error).Append("\r\n");
                }
                bool any=false;
                if(activity!=null&&activity.TryGetValue("lanes",out rows)&&rows is System.Collections.IEnumerable)
                    foreach(object item in (System.Collections.IEnumerable)rows) {
                        var lane=item as Dictionary<string,object>;if(lane==null)continue;any=true;
                        text.Append(Value(lane,"lane")).Append(AiPerformanceText.Get(" / 第 ")).Append(Value(lane,"generation")).Append(AiPerformanceText.Get(" 代："));
                        object countersValue;
                        var counters=lane.TryGetValue("deltaCounters",out countersValue)?countersValue as Dictionary<string,object>:null;
                        if(Value(lane,"status")=="measured"&&counters!=null) {
                            text.Append(AiPerformanceText.Get("派发 ")).Append(Value(counters,"dispatched")).Append(AiPerformanceText.Get("，成功采用 ")).Append(Value(counters,"successAdopted"))
                                .Append(AiPerformanceText.Get("；有效覆盖 ")).Append(Value(lane,"observedSeconds")).Append(AiPerformanceText.Get(" 秒，"))
                                .Append(Value(lane,"firstPhase")).Append(" → ").Append(Value(lane,"lastPhase"));
                            if(counters.ContainsKey("requestsObserved"))text.Append(AiPerformanceText.Get("；观察请求 ")).Append(Value(counters,"requestsObserved"));
                            if(counters.ContainsKey("nativeFallbackReturned"))text.Append(AiPerformanceText.Get("；原生归还 ")).Append(Value(counters,"nativeFallbackReturned"));
                        }
                        else text.Append(AiPerformanceText.Get("计数不可比较：")).Append(Value(lane,"reason"));
                        text.Append("\r\n");
                    }
                if(!any)text.Append(AiPerformanceText.Get("没有获得同一会话内可比较的运行计数，不能记作零任务。\r\n"));
            }
            return text.ToString();
        }
        static void AppendCollisionCount(StringBuilder text,Dictionary<string,object> counts,string key,string label) {
            text.Append("  ").Append(label).Append(" ").Append(Value(counts,key));
        }
        internal static string FormatCollisionSummary(Dictionary<string,object> summary) {
            var text=new StringBuilder(AiPerformanceText.Get("\r\n士兵碰撞批次抽样：")).Append(Value(summary,"status")).Append("\r\n");
            if(Value(summary,"status")=="unavailable")text.Append(Value(summary,"reason")).Append("\r\n");
            object rows;
            if(summary.TryGetValue("bins",out rows)&&rows is System.Collections.IEnumerable)
                foreach(object item in (System.Collections.IEnumerable)rows){var row=item as Dictionary<string,object>;if(row==null)continue;
                    text.Append(Value(row,"probes")).Append(AiPerformanceText.Get(" 探针：批次 ")).Append(Value(row,"eligibleBatches"))
                        .Append(AiPerformanceText.Get("；有效计时 ")).Append(Value(row,"timedSamples")).Append(AiPerformanceText.Get("；均值 ")).Append(Value(row,"meanElapsedTicks"))
                        .Append(AiPerformanceText.Get(" TSC ticks；样本接触数 ")).Append(Value(row,"contactSum"));
                    if(Value(row,"probes")=="3")text.Append(AiPerformanceText.Get("；其中远距降级批次 ")).Append(Value(row,"farBotReducedBatches"));
                    text.Append("\r\n");}
            text.Append(AiPerformanceText.Get("远距降级计数覆盖采样启用后的 owner，不限 1/64；首次归属前和停止时在途尾部可能漏计。\r\n"));
            text.Append(AiPerformanceText.Get("仅覆盖 owner TID ")).Append(Value(summary,"ownerTid")).Append(AiPerformanceText.Get("；约 1/64 批次随机抽样。TSC 包含抢占，不能当作纯 CPU 执行耗时。\r\n"));
            object farValue;
            var far=summary.TryGetValue("farBot",out farValue)?farValue as Dictionary<string,object>:null;
            if(far!=null){
                text.Append(AiPerformanceText.Get("远距站姿判定（首个原因）"));
                AppendCollisionCount(text,far,"disabled",AiPerformanceText.Get("开关关闭"));
                AppendCollisionCount(text,far,"threadMismatch",AiPerformanceText.Get("线程不符或未绑定"));
                AppendCollisionCount(text,far,"invalidConfig",AiPerformanceText.Get("配置异常"));
                text.Append("\r\n");
                AppendCollisionCount(text,far,"badSpacing",AiPerformanceText.Get("探针间距无效"));
                AppendCollisionCount(text,far,"soldier",AiPerformanceText.Get("目标非有效步兵"));
                AppendCollisionCount(text,far,"response",AiPerformanceText.Get("碰撞响应归属不符"));
                text.Append("\r\n");
                AppendCollisionCount(text,far,"playerLink",AiPerformanceText.Get("找不到所属玩家"));
                AppendCollisionCount(text,far,"notBot",AiPerformanceText.Get("目标为真人"));
                AppendCollisionCount(text,far,"deadOrUnassigned",AiPerformanceText.Get("目标死亡或未分队"));
                text.Append("\r\n");
                AppendCollisionCount(text,far,"control",AiPerformanceText.Get("控制对象不符"));
                AppendCollisionCount(text,far,"server",AiPerformanceText.Get("缺少服务器权限"));
                AppendCollisionCount(text,far,"localPlayer",AiPerformanceText.Get("本地玩家无效或死亡"));
                text.Append("\r\n");
                AppendCollisionCount(text,far,"localView",AiPerformanceText.Get("本地视角或步兵控制不符"));
                AppendCollisionCount(text,far,"localSoldier",AiPerformanceText.Get("本地步兵类型不符"));
                AppendCollisionCount(text,far,"dirtyPosition",AiPerformanceText.Get("本地位置待更新"));
                text.Append("\r\n");
                AppendCollisionCount(text,far,"badCoordinates",AiPerformanceText.Get("坐标无效"));
                AppendCollisionCount(text,far,"nearby",AiPerformanceText.Get("不足 50 米"));
                AppendCollisionCount(text,far,"reduced",AiPerformanceText.Get("成功降级"));
                text.Append("\r\n");
                text.Append(AiPerformanceText.Get("近 64 批同网格观察（非缓存命中）"));
                AppendCollisionCount(text,far,"observedPairs",AiPerformanceText.Get("可比较批次"));
                AppendCollisionCount(text,far,"sameMesh",AiPerformanceText.Get("近期同网格键"));
                AppendCollisionCount(text,far,"otherActor",AiPerformanceText.Get("其中不同士兵"));
                AppendCollisionCount(text,far,"nearOtherActor",AiPerformanceText.Get("其中相距不超过 4 米"));
                text.Append("\r\n");
                text.Append(AiPerformanceText.Get("五探针水平移动"));
                AppendCollisionCount(text,far,"rootEligible",AiPerformanceText.Get("可复用检查次数"));
                AppendCollisionCount(text,far,"rootReused",AiPerformanceText.Get("根框区间复用次数"));
                text.Append("\r\n");
                text.Append(AiPerformanceText.Get("完整五探针抽样"));
                AppendCollisionCount(text,far,"firstEmptyLaterHit",AiPerformanceText.Get("首探针为空但后续有候选"));
                AppendCollisionCount(text,far,"allEmpty",AiPerformanceText.Get("全部为空"));
                text.Append("\r\n");
            }
            object candidateValue;
            var candidate=summary.TryGetValue("candidates",out candidateValue)?candidateValue as Dictionary<string,object>:null;
            if(candidate==null||Value(candidate,"status")!="measured")text.Append(AiPerformanceText.Get("候选面数：未知")).Append(candidate==null?"":(UiLanguage.IsEnglish?" (":"（")+Value(candidate,"reason")+(UiLanguage.IsEnglish?")":"）")).Append("\r\n");
            else {
                text.Append(AiPerformanceText.Get("候选面数：完整 5 探针抽样批次 ")).Append(Value(candidate,"completedBatches"))
                    .Append(AiPerformanceText.Get("；未知批次：缺失 ")).Append(Value(candidate,"unknownMissing")).Append(AiPerformanceText.Get("、重复 ")).Append(Value(candidate,"unknownDuplicate"))
                    .Append(AiPerformanceText.Get("、无效 ")).Append(Value(candidate,"unknownInvalid")).Append(AiPerformanceText.Get("、嵌套覆盖 ")).Append(Value(candidate,"unknownLostActive"))
                    .Append(AiPerformanceText.Get("、其他 ")).Append(Value(candidate,"unknownOther")).Append("\r\n");
                text.Append(AiPerformanceText.Get("各探针候选数分布：")).Append(CandidateHistogram(candidate,"probeHistogram")).Append("\r\n")
                    .Append(AiPerformanceText.Get("每批最大候选数分布：")).Append(CandidateHistogram(candidate,"batchMaxHistogram")).Append("\r\n")
                    .Append(AiPerformanceText.Get("分布只计完整批次；未知不计为零。仅覆盖可证明的 V8 路径。\r\n"));
            }
            if(!Object.Equals(summary.ContainsKey("disableConfirmed")?summary["disableConfirmed"]:null,true))
                text.Append(AiPerformanceText.Get("诊断关闭未确认：")).Append(Value(summary,"disableError")).Append("\r\n");
            return text.ToString();
        }
        static string CandidateHistogram(Dictionary<string,object> row,string key){
            object binsValue,labelsValue;
            var bins=row.TryGetValue(key,out binsValue)?binsValue as System.Collections.IList:null;
            var labels=row.TryGetValue("bucketLabels",out labelsValue)?labelsValue as System.Collections.IList:null;
            if(bins==null||labels==null||bins.Count!=14||labels.Count!=14)return AiPerformanceText.Get("未知");
            var parts=new List<string>();for(int i=0;i<bins.Count;i++)parts.Add(Convert.ToString(labels[i],CultureInfo.InvariantCulture)+":"+Convert.ToString(bins[i],CultureInfo.InvariantCulture));
            return String.Join(UiLanguage.IsEnglish?", ":"，",parts.ToArray());
        }
        internal static string FormatFrameSummary(Dictionary<string,object> summary) {
            var text=new StringBuilder(AiPerformanceText.Get("\r\n应用提交帧：各 swapchain 独立统计，包含未显示的 Present。\r\n"));
            text.Append(AiPerformanceText.Get("帧统计状态：")).Append(Value(summary,"status")).Append("\r\n");
            if(Value(summary,"status")!="measured"){text.Append(Value(summary,"reason")).Append("\r\n");return text.ToString();}
            object rows;
            if(summary.TryGetValue("streams",out rows)&&rows is System.Collections.IEnumerable)
                foreach(object item in (System.Collections.IEnumerable)rows){
                    var row=item as Dictionary<string,object>;if(row==null)continue;
                    object value;var present=row.TryGetValue("present",out value)?value as Dictionary<string,object>:null;if(present==null)continue;
                    text.Append(Value(row,"swapchain")).Append(" / ").Append(Value(row,"runtime")).Append(" / ").Append(Value(row,"phase")).Append(AiPerformanceText.Get("：平均 ")).Append(FrameValue(present,"averageFps"))
                        .Append(" FPS；1% Low ").Append(FrameValue(present,"low1Fps")).Append("；0.1% Low ").Append(FrameValue(present,"low01Fps"))
                        .Append("；P99 ").Append(FrameValue(present,"p99Ms")).Append(" ms\r\n");
                    var cpu=row.TryGetValue("cpuFrame",out value)?value as Dictionary<string,object>:null;
                    text.Append(AiPerformanceText.Get("PresentMon CPU帧跨度：")).Append(cpu==null?AiPerformanceText.Get("未知"):FrameValue(cpu,"meanMs")+" ms")
                        .Append("；Busy ").Append(FrameValue(row,"cpuBusyMeanMs")).Append(" ms；Wait ").Append(FrameValue(row,"cpuWaitMeanMs")).Append(" ms\r\n");
                }
            text.Append(AiPerformanceText.Get("Low 为最慢 1% / 0.1% 间隔均值的倒数；少于 100 / 1000 个间隔时未知。CPU字段为 PresentMon 墙钟估计，非纯CPU执行耗时。\r\n曲线：frames.html；逐帧：frame-times.csv；状态分段：frame-summary.json。\r\n"));
            return text.ToString();
        }
        static string FrameValue(Dictionary<string,object> row,string key){object value;return row.TryGetValue(key,out value)&&value!=null?Convert.ToDouble(value,CultureInfo.InvariantCulture).ToString("F2",CultureInfo.InvariantCulture):AiPerformanceText.Get("未知");}
        // The final applied image can grow after the template is built (for example,
        // when the private Python route is appended). The reader independently checks
        // this value against the disk headers, live headers, and Toolhelp module size.
        internal static int CaptureImageSize(string path) {
            try {
                using(var file=new FileStream(path,FileMode.Open,FileAccess.Read,FileShare.ReadWrite|FileShare.Delete))
                using(var reader=new BinaryReader(file)) {
                    if(file.Length<256||reader.ReadUInt16()!=0x5a4d)return 0;
                    file.Position=0x3c;uint pe=reader.ReadUInt32();
                    if(pe<64||(long)pe+24+60>file.Length)return 0;
                    file.Position=pe;if(reader.ReadUInt32()!=0x4550||reader.ReadUInt16()!=0x14c)return 0;
                    file.Position=pe+20;ushort optionalSize=reader.ReadUInt16();
                    if(optionalSize<60||(long)pe+24+optionalSize>file.Length)return 0;
                    file.Position=pe+24;if(reader.ReadUInt16()!=0x10b)return 0;
                    file.Position=pe+24+56;uint size=reader.ReadUInt32();
                    return size>0&&size<=Int32.MaxValue?(int)size:0;
                }
            } catch(IOException){return 0;} catch(UnauthorizedAccessException){return 0;} catch(ArgumentException){return 0;} catch(NotSupportedException){return 0;}
        }
        void BeginCapture() {
            try {
                var observed=GameProcess.Inspect(gamePath);
                if(observed.Unknown.Count!=0||observed.Matches.Count!=1)throw new InvalidOperationException(AiPerformanceText.Get("请保持所选游戏运行，并确认只有一个匹配进程。无法确认身份时不会采样。"));
                var target=observed.Matches[0];long creation=new DateTime(target.StartTicks,DateTimeKind.Utc).ToFileTimeUtc();
                string tool=EnsureTools();
                output=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"BF2OE","AIPerformance",DateTime.UtcNow.ToString("yyyyMMddTHHmmssfffZ",CultureInfo.InvariantCulture)+"_"+target.Id);
                Directory.CreateDirectory(output);cancelPath=Path.Combine(output,"cancel.request");
                string shell=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Windows),Environment.Is64BitOperatingSystem&&!Environment.Is64BitProcess?"Sysnative":"System32","WindowsPowerShell","v1.0","powershell.exe");
                string note=AiPerformanceText.Get(Convert.ToString(mode.SelectedItem))+(String.IsNullOrWhiteSpace(label.Text)?"":" / "+label.Text);
                string args="-NoLogo -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "+Quote(tool)+" -TargetPid "+target.Id+" -ExpectedCreation "+creation+" -Seconds "+seconds.Value.ToString(CultureInfo.InvariantCulture)+" -Label "+Quote(note)+" -OutputDirectory "+Quote(output)+" -CancellationPath "+Quote(cancelPath)+(stacks.Checked?" -Stacks":"")+(frames.Checked?" -Frames":"");
                args+=" -ReportLanguage "+(UiLanguage.IsEnglish?"en":"zh");
                args+=" -CollisionExePath "+Quote(gamePath)+" -CollisionRva "+CollisionDiagnosticInfo.Rva.ToString(CultureInfo.InvariantCulture)+" -CollisionRawOffset "+CollisionDiagnosticInfo.RawOffset.ToString(CultureInfo.InvariantCulture)+" -CollisionImageSize "+CaptureImageSize(gamePath).ToString(CultureInfo.InvariantCulture);
            args+=" -CollisionCandidateRva "+CollisionCandidateDiagnosticInfo.Rva.ToString(CultureInfo.InvariantCulture)+" -CollisionCandidateRawOffset "+CollisionCandidateDiagnosticInfo.RawOffset.ToString(CultureInfo.InvariantCulture);
                var process=new Process{StartInfo=new ProcessStartInfo(shell,args){UseShellExecute=false,CreateNoWindow=true,WorkingDirectory=Path.GetDirectoryName(tool),RedirectStandardOutput=true,RedirectStandardError=true,StandardOutputEncoding=Encoding.UTF8,StandardErrorEncoding=Encoding.UTF8}};
                string log=Path.Combine(output,"collector.log");
                process.OutputDataReceived+=(s,e)=>Log(log,e.Data);process.ErrorDataReceived+=(s,e)=>Log(log,e.Data);
                try{if(!process.Start())throw new IOException(AiPerformanceText.Get("采样工具未启动。"));}catch{process.Dispose();throw;}
                collector=process;process.BeginOutputReadLine();process.BeginErrorReadLine();
                start.Enabled=false;cancel.Enabled=true;open.Enabled=true;seconds.Enabled=mode.Enabled=label.Enabled=stacks.Enabled=frames.Enabled=false;
                report.Text=AiPerformanceText.Get("正在采样 PID ")+target.Id+AiPerformanceText.Get("，保持场景稳定。\r\n报告目录：")+output;timer.Start();
            }catch(Exception ex){UiLanguage.MessageBox(this,ex.Message,AiPerformanceText.Get("无法开始采样"),MessageBoxButtons.OK,MessageBoxIcon.Error);}
        }
        void RequestStop(){try{if(cancelPath!=null)File.WriteAllText(cancelPath,"user-requested");cancel.Enabled=false;report.AppendText(AiPerformanceText.Get("\r\n正在结束采样并保存记录…"));}catch(Exception ex){report.AppendText(AiPerformanceText.Get("\r\n停止请求失败：")+ex.Message);}}
        void Poll() {
            if(collector==null)return;
            try {
                if(!collector.HasExited)return;
                int code=collector.ExitCode;collector.WaitForExit();collector.Dispose();collector=null;timer.Stop();
                string path=Path.Combine(output,"capture.json");
                report.Text=AiPerformanceText.Get("采样结束，退出码 ")+code+AiPerformanceText.Get("。\r\n报告目录：")+output;
                if(File.Exists(path)){
                    var capture=json.Deserialize<Dictionary<string,object>>(File.ReadAllText(path,Encoding.UTF8));
                    object value;if(capture.TryGetValue("error",out value)&&value!=null)report.AppendText("\r\n"+Convert.ToString(value));
                    if(capture.TryGetValue("stacks",out value)&&value!=null){var state=value as Dictionary<string,object>;if(state!=null){object status,reason,recovery;state.TryGetValue("status",out status);state.TryGetValue("reason",out reason);state.TryGetValue("recoveryCommand",out recovery);report.AppendText(AiPerformanceText.Get("\r\n调用栈：")+Convert.ToString(status)+(reason==null?"":" / "+Convert.ToString(reason)));if(Convert.ToString(status)=="stop_failed"&&recovery!=null)report.AppendText(AiPerformanceText.Get("\r\n保存本次记录的恢复命令：")+Convert.ToString(recovery));}}
                    if(capture.TryGetValue("frames",out value)&&value!=null){var state=value as Dictionary<string,object>;if(state!=null){report.AppendText(AiPerformanceText.Get("\r\n帧采集：")+Value(state,"status")+(Value(state,"reason")==AiPerformanceText.Get("未知")?"":" / "+Value(state,"reason")));if(Value(state,"status")=="stop_failed")report.AppendText(AiPerformanceText.Get("\r\n结束本次帧采集的恢复命令：")+Value(state,"recoveryCommand"));}}
                }else report.AppendText(AiPerformanceText.Get("\r\n未生成采样收据，请查看报告目录中的工具日志。"));
                string text=Path.Combine(output,"summary.txt");if(File.Exists(text))report.AppendText("\r\n\r\n"+File.ReadAllText(text,Encoding.UTF8));
                string cpu=Path.Combine(output,"cpu-summary.json");if(File.Exists(cpu))report.AppendText("\r\n\r\n"+FormatCpuSummary(json.Deserialize<Dictionary<string,object>>(File.ReadAllText(cpu,Encoding.UTF8))));
                string frame=Path.Combine(output,"frame-summary.json");if(File.Exists(frame))report.AppendText("\r\n"+FormatFrameSummary(json.Deserialize<Dictionary<string,object>>(File.ReadAllText(frame,Encoding.UTF8))));
                string collision=Path.Combine(output,"collision-summary.json");if(File.Exists(collision))report.AppendText("\r\n"+FormatCollisionSummary(json.Deserialize<Dictionary<string,object>>(File.ReadAllText(collision,Encoding.UTF8))));
                start.Enabled=true;cancel.Enabled=false;seconds.Enabled=mode.Enabled=label.Enabled=stacks.Enabled=frames.Enabled=true;
                if(closeRequested)Close();
            }catch(Exception ex){report.AppendText(AiPerformanceText.Get("\r\n读取报告失败：")+ex.Message);if(collector==null){start.Enabled=true;cancel.Enabled=false;seconds.Enabled=mode.Enabled=label.Enabled=stacks.Enabled=frames.Enabled=true;if(closeRequested)Close();}}
        }
        protected override void Dispose(bool disposing){if(disposing){timer.Dispose();if(collector!=null){RequestStop();collector.Dispose();collector=null;}}base.Dispose(disposing);}
    }
}
