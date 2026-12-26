U10 read-only collector: Collect-U10Actions.ps1 accepts an already running user-started game PID. Exact candidate/config identity required; no process start/stop or memory writes. Crosshair reason=0 is the only valid applied sample; rejected records may retain old diagnostic payload. Summary groups coherent advancing calls and records last valid projected spread. Original native deviation unit is percentage velocity slope, not angle or an all-projectile envelope. Movement/holster/LOD blocks remain available. Actual in-game behavior is not validated by synthetic summaries.

## AI 视线诊断与离线旁路

仅用于开发。使用已有 AI 性能采样的 WPR 调用栈记录。游戏运行时没有新钩子、等待、进程或结果回写。以下从仓库根执行，先把 $scratch 指向项目根 temp 下已存在的独立空目录，$game 指向本机 BF2 目录，$etl 和 $pidOfGame 取同一份采样的 ETL 路径和 capture.json 中的 pid。

```powershell
py -B diagnostics/analyze_ai_sight.py $etl --pid $pidOfGame --scratch $scratch
py -B diagnostics/tests/test_ai_sight.py
py -B diagnostics/tests/replay_sight_bounds.py $game --scratch $scratch
py -B diagnostics/tests/replay_sight_shadow.py $game --scratch $scratch
```

两个姿态回放脚本可直接读取原版导入生成的 `work/inputs/stock-bf2-150.gz`，在内存中复用构建器的 B420 归一化并验证哈希。已有的同版基底也可作为输入。准备步骤见[导入原版资源](../docs/github-development/build-and-recovery.md)。

第一条需 xperf，亦可传入已有 dumper -stacktimeshifting CSV。按目标 PID 采样最多的线程统计。只校验 ImageId 元数据与已知布局，不能确认历史文件哈希。无栈和缺失模块不能记作零成本。sites 与 phases 是同一组样本按调用点和阶段分别统计。lineSamples 为所有 line.* 项之和。逐级查看 line.objectTest → objectTestBreakdown.collisionSkeleton → skeletonBreakdown.sample → sampleBreakdown.slerp。父子项不可累加。other 与 unresolved 保留未定位的样本。采样不能给出调用次数、静态占比、早停次数、真实候选顺序或输入提前量。

### 证据与决策

骨架与插值明细只沿同一视线调用下钻，嵌套的其他视线查询不会计入外层动画阶段。三份历史 ETL 复查后的分项与原报告一致。

AIDLL 用 RVA。V021 R2 6E1F81E26688F83E561E399E3CF796839C06B4E451D4BE935D6D22A241DDC167 与本地桥 92CF8A449D724578B15B5A96125CB8EB7D54B6123A97B49330B405EF1A953E78 在相关窗口原字相同。AI:C455、C456、C505 与本机核对支持观测 108AC6、1094AD、1096BE 三个调用返回点。BF2.exe B420 F34587E6975DF383FF7E43AB30175F4E365D784ED79302E7FCF8A1FE3B8F1F0C 用 VA。EXE:X640、X641 对应 818810 分派与 726F40 线段查询。X528 说明 5A6000 可能临时推进动画列表，不能直接跳过。X255、X538–540、X426 支持按原顺序保留层级、队列、混合与有符号轨道解码。

|历史 PID|最多样本的 TID|有效栈|前置 +60|线段 +68|两次候选收集|对象测试|碰撞骨架|动画取样|取样内四元数插值|
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
|26136|39708|59913|6|2361|80|2269|1985|1066|718|
|1716|10484|60786|29|164|56|101|68|37|23|
|39432|39116|61199|22|129|65|60|35|21|11|

三份均无 +70 样本。xperf 提示部分无效事件。三组分别缺 318、523、482 份栈。场景和设置未控制，不能归因到地图或推算 FPS。高负载记录优先研究动画取样，不直接替换世界查询。

- 空间试验需 NumPy、PW Aoppo 的 OS.zip。真实 NavmeshFloor 的 5830 个面包围盒配 2048 条合成线段，种子 173。按 X 排序后有 441 条顺序不同，恢复输入编号后与逐盒扫描全部一致。只验证保守过滤及网格顺序，不代表原生对象枚举、首命中或实际遮挡。
- 取样试验需 Windows x86 MSVC、指定基底、本机匹配的 msvcr71.dll 和 bf2 的 Objects_client.zip。仅编译临时测试 DLL。12 份真实第三人称 BAF，人工指定相邻帧、环回及五档权重，按非根槽重映射。以 7FCD10 的时间已命中路径为基准，另用 7FFE50/7FFEA0 读值，工作线程只接收值并调用 6D9290 和条件位置插值。三种 x87 精度各 2550 批、116655 组输出逐位一致。未验证根修正、真实调度、浮点状态副作用或现场可用性。
- 500 次交替计时，按批折算。单批内联 P50/P95/P99 为 5.3/7.1/7.2 微秒，常驻线程提交并等待为 9.1/11.1/12.2。32 批时中位数分别为 5.34 和 5.45。均不含快照准备，禁止据此增加同步等待。

### 后续实施顺序

1. 先单独量取 7FCD10 输入稳定到首个消费者之间的间隔、同一资源帧对与权重逐位重复率、每批可独立骨骼数、复制成本。按负载高低分组。如果无提前量，放弃逐批投递，另测同线程相同输入复用。
2. 只对稳定的非根双帧值做批量旁路。游戏线程保留时间游标、队列、随机数、姿态和动画更新、动态对象、原序谓词和最终写入。后台不持有游戏指针。限定队列和内存，以地图、资源、角色生命、姿态代次、帧对、权重和浮点环境校验，任何过期、满队列或未完成均立即算原路径。断开先作废请求，不能持锁等待。
3. 先只比对，不采纳。检查输出位、调用顺序、浮点状态、首命中、可见标志和记忆更新。覆盖换图、死亡、上下车、断开重连。仅在无差异、同图交替测得最忙线程净减负、帧时 P95/P99 无回退后考虑接管，并单列总 CPU 与内存。低负载不常驻轮询。

### 动画提前解码和相同输入复用

上面的 replay_sight_shadow.py 同时执行 [取样复用试验](tests/sight_reuse.hpp)。试验限定在开发夹具中。B420 的 7FCD10 更新帧游标，7F4E10 在每根骨骼的多个图层间穿插采样与混合，5A6000 还可能更新动画列表。不能因为两次看到同一个角色、同一个帧号就跳过上述过程。

**可提前的工作**。轨道内容固定后可独立解码旋转与位置，无需猜时间或下一次权重。夹具复制并重新绑定每段压缩数据，用独立线程执行原 7FFE50、7FFEA0，完成后一次性发布只读帧表。第一遍按相邻帧连续读取，检查时未发布就只算原路径。发布后仍算原值以便验证。完成本遍后才等待线程退出。计时阶段使用已发布表。7FCE92 返回到 7FCEA6 插值之间仅准备参数，没有适合单独提交插值任务的时间窗。

**复用边界**。每段、每个浮点精度与每组试验单独持有表和上一次结果。帧对固定为首帧及其环回后继，整批仅在同一映射下比较首帧与权重位。逐骨骼则比较该槽前后两个完整姿态与权重共 60 字节。每批末槽走原取样以恢复批末条件码。x87 精度异常标志未置位时走原路径。冷状态负对照每种精度有 7650 次直接复制漏掉标志，开启保护后均回退。只核对批末状态字，不涵盖每次混合之前的状态、MXCSR、完整浮点环境或调用者寄存器。

**本机一次复查**。12 段真实动画，510 帧，人工安排每帧五种权重。三种 x87 控制字各 28050 批，直接取样、预解码、逐骨骼复用、整批复用逐位对照，批末状态字无差异。以下为 027F 的各组总耗时，单位毫秒。各列都计入最后一次原取样，预解码与复用各列另需一次准备成本。计时轮换顺序，分位数按单批微秒输出。

|输入安排|批数|原取样|仅预解码|预解码加逐骨骼复用|预解码加整批复用|
|---|---:|---:|---:|---:|---:|
|连续变化|2550|21.54|15.77|15.88|15.54|
|每批连用两次|5100|42.77|31.60|17.38|16.23|
|两次后权重增加一个浮点单位再重复|10200|84.87|62.75|34.81|32.23|
|相邻帧 A B A B|10200|84.50|62.38|42.18|62.30|

连续变化的原版 P50/P95/P99 为 7.8/10.8/12.0，预解码为 5.7/8.0/9.0。交错输入逐骨骼复用命中 168675/456420，整批零命中。这里的重复率由试验安排决定。压缩数据及描述符共 121124 字节，解码表累计 653268 字节，最大单段 133644 字节，不含线程、容器与对照结果。12 次从复制开始到发布前累计 2.387 毫秒，含复制 0.049 毫秒与解码 0.661 毫秒。首次紧密回放 309/510 批已就绪，201 批回退。准备与原计算重叠，不直接相加。首次样本和墙钟时间受调度影响，不能换算成对局加速。

**落地顺序**

1. 优先预解码。用原版逐调用记录确定资源加载、释放和复用边界，以及从数据冻结到首个消费者的时间。按资源和浮点控制字统计准备成本、真实调用次数与复用距离。单段只有在节省的计算超过复制、解码、查表和退役成本时才保留。先抓实际热段再定内存上限。
2. 在只读旁路保留每个原调用。用资源代次、轨道、两个实际帧号、映射和浮点环境校验，当场比较每个非根输出、完整状态、混合顺序及视线结果。缺映射、根骨、临时资源、过期、未就绪均原算。后台只读自有副本，撤销先使发布失效，切图和退出不在游戏线程等待。
3. 通过逐调用验证后再接预解码。复用只在其基础上另测，优先验证逐骨骼方式。整批快捷方式须证明中间无消费者，目前不满足。重复率低时取消复用。分别比较高低负载的最忙线程、总 CPU、内存、帧时 P95/P99 及退出表现。当前无玩家运行路径改动。

### 资源退役和逐骨骼顺序

[生命周期回放](tests/replay_pose_lifetime.py) 复用上面的 B420 SHA 和 BAF 解析器。需 pefile、Unicorn 2.1.4、原版 Objects_client.zip。下例中的 $scratch 指向项目根 temp 的独立目录，模拟日志使用新文件名。

```powershell
py -B diagnostics/tests/test_pose_lifetime.py
py -B diagnostics/tests/replay_pose_lifetime.py $game --trace "$scratch/synthetic.log"
py -B diagnostics/pose_lifetime.py --log "$scratch/synthetic.log"
```

- 离线执行 7F4E10、7F4D80、7F3080、7F2F60、7FCD10 和读轨道的原始指令。三份第三人称 runforward 资源各取前八轨，合成非根映射、首两帧和时间已命中的头，固定权重。加载只执行发布指令，模拟外部文件清理、内存释放和 _CIacos。释放调用经 7FCCE0 进入 7FCC70，验证释放顺序为映射、ID 列表、各轨数据、轨道表。此路径返回时加载字节仍为 1，不能把它当作存储存活凭据。
- 先释放描述符，再按节点顺序消费暂存队列。输入 ID 顺序 7、5、1、4、6、3、2、8，节点 4 不活动，观测次序为 1、2、3、5、6、7、8。每个节点内核对单源、双源、两层、满权重清队、六层只保留最后五层。另测 B 晚到时回原路径、A 退役后只用 B，以及地址、映射、轨道表和帧数都相同的 A 新一代。按本次加载的独立令牌拒收两个迟到结果。临时视图和私有头可能不经过加载发布点，遇到这种来源必须退回原读法。
- 每种 x87 控制字 007F、027F、037F 分别执行原版和预解码两遍。每遍七次混合、91 次取样，旁路在原消费者位置代替 336 次已就绪的旋转或位置读取，另 28 次由原函数读取。逐次对比四元数、位置、返回点、仿真 FPSW/FPCW/MXCSR，以及最终节点和事件序列。每遍 209 条标记，三次发布、三次释放、一次地址复用。这里只证明指定离线输入，未覆盖完整装载器、真实并发、硬件浮点副作用、根修正、特殊选择器、计时未命中和真实对局。

#### 后续实机采样入口

[pose_lifetime.py](pose_lifetime.py) 只生成调试命令和分析日志，不附加游戏。用于已录好的个人单人 AI 对局 WinDbg TTD 回放。WPR ETL 不含逐调用参数，不能转换。建议录制进图、步兵交火、死亡重生、上下车、断开和重进，按独立录制文件分开统计。需要 B420 x86、基址 00400000 并核对 12 处标记地址未被改写，其他版本不套用。回放前先确认 AIDLL 身份和 AI 对局区间。

```powershell
py -B diagnostics/pose_lifetime.py --commands | Set-Content -Encoding ascii "$scratch/pose.cmds"
py -B diagnostics/pose_lifetime.py --log "$scratch/pose.log"
```

两条命令之间，在单独的 WinDbg 离线回放会话使用 x86 上下文，定位到所需时间段起始处。用调试器命令 $< 加 pose.cmds 的绝对路径导入，用 .logopen 打开 pose.log，向前运行 g，到目标区间结束时 .logclose。每份日志仅顺序回放一次，不能倒带拼接。命令会记录大量本地地址，仅用于开发。已在独立 x86 CDB 中检查命令注册和结束标记输出，尚未用真实 TTD 记录验证。

generations 的 load、first、last、release 是事件序号，不能当作微秒。collisionRefreshTracks 限定 721F2C 所在对象检测及同一角色 5A608C 刷新内的已配对取样，仍可能混入其他世界线段查询。sameFrameWeight 只表示同一线程同一代同一轨道的连续帧对和权重相同。不能由此推断整个骨架可复用。检查 unknownResource、afterRelease、identityChanged、changedDuringSample、orderMismatch、selector、overlappingMixers 以及未闭合区间。录制开始晚、提前结束或标记缺失的情况单列，禁止把缺失当作通过。

本轮只把验证和采样入口并入源码。接管前仍要在真实资源加载和退役边界核对线程、临时视图、映射变更及每次读取顺序，使用目标硬件旁路逐次核对输出和浮点状态，再以未附加调试器的对局测净开销及退图。
