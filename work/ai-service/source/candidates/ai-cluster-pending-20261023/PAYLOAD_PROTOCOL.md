# Variant28：非阻塞 cluster pending 原生门

沿用 variant27 的8个原生hook、8个64KiB结果槽和512个32B generation记录。改变的是调度：已准入请求保持原生raw1，跳过本请求原生advance，等待外部结果在后续自然owner入口提交。游戏线程不Sleep、不自旋、不等待IPC；不以超时恢复原生计算。本版不是原生时序等价。

## 准入：ready时一次决定

`build(allocation,module)`默认所有请求原生。controller在安装前向payload写：

| header offset | 值 |
|---|---|
| 60 | ACTIVE=1；其它值不接管 |
| 64 | 白名单条数1..8 |
| 68..C8 | 每项12B `(tree, graph, fullSelectorDWORD)` |
| D0 | native累计准入次数，只增 |
| D4 | native累计pending推进跳过次数，只增 |
| D8 | native已接管请求身份意外变化标记；controller必须early-stop |

ready的原始SP处已核调用栈：`[SP+8]==module+4834C`，`[SP+28]==module+B3457`。它分别是48020返回48230和48230返回B33E0，限制本候选只接管已核pending caller链。其它caller或未准备tree/graph/selector当场不接管。不得用人工fixture地址替代这两个固定原生returnPC。

generation entry+1C保存本次hold bool；kind2事件w13保存同一准入结果。gen entry+8仍是本次ready ticket，不能把resource地址当ticket。匹配release同时清ticket与hold。

## 推进

先按既有完整slot/代际/探索读集/父链合同尝试采用；成功raw2并跳过原生advance。无就绪结果时，仅对hold=1且票仍有效、raw1的本次generation跳过advance。重复自然caller raw1查询继续保留reservation，原B33E0 pending bool=1。

已接管请求若TID/owner/manager不匹配，置D8=1并继续hold，等待controller请求停止；不能借此默默恢复原生计算。FXSAVE不可用时仍以纯整数执行pending保持，原header40记录故障供controller结束试验。logger disabled阶段属于退出恢复过程，不承诺继续offload。

worker失败、打包拒绝、图变化/unsupported、队列满、native验证拒绝由controller显式early-stop。owner的op4写header54终止正式观察；完成原有quiesce、恢复入口、free/readback。这是整个有限试验退出，不是单请求超时fallback。

## 人工验证范围

`test_pending.py CASE` 实际执行B33E0、48230状态分派、48347→48020和原输出/释放。48230首次输入准备由明确boundedstub替代；图、worker和原生output使用同一owned人工图。首advance紧跟ready；若pending，后续独立人工simulation step限速1ms，避免测试日志忙轮询。这个人工复访间隔只验证跨次pending协议，**不证明真实游戏可接受的等待长度或原生已有提前量**。

定向case：pending_normal、pending_grow、pending_empty、native、unknown_caller、unprepared_map、cancel_pending、stop_held、worker_failure；另有identity_fault验证D8早退。人工原生分配器/A*推进仍为明确stub，未替代实机BOT行为验收或独立原生搜索等价比较。
